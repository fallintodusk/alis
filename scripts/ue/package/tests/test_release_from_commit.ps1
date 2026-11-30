#Requires -Version 5.1
# License terms: see repository root LICENSE.

$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..\..\..')).Path
$Fixture = Join-Path $Root ('tmp\release\commit-check-test-' + [Guid]::NewGuid().ToString('N'))
$PackageDir = Join-Path $Fixture 'scripts\ue\package'
$BackgroundWorker = $null

function Invoke-FixtureMake {
    param([string[]]$Arguments, [switch]$ExpectFailure, [string[]]$ExpectedOutput)

    Push-Location -LiteralPath $Fixture
    try {
        if ($ExpectedOutput) {
            $ErrorActionPreference = 'Continue'
            $Output = (& make @Arguments 2>&1 | ForEach-Object { [string]$_ }) -join "`n"
        }
        else {
            & make @Arguments
        }
        if (($LASTEXITCODE -ne 0) -ne $ExpectFailure.IsPresent) {
            throw "Unexpected make result for $($Arguments -join ' '): $Output"
        }
        foreach ($ExpectedText in $ExpectedOutput) {
            if (!$Output.Contains($ExpectedText)) {
                throw "Expected '$ExpectedText' in make output: $Output"
            }
        }
    }
    finally {
        Pop-Location
    }
}

