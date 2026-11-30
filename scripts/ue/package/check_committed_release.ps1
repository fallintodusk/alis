#Requires -Version 5.1
# License terms: see repository root LICENSE.

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$')]
    [string]$ReleaseVersion,
    [ValidatePattern('^[0-9a-f]{40}$')][string]$SourceCommit,
    [switch]$AcceptInconclusivePerformance,
    [switch]$AllowRejectedDevelopmentPreview
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..\..')).Path
. (Join-Path $PSScriptRoot 'isolated_source_workspace.ps1')

if ([version]$ReleaseVersion -lt [version]'3.0.0') {
    throw 'Committed release checks require release version 3.0.0 or later.'
}
if (-not $SourceCommit) {
    $SourceCommit = [string](& git -C $ProjectRoot rev-parse --quiet --verify 'HEAD^{commit}')
    if ($LASTEXITCODE -ne 0 -or $SourceCommit -cnotmatch '^[0-9a-f]{40}$') {
        throw 'Cannot resolve HEAD to a full release source commit.'
    }
}

$RetainDevelopmentPreview = $false
if (-not $AcceptInconclusivePerformance) {
    & git -C $ProjectRoot grep -q -F -e '[switch]$RetainDevelopmentPreviewOnPerformanceMiss' `
        $SourceCommit -- scripts/ue/package/release.ps1
    if ($LASTEXITCODE -gt 1) { throw 'Cannot inspect release support in the selected commit.' }
    $RetainDevelopmentPreview = $LASTEXITCODE -eq 0
    if (-not $RetainDevelopmentPreview) {
        Write-Warning 'The selected commit predates performance-miss preview retention. Its original release gates will run.'
    }
}

$Workspace = New-ProjectIsolatedCommittedWorkspace -ProjectRoot $ProjectRoot -SourceCommit $SourceCommit `
    -RequiredPaths @('Content', 'Plugins') -MaterializeOnCheckout
$Process = $null
try {
    $Checkout = $Workspace.checkout_root
    $EngineOverride = 'scripts/config/ue_path.local.conf'
    $LocalEngineOverride = Join-Path $ProjectRoot $EngineOverride
    if (Test-Path -LiteralPath $LocalEngineOverride -PathType Leaf) {
        & git -C $Checkout check-ignore -q -- $EngineOverride
        if ($LASTEXITCODE -ne 0) { throw 'Selected commit does not ignore the local engine override.' }
        Copy-Item -LiteralPath $LocalEngineOverride -Destination (Join-Path $Checkout $EngineOverride)
    }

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
    Write-Host "[Release] Checking $SourceCommit in a detached checkout."
    Write-Host "[Release] Output and logs: $Run"

    $ReleaseArguments = @('-ReleaseVersion', $ReleaseVersion, '-SkipSigning', '-SourceCommit', $SourceCommit)
    if ($AcceptInconclusivePerformance) { $ReleaseArguments += '-AcceptInconclusivePerformance' }
    if ($RetainDevelopmentPreview) { $ReleaseArguments += '-RetainDevelopmentPreviewOnPerformanceMiss' }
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
            Write-Host "[Release] $($Step.Name)."
            $ErrorLog = Join-Path $Run $Step.Stderr
            $Arguments = @('-NoLogo', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $Step.Script) +
                $Step.Arguments
            $Process = Start-Process -FilePath $PowerShell `
                -ArgumentList $Arguments -WorkingDirectory $Checkout -WindowStyle Hidden -PassThru `
                -RedirectStandardOutput (Join-Path $Run $Step.Stdout) `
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
                $Process.WaitForExit()
            }
            if ($Process.ExitCode -ne 0) {
                $CookContractLog = Join-Path $Checkout 'Saved\Logs\object_cook_contract.log'
                if (Test-Path -LiteralPath $CookContractLog -PathType Leaf) {
                    Copy-Item -LiteralPath $CookContractLog -Destination $Run
                }
                $FirstErrorLine = Get-Content -LiteralPath $ErrorLog -TotalCount 12 |
                    Where-Object { -not [string]::IsNullOrWhiteSpace($_) } | Select-Object -First 1
                if ($FirstErrorLine) {
                    [Console]::Error.WriteLine("[Release] $FirstErrorLine")
                }
                [Console]::Error.WriteLine("[Release] $($Step.Name) exited with code $($Process.ExitCode). No unsigned release workspace was retained.")
                [Console]::Error.WriteLine("[Release] Full error log: $ErrorLog")
                exit $Process.ExitCode
            }
        }
    }
    finally {
        $env:UE_PATH = $PriorEnginePath
    }
    $Output = Join-Path $Checkout "tmp\release\$Tag"
    $Preview = Join-Path $Checkout 'tmp\release\development-preview'
    if ($RetainDevelopmentPreview -and (Test-Path -LiteralPath $Preview)) {
        if ((Test-Path -LiteralPath $Output) -or
            ((Get-Item -LiteralPath $Preview -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Ambiguous committed release preview. See logs under $Run."
        }
        $Receipt = Get-Content -LiteralPath (Join-Path $Preview 'performance-aggregate.json') -Raw | ConvertFrom-Json
        $LaunchPath = 'package\Windows\Alis.exe'
        if ($Receipt.schema_version -ne 1 -or $Receipt.status -cne 'rejected' -or
            $Receipt.source_revision -cne $SourceCommit -or $Receipt.playtest_city -cnotin @('Kazan', 'Manhattan') -or
            $Receipt.development_package_sha256 -cnotmatch '^[0-9a-f]{64}$' -or
            $Receipt.execution_count -ne 3 -or $Receipt.total_sample_count -le 0 -or $Receipt.streaming_failures -ne 0 -or
            $Receipt.frame_p95_budget_ms -le 0 -or $Receipt.frame_p95_ms -le $Receipt.frame_p95_budget_ms -or
            -not (Test-Path -LiteralPath (Join-Path $Preview $LaunchPath) -PathType Leaf)) {
            throw "Invalid committed release preview. See logs under $Run."
        }
        $RetainedPreview = Join-Path $Run 'development-preview'
        Move-Item -LiteralPath $Preview -Destination $RetainedPreview
        Write-Warning "RELEASE REJECTED. $($Receipt.playtest_city) performance missed the release budget. $($Receipt.acceptance_reason)"
        Write-Host "[Release] Local Development playtest: $(Join-Path $RetainedPreview $LaunchPath)"
        Write-Host "[Release] Performance report: $(Join-Path $RetainedPreview 'performance-aggregate.json')"
        if (-not $AllowRejectedDevelopmentPreview) { exit 1 }
        return
    }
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
}
finally {
    if ($null -eq $Process -or $Process.HasExited) {
        Remove-ProjectIsolatedSourceWorkspace -ProjectRoot $ProjectRoot -WorkspaceRoot $Workspace.workspace_root
    }
}
