#Requires -Version 5.1
# License terms: see repository root LICENSE.

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$')]
    [string]$ReleaseVersion,
    [ValidatePattern('^[0-9a-f]{40}$')][string]$SourceCommit
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..\..')).Path
. (Join-Path $PSScriptRoot 'isolated_source_workspace.ps1')
. (Join-Path $PSScriptRoot 'release_progress.ps1')
$ProjectReleaseProgressPath = $null
$CheckStage = "Committed release check $ReleaseVersion"
$CheckClock = [Diagnostics.Stopwatch]::StartNew()
$CheckOutcome = 'failed'
$CheckExitCode = 1
$CheckError = $null
$CheckErrorLog = $null
$ActiveStep = $null

if ($env:RELEASE_CHECKS) {
    throw 'RELEASE_CHECKS requires a clean release checkout. Detached checks use the selected revision defaults.'
}
if ([version]$ReleaseVersion -lt [version]'3.0.0') {
    throw 'Committed release checks require release version 3.0.0 or later.'
}
if (-not $SourceCommit) {
    $SourceCommit = [string](& git -C $ProjectRoot rev-parse --quiet --verify 'HEAD^{commit}')
    if ($LASTEXITCODE -ne 0 -or $SourceCommit -cnotmatch '^[0-9a-f]{40}$') {
        throw 'Cannot resolve HEAD to a full release source commit.'
    }
}