try {
    $StandaloneDir = Join-Path $Fixture 'scripts\ue\standalone'
    New-Item -ItemType Directory -Path $PackageDir, (Join-Path $Fixture 'scripts\config'), `
        (Join-Path $Fixture 'Content'), (Join-Path $Fixture 'Plugins'), $StandaloneDir | Out-Null
    Copy-Item -LiteralPath (Join-Path $Root 'makefile') -Destination $Fixture
    Copy-Item -LiteralPath (Join-Path $Root 'scripts\ue\package\isolated_source_workspace.ps1') -Destination $PackageDir
    Copy-Item -LiteralPath (Join-Path $Root 'scripts\ue\package\check_committed_release.ps1') -Destination $PackageDir
    Set-Content -LiteralPath (Join-Path $Fixture 'scripts\config\ue_env.mk') -Value '# Fixture' -Encoding Ascii
    Set-Content -LiteralPath (Join-Path $Fixture '.gitignore') -Value '/tmp/', '/Saved/' -Encoding Ascii
    Set-Content -LiteralPath (Join-Path $Fixture '.gitattributes') `
        -Value '*.lfsbin filter=lfs diff=lfs merge=lfs -text' -Encoding Ascii
    Set-Content -LiteralPath (Join-Path $Fixture 'Content\fixture.txt') -Value 'older' -Encoding Ascii
    Set-Content -LiteralPath (Join-Path $Fixture 'Plugins\fixture.txt') -Value 'plugin' -Encoding Ascii
    foreach ($Index in 0..127) {
        $Asset = 'Content\tracked-release-asset-with-lfs-content-{0:D3}.lfsbin' -f $Index
        Set-Content -LiteralPath (Join-Path $Fixture $Asset) -Value ('fixture asset ' * 256) -Encoding Ascii
    }
    @'
$ErrorActionPreference = 'Stop'
$Head = & git rev-parse HEAD
New-Item -ItemType Directory -Path 'Saved' | Out-Null
Set-Content -LiteralPath 'Saved\editor-built.txt' -Value $Head -Encoding Ascii
'@ | Set-Content -LiteralPath (Join-Path $StandaloneDir 'build.ps1') -Encoding Ascii
    @'
param($ReleaseVersion, $SourceCommit, [switch]$SkipSigning, [switch]$RetainDevelopmentPreviewOnPerformanceMiss)
$ErrorActionPreference = 'Stop'
$Head = & git rev-parse HEAD
if (!$SkipSigning -or $Head -cne $SourceCommit -or @(git status --porcelain).Count -ne 0) {
    throw 'Fixture requires an unsigned invocation from the clean pinned commit.'
}
if ((Get-Content -LiteralPath 'Content\tracked-release-asset-with-lfs-content-127.lfsbin' -TotalCount 1) -notlike 'fixture asset *') {
    throw 'Fixture requires materialized LFS content.'
}
if ((Get-Content -LiteralPath 'Saved\editor-built.txt' -Raw).Trim() -cne $Head) {
    throw 'Fixture requires the Editor build from the pinned checkout before cooking.'
}
if ($ReleaseVersion -eq '3.0.1') { throw 'Fixture rejected the release.' }
if ($ReleaseVersion -in @('3.0.2', '3.0.3')) {
    if (!$RetainDevelopmentPreviewOnPerformanceMiss) { throw 'Fixture performance budget missed.' }
    $Preview = 'tmp\release\development-preview'
    New-Item -ItemType Directory -Path "$Preview\package\Windows" -Force | Out-Null
    Set-Content -LiteralPath "$Preview\package\Windows\Alis.exe" -Value 'same cooked payload' -Encoding Ascii
    @{
        schema_version = 1; source_revision = $Head; status = 'rejected'; execution_count = 3; playtest_city = 'Kazan'
        streaming_failures = 0; development_package_sha256 = 'a' * 64; total_sample_count = 900
        frame_p95_ms = 21.936; frame_p95_budget_ms = 16.67
        acceptance_reason = 'Pooled Frame p95 21.936 ms exceeded the 16.670 ms budget.'
    } | ConvertTo-Json | Set-Content -LiteralPath "$Preview\performance-aggregate.json" -Encoding Ascii
    return
}
$Payload = (Get-Content -LiteralPath 'Content\fixture.txt' -Raw).Trim()
$Background = if ($Payload -eq 'latest') {
    $SharedRoot = Split-Path -Parent (& git rev-parse --path-format=absolute --git-common-dir)
    Start-Process -FilePath (Get-Command powershell.exe).Source `
        -ArgumentList '-NoProfile', '-Command', 'Start-Sleep -Seconds 45' `
        -WorkingDirectory $SharedRoot -WindowStyle Hidden -PassThru
}
$Output = Join-Path (Get-Location).Path "tmp\release\v$ReleaseVersion"
New-Item -ItemType Directory -Path $Output | Out-Null
[ordered]@{
    source_commit = $Head
    content = $Payload
    background_pid = $Background.Id
    background_started = if ($Background) { $Background.StartTime.ToUniversalTime().ToString('o') }
} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Output 'release-workspace.json') -Encoding Ascii
'@ | Set-Content -LiteralPath (Join-Path $PackageDir 'release.ps1') -Encoding Ascii

    & git -C $Fixture init -q
    & git -C $Fixture config core.autocrlf false
    if ($LASTEXITCODE -ne 0) { throw 'Could not configure fixture line endings.' }
    & git -C $Fixture lfs install --local
    if ($LASTEXITCODE -ne 0) { throw 'Could not configure Git LFS in the fixture.' }
    & git -C $Fixture add -- .
    & git -C $Fixture -c user.name=release-test -c user.email=release-test@localhost commit -q -m 'older'
    if ($LASTEXITCODE -ne 0) { throw 'Could not commit the first fixture.' }
    $Older = & git -C $Fixture rev-parse HEAD
    Set-Content -LiteralPath (Join-Path $Fixture 'Content\fixture.txt') -Value 'latest' -Encoding Ascii
    & git -C $Fixture -c user.name=release-test -c user.email=release-test@localhost commit -qam 'latest'
    if ($LASTEXITCODE -ne 0) { throw 'Could not commit the second fixture.' }
    $Latest = & git -C $Fixture rev-parse HEAD
    Set-Content -LiteralPath (Join-Path $Fixture 'Content\fixture.txt') -Value 'uncommitted' -Encoding Ascii
    Set-Content -LiteralPath (Join-Path $Fixture 'untracked.txt') -Value 'operator-owned' -Encoding Ascii
    $StatusBefore = @(git -C $Fixture status --porcelain=v1 --untracked-files=all) -join "`n"
    $WorktreesBefore = @(git -C $Fixture worktree list --porcelain) -join "`n"

    Invoke-FixtureMake @('release', '3.0.0', 'RELEASE_SIGN=0', 'IGNORE_LOCAL_CHANGES=1')
    Invoke-FixtureMake @('release', '3.0.0', 'RELEASE_SIGN=0', 'IGNORE_LOCAL_CHANGES=1', "SOURCE_COMMIT=$Older")
    $Checks = Join-Path $Fixture 'tmp\release\commit-check'
    $Receipts = @(Get-ChildItem -LiteralPath $Checks -Recurse -Filter 'release-workspace.json' |
        ForEach-Object { Get-Content -LiteralPath $_.FullName -Raw | ConvertFrom-Json })
    if ($Receipts.Count -ne 2 -or
        @($Receipts | Where-Object { $_.source_commit -ceq $Latest -and $_.content -ceq 'latest' }).Count -ne 1 -or
        @($Receipts | Where-Object { $_.source_commit -ceq $Older -and $_.content -ceq 'older' }).Count -ne 1) {
        throw 'Commit check did not retain packages from both requested commits.'
    }
    $LatestReceipt = $Receipts | Where-Object source_commit -CEQ $Latest
    $BackgroundWorker = Get-Process -Id $LatestReceipt.background_pid -ErrorAction SilentlyContinue
    if (-not $BackgroundWorker -or
        $BackgroundWorker.StartTime.ToUniversalTime().ToString('o') -cne $LatestReceipt.background_started) {
        $BackgroundWorker = $null
        throw 'Release check waited for the background worker to exit.'
    }
    Invoke-FixtureMake @('release', '3.0.1', 'RELEASE_SIGN=0', 'IGNORE_LOCAL_CHANGES=1') -ExpectFailure `
        -ExpectedOutput @('Fixture rejected the release.', 'No unsigned release workspace was retained.')
    Invoke-FixtureMake @('release', '3.0.0', 'IGNORE_LOCAL_CHANGES=1') -ExpectFailure
    Invoke-FixtureMake @('release', '3.0.2', 'RELEASE_SIGN=0', 'IGNORE_LOCAL_CHANGES=1') `
        -ExpectedOutput @('WARNING', 'RELEASE REJECTED', 'Pooled Frame p95 21.936 ms', 'Windows\Alis.exe')

    $SavedErrorPreference = $ErrorActionPreference
    try {
        $ErrorActionPreference = 'Continue'
        $StrictOutput = (& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PackageDir 'check_committed_release.ps1') `
            -ReleaseVersion '3.0.3' -SourceCommit $Older 2>&1 | ForEach-Object { [string]$_ }) -join "`n"
        $StrictExitCode = $LASTEXITCODE
    }
    finally { $ErrorActionPreference = $SavedErrorPreference }
    if ($StrictExitCode -eq 0 -or $StrictOutput -notmatch 'RELEASE REJECTED') {
        throw "Strict rehearsal must fail on a retained rejected preview: $StrictOutput"
    }

    foreach ($Expected in @(@{ Tag = 'v3.0.2'; Commit = $Latest }, @{ Tag = 'v3.0.3'; Commit = $Older })) {
        $PreviewRuns = @(Get-ChildItem -LiteralPath (Join-Path $Checks $Expected.Tag) -Directory)
        if ($PreviewRuns.Count -ne 1) { throw 'Expected one retained preview run.' }
        $PreviewRoot = Join-Path $PreviewRuns[0].FullName 'development-preview'
        $PreviewReceipt = Get-Content -LiteralPath "$PreviewRoot\performance-aggregate.json" -Raw | ConvertFrom-Json
        if ((Get-Content -LiteralPath "$PreviewRoot\package\Windows\Alis.exe" -Raw).Trim() -cne 'same cooked payload' -or
            $PreviewReceipt.source_revision -cne $Expected.Commit -or $PreviewReceipt.status -cne 'rejected' -or
            (Test-Path -LiteralPath (Join-Path $PreviewRuns[0].FullName $Expected.Tag)) -or
            (Test-Path -LiteralPath (Join-Path (Join-Path $Fixture 'tmp\release') $Expected.Tag))) {
            throw 'Performance rejection must retain only the exact preview and its evidence.'
        }
    }

    $FailureLogs = @(Get-ChildItem -LiteralPath (Join-Path $Checks 'v3.0.1') -Recurse -Filter 'stderr.log')
    if ($FailureLogs.Count -ne 1 -or (Get-Content -LiteralPath $FailureLogs[0].FullName -Raw) -notmatch 'Fixture rejected') {
        throw 'Failed commit check did not retain its error log.'
    }
    if ((Test-Path -LiteralPath (Join-Path $Fixture 'tmp\release\v3.0.0')) -or
        $StatusBefore -cne (@(git -C $Fixture status --porcelain=v1 --untracked-files=all) -join "`n") -or
        $WorktreesBefore -cne (@(git -C $Fixture worktree list --porcelain) -join "`n") -or
        (Get-Content -LiteralPath (Join-Path $Fixture 'Content\fixture.txt') -Raw).Trim() -cne 'uncommitted' -or
        (Get-Content -LiteralPath (Join-Path $Fixture 'untracked.txt') -Raw).Trim() -cne 'operator-owned') {
        throw 'Commit check changed the caller checkout or left a detached worktree.'
    }
    Write-Host '[OK] Unsigned commit-check entrypoint passed.'
}
finally {
    if ($BackgroundWorker) {
        Stop-Process -InputObject $BackgroundWorker -ErrorAction SilentlyContinue
        [void]$BackgroundWorker.WaitForExit(5000)
    }
    if (Test-Path -LiteralPath $Fixture) {
        $ResolvedFixture = (Resolve-Path -LiteralPath $Fixture).Path
        if ($ResolvedFixture -cne $Fixture) { throw "Unexpected fixture path: $ResolvedFixture" }
        Remove-Item -LiteralPath $ResolvedFixture -Recurse -Force
    }
}