$Workspace = $null
$Process = $null
try {
    $Tag = "v$ReleaseVersion"
    $OutputParent = "tmp\release\commit-check\$Tag"
    $Paths = @('tmp', 'tmp\release', 'tmp\release\commit-check', $OutputParent)
    foreach ($RelativePath in $Paths) {
        $Path = Join-Path $ProjectRoot $RelativePath
        if ((Test-Path -LiteralPath $Path) -and
            ((Get-Item -LiteralPath $Path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Committed release output refuses a reparse point: $Path"
        }
    }
    $RunName = $SourceCommit.Substring(0, 12) + '-' + [Guid]::NewGuid().ToString('N').Substring(0, 8)
    $Run = Join-Path (Join-Path $ProjectRoot $OutputParent) $RunName
    New-Item -ItemType Directory -Path $Run | Out-Null
    $ProjectReleaseProgressPath = Join-Path $Run 'progress.jsonl'
    Write-ProjectReleaseProgress -Status RUN -Stage $CheckStage
    Write-Host "[Release] Checking $SourceCommit in a detached checkout."
    Write-Host "[Release] Output and logs: $Run"

    $Workspace = Invoke-ProjectReleaseStage -Stage 'Detached checkout and materialization' -Operation {
        New-ProjectIsolatedCommittedWorkspace -ProjectRoot $ProjectRoot -SourceCommit $SourceCommit `
            -RequiredPaths @('Content', 'Plugins') -MaterializeOnCheckout
    }
    $Checkout = $Workspace.checkout_root
    $EngineOverride = 'scripts/config/ue_path.local.conf'
    $LocalEngineOverride = Join-Path $ProjectRoot $EngineOverride
    if (Test-Path -LiteralPath $LocalEngineOverride -PathType Leaf) {
        & git -C $Checkout check-ignore -q -- $EngineOverride
        if ($LASTEXITCODE -ne 0) { throw 'Selected commit does not ignore the local engine override.' }
        Copy-Item -LiteralPath $LocalEngineOverride -Destination (Join-Path $Checkout $EngineOverride)
    }

    $ReleaseArguments = @('-ReleaseVersion', $ReleaseVersion, '-SkipSigning', '-SourceCommit', $SourceCommit)
    $Steps = @(
        @{ Name = 'Editor build'; Script = 'scripts\ue\standalone\build.ps1'; Arguments = @();
            Stdout = 'editor-build.log'; Stderr = 'editor-build-errors.log' },
        @{ Name = 'Unsigned release'; Script = 'scripts\ue\package\release.ps1'; Arguments = $ReleaseArguments;
            Stdout = 'stdout.log'; Stderr = 'stderr.log' }
    )
    $PowerShell = (Get-Command powershell.exe).Source
    $OwnerPath = Join-Path $Workspace.workspace_root 'workspace-owner.json'
    $Owner = Get-Content -LiteralPath $OwnerPath -Raw | ConvertFrom-Json
    $PriorEnginePath = $env:UE_PATH
    try {
        Remove-Item Env:UE_PATH -ErrorAction SilentlyContinue
        foreach ($Step in $Steps) {
            $StepLog = Join-Path $Run $Step.Stdout
            $Clock = [Diagnostics.Stopwatch]::StartNew()
            $ActiveStep = $Step.Name
            Write-ProjectReleaseProgress -Status RUN -Stage $Step.Name -LogPath $StepLog
            $ErrorLog = Join-Path $Run $Step.Stderr
            $Arguments = @('-NoLogo', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $Step.Script) +
                $Step.Arguments
            $Process = Start-Process -FilePath $PowerShell `
                -ArgumentList $Arguments -WorkingDirectory $Checkout -WindowStyle Hidden -PassThru `
                -RedirectStandardOutput $StepLog `
                -RedirectStandardError $ErrorLog
            # Retain the process handle so Windows PowerShell can read its exit code after waiting.
            $null = $Process.Handle
            try {
                $Owner | Add-Member -NotePropertyName worker_process_id -NotePropertyValue $Process.Id -Force
                $Owner | Add-Member -NotePropertyName worker_process_start_utc `
                    -NotePropertyValue $Process.StartTime.ToUniversalTime().ToString('o') -Force
                $NextOwner = "$OwnerPath.next"
                $Owner | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $NextOwner -Encoding utf8
                [IO.File]::Replace($NextOwner, $OwnerPath, [NullString]::Value)
            }
            finally {
                # Unreal can leave a shared Zen cache process running after the release script exits.
                $null = Wait-ProjectReleaseProcess -Process $Process -Stage $Step.Name -Clock $Clock -LogPath $StepLog
            }
            if ($Step.Script -eq 'scripts\ue\package\release.ps1') {
                $ChildJournalRoot = Join-Path $Checkout "tmp\release\logs\$Tag"
                if (Test-Path -LiteralPath $ChildJournalRoot -PathType Container) {
                    try {
                        Copy-Item -LiteralPath $ChildJournalRoot -Destination (Join-Path $Run 'release-diagnostics') `
                            -Recurse -ErrorAction Stop
                        Write-ProjectReleaseProgress -Status INFO -Stage 'Retained child release diagnostics' `
                            -Diagnostics 'release-diagnostics'
                    }
                    catch {
                        Write-Warning 'The child release journal could not be retained.' -WarningAction Continue
                    }
                }
            }
            if ($Process.ExitCode -ne 0) {
                $CookContractLog = Join-Path $Checkout 'Saved\Logs\object_cook_contract.log'
                if (Test-Path -LiteralPath $CookContractLog -PathType Leaf) {
                    Copy-Item -LiteralPath $CookContractLog -Destination $Run
                }
                $FirstErrorLine = Get-Content -LiteralPath $ErrorLog -TotalCount 12 |
                    Where-Object { -not [string]::IsNullOrWhiteSpace($_) } | Select-Object -First 1
                Write-ProjectReleaseProgress -Status FAIL -Stage $Step.Name -Clock $Clock `
                    -LogPath $ErrorLog -ExitCode $Process.ExitCode -ErrorMessage $FirstErrorLine
                $ActiveStep = $null
                if ($FirstErrorLine) {
                    [Console]::Error.WriteLine("[Release] $FirstErrorLine")
                }
                [Console]::Error.WriteLine("[Release] $($Step.Name) exited with code $($Process.ExitCode). No unsigned release workspace was retained.")
                [Console]::Error.WriteLine("[Release] Full error log: $ErrorLog")
                $CheckError = $FirstErrorLine
                $CheckErrorLog = $ErrorLog
                $CheckExitCode = $Process.ExitCode
                exit $Process.ExitCode
            }
            Write-ProjectReleaseProgress -Status PASS -Stage $Step.Name -Clock $Clock -LogPath $StepLog -ExitCode 0
            $ActiveStep = $null
        }
    }
    finally {
        $env:UE_PATH = $PriorEnginePath
    }
    $Output = Join-Path $Checkout "tmp\release\$Tag"
    if (-not (Test-Path -LiteralPath (Join-Path $Output 'release-workspace.json') -PathType Leaf)) {
        throw "Committed release check did not produce a verified release workspace. See logs under $Run."
    }
    $ResolvedOutput = (Resolve-Path -LiteralPath $Output).Path
    $ResolvedRun = (Resolve-Path -LiteralPath $Run).Path
    if ($ResolvedOutput -cne $Output -or $ResolvedRun -cne $Run -or
        ((Get-Item -LiteralPath $ResolvedOutput).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Committed release workspace paths changed before retention.'
    }
    Move-Item -LiteralPath $ResolvedOutput -Destination (Join-Path $ResolvedRun $Tag)
    Write-Host "[OK] Unsigned committed release check: $Run\$Tag"
    $CheckOutcome = 'unsigned_release_verified'
    $CheckExitCode = 0
}
catch {
    $CheckError = $_.Exception.Message
    if ($ActiveStep) {
        Write-ProjectReleaseProgress -Status FAIL -Stage $ActiveStep -Clock $Clock -LogPath $StepLog `
            -ErrorMessage $CheckError
    }
    throw
}
finally {
    try {
        if ($Workspace -and ($null -eq $Process -or $Process.HasExited)) {
            Remove-ProjectIsolatedSourceWorkspace -ProjectRoot $ProjectRoot -WorkspaceRoot $Workspace.workspace_root
        }
    }
    catch {
        if ($CheckExitCode -eq 0) {
            $CheckOutcome = 'failed'
            $CheckExitCode = 1
            $CheckError = $_.Exception.Message
            throw
        }
        Write-ProjectReleaseProgress -Status FAIL -Stage 'Committed checkout cleanup' -ErrorMessage $_.Exception.Message
    }
    finally {
        if ($ProjectReleaseProgressPath) {
            $status = if ($CheckExitCode -ne 0) { 'FAIL' } else { 'PASS' }
            Write-ProjectReleaseProgress -Status $status -Stage $CheckStage -Clock $CheckClock `
                -Outcome $CheckOutcome -ExitCode $CheckExitCode -ErrorMessage $CheckError -LogPath $CheckErrorLog
        }
    }
}
