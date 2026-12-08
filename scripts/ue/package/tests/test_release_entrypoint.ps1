#Requires -Version 5.1
# License terms: see repository root LICENSE.

$ErrorActionPreference = "Stop"
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$PackageDir = Split-Path -Parent $ScriptDir
$ProjectRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PackageDir))
$ReleaseScript = Join-Path $PackageDir "release.ps1"
$TestParent = Join-Path $ProjectRoot "tmp\release"
$TestRoot = Join-Path $TestParent "v2.0.97"
$ReleaseDir = $TestRoot
$WorkspaceRoot = Join-Path $TestParent "v2.0.98"
$SchemaMismatchRoot = Join-Path $TestParent ("schema-mismatch-" + [Guid]::NewGuid().ToString("N"))
$FinalRemote = Join-Path $TestParent ("final-source-fixture-" + [Guid]::NewGuid().ToString("N"))
$GuardCheckout = Join-Path $TestParent ('source-fixture-' + [Guid]::NewGuid().ToString('N'))
$GuardPackageDir = Join-Path $GuardCheckout 'scripts\ue\package'
$GuardScript = Join-Path $GuardPackageDir 'release.ps1'
$GuardInputRoot = Join-Path $GuardCheckout 'tmp\release\inputs'
$GuardReleaseRoot = Join-Path $GuardCheckout 'tmp\release\v3.0.0'
$ScratchMarker = 'foreign-fixture-' + [Guid]::NewGuid().ToString('N')
$EphemeralRoots = @(
    (Join-Path $TestParent "work\$ScratchMarker"),
    (Join-Path $TestParent "c\$ScratchMarker"),
    (Join-Path $TestParent "final-public-source\$ScratchMarker")
)

$ReleaseSource = Get-Content -LiteralPath $ReleaseScript -Raw
if ($ReleaseSource -match '-Mode\s+Accept' -or
    $ReleaseSource -match 'After the Shipping walkthrough') {
    throw "Release entrypoint must not stop for a separate Candidate approval."
}
if ($ReleaseSource -match '\bRead-Host\b' -or
    $ReleaseSource -match 'Type\s+APPROVE') {
    throw "The signed release command is the approval action; only GPG may prompt."
}
if ($ReleaseSource -notmatch '(?s)Invoke-PythonReleaseTool\s+-Arguments\s+@\(\s*"approve".*?"--approve-product-terms-and-rights"') {
    throw "The signed release command must record Product, terms, and rights approval automatically."
}
function Write-PendingRelease {
    param(
        [string]$Directory,
        [string]$Status = "pending_owner_approval",
        [string]$Schema = "alis-release-manifest-v3",
        [string]$ReleaseVersion = "2.0.97"
    )

    New-Item -ItemType Directory -Path $Directory -Force | Out-Null
    $ManifestDirectory = $Directory
    $PlayerSource = $null
    if ($Schema -eq "alis-release-manifest-v3") {
        $Game = Join-Path $Directory "game"
        $ManifestDirectory = Join-Path $Directory "github"
        $Shipping = Join-Path $Game "Alis\Binaries\Win64\Alis-Win64-Shipping.exe"
        New-Item -ItemType Directory -Path (Split-Path -Parent $Shipping), $ManifestDirectory -Force | Out-Null
        Set-Content -LiteralPath $Shipping -Value "shipping" -Encoding Ascii
        Set-Content -LiteralPath (Join-Path $Game "Alis.exe") -Value "game" -Encoding Ascii
        Set-Content -LiteralPath (Join-Path $Directory "package_summary.txt") -Value "accepted" -Encoding Ascii
        $PackageTree = & python (Join-Path $PackageDir "release_workspace.py") package-tree --workspace-root $Directory
        if ($LASTEXITCODE -ne 0) {
            throw "Could not prepare release workspace package identity."
        }
        $PlayerSource = @{
            package_tree_sha256 = [string]$PackageTree
            shipping_executable_sha256 = (Get-FileHash -LiteralPath $Shipping -Algorithm SHA256).Hash.ToLowerInvariant()
        }
        [ordered]@{
            schema = "alis-release-workspace-v1"
            status = "complete"
            release_version = $ReleaseVersion
            release_tag = "v$ReleaseVersion"
        } | ConvertTo-Json -Depth 4 |
            Set-Content -LiteralPath (Join-Path $Directory "release-workspace.json") -Encoding Ascii
    }
    $PayloadPath = Join-Path $ManifestDirectory "fixture.bin"
    [IO.File]::WriteAllBytes($PayloadPath, [byte[]](1, 2, 3, 4))
    $Payload = Get-Item -LiteralPath $PayloadPath
    $Manifest = [ordered]@{
        schema = $Schema
        status = $Status
        release_version = $ReleaseVersion
        release_tag = "v$ReleaseVersion"
        public_source = @{ revision = ('a' * 40); tree = ('b' * 40) }
        unresolved_count = 0
        product_review = if ($Status -eq "ready_for_signature") {
            @{ status = "accepted" }
        } else {
            @{ status = "pending_owner_approval" }
        }
        rights_review = if ($Status -eq "ready_for_signature") {
            @{ status = "accepted" }
        } else {
            @{ status = "pending_owner_approval" }
        }
        player_source = $PlayerSource
        artifacts = @(
            [ordered]@{
                name = $Payload.Name
                byte_size = $Payload.Length
                sha256 = (Get-FileHash -LiteralPath $PayloadPath -Algorithm SHA256).Hash.ToLowerInvariant()
            }
        )
    }
    $Manifest | ConvertTo-Json -Depth 8 |
        Set-Content -LiteralPath (Join-Path $ManifestDirectory "release_manifest.json") -Encoding Ascii
}

function Get-InventoryDigest {
    param([string]$Directory)

    return @(
        Get-ChildItem -LiteralPath $Directory -File -Recurse |
            Sort-Object FullName |
            ForEach-Object {
                $Relative = $_.FullName.Substring($Directory.TrimEnd('\', '/').Length + 1)
                "{0}|{1}" -f $Relative, (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash
            }
    ) -join "`n"
}

function Assert-Fails {
    param(
        [scriptblock]$Action,
        [string]$MessagePattern
    )

    $Failed = $false
    try {
        & $Action
    }
    catch {
        $Failed = $_.Exception.Message -like $MessagePattern
    }
    if (-not $Failed) {
        throw "Expected failure matching: $MessagePattern"
    }
}

if (Test-Path -LiteralPath $TestRoot) {
    throw "Release entrypoint fixture already exists: $TestRoot"
}
if (Test-Path -LiteralPath $WorkspaceRoot) {
    throw "Release workspace fixture already exists: $WorkspaceRoot"
}
try {
    $GuardConfigDir = Join-Path $GuardCheckout 'scripts\config'
    $GuardWorldDir = Join-Path $GuardCheckout 'scripts\ue\world'
    $GuardPerformanceDir = Join-Path $GuardWorldDir 'test\performance'
    $GuardEnvironment = Join-Path $GuardCheckout 'tools\World\ExecutionEnvironment'
    New-Item -ItemType Directory -Path $GuardConfigDir, $GuardPackageDir, $GuardPerformanceDir, $GuardEnvironment | Out-Null
    Copy-Item -LiteralPath (Join-Path $ProjectRoot 'Makefile') -Destination $GuardCheckout
    '# Fixture' | Set-Content -LiteralPath (Join-Path $GuardConfigDir 'ue_env.mk') -Encoding Ascii
    Copy-Item -LiteralPath $ReleaseScript, (Join-Path $PackageDir 'release_platforms.py'), `
        (Join-Path $PackageDir 'release_check_policy.ps1'), `
        (Join-Path $PackageDir 'release_workspace_lock.ps1'), `
        (Join-Path $PackageDir 'release_progress.ps1'), (Join-Path $PackageDir 'prepare_release.py'), `
        (Join-Path $PackageDir 'release_workspace.py'), (Join-Path $PackageDir 'release_performance.py') `
        -Destination $GuardPackageDir
    'fixture terms' | Set-Content -LiteralPath (Join-Path $GuardCheckout 'PRODUCT_TERMS.txt') -Encoding Ascii
    '{}' | Set-Content -LiteralPath (Join-Path $GuardCheckout 'fixture.json') -Encoding Ascii
    @'
$root = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
if (Test-Path -LiteralPath (Join-Path $root 'tmp\deny-python')) { throw 'Fixture pinned Python unavailable.' }
(Get-Command python).Source
exit 0
'@ | Set-Content -LiteralPath (Join-Path $GuardEnvironment 'resolve_python_host.ps1') -Encoding Ascii
    '/tmp/' | Set-Content -LiteralPath (Join-Path $GuardCheckout '.gitignore') -Encoding Ascii
    @'
param($Mode, $ReleaseVersion, [switch]$AcceptInconclusivePerformance, [switch]$SkipPerformanceBenchmark, [switch]$RequireMeasuredPerformance)
if ($ReleaseVersion -eq '3.0.2') { return '{"state":"candidate_missing"}' }
'{"state":"accepted","composite":"fixture.json"}'
'@ | Set-Content -LiteralPath (Join-Path $GuardWorldDir 'accept_playable_tour_candidate.ps1') -Encoding Ascii
    @'
param([switch]$AcceptInconclusivePerformance, [switch]$SkipPerformanceBenchmark)
if ($SkipPerformanceBenchmark) { throw 'Fixture started correctness-only player validation.' }
if (!$AcceptInconclusivePerformance) { throw 'Fixture pooled performance rejected.' }
throw 'Fixture continued after the performance budget miss.'
'@ | Set-Content -LiteralPath (Join-Path $GuardPerformanceDir 'run_kazan_playable_tour.ps1') -Encoding Ascii
    $PublicInputScript = Join-Path $PackageDir 'prepare_release_inputs.ps1'
    $PublicInputAst = [System.Management.Automation.Language.Parser]::ParseFile($PublicInputScript, [ref]$null, [ref]$null)
    $PublicInputBody = @'
$root = (& git -C $PSScriptRoot rev-parse --show-toplevel).Replace('/', '\')
if ($env:RELEASE_CHECKS -ceq 'performance=off,reinstall=off' -and ($DisabledChecks -join ',') -cne 'reinstall') {
    throw 'Fixture did not receive the requested reinstall omission.'
}
if ($ReleaseVersion -ne '3.0.2' -and -not (Test-Path -LiteralPath (Join-Path $root 'tmp\enable-checkpoint'))) {
    throw "Fixture received source commit: $SourceCommit"
}
if ($SourceCommit -cne (& git -C $root rev-parse HEAD)) { throw 'Fixture received wrong source commit.' }
if (Test-Path -LiteralPath $InputRoot) { throw 'Public input preparation received a nonempty destination.' }
foreach ($directory in 'public-source', 'developer', 'reports') {
    New-Item -ItemType Directory -Path (Join-Path $InputRoot $directory) -Force | Out-Null
}
foreach ($file in 'developer/fixture.developer-payload.json', 'developer/fixture.notices.json',
        'reports/effective-component-manifest.json', 'reports/developer-dependency-report.json',
        'reports/public-source-privacy.json', 'reports/public-world-map-load.json') {
    '{}' | Set-Content -LiteralPath (Join-Path $InputRoot $file) -Encoding Ascii
}
New-Item -ItemType Directory -Path (Join-Path $root 'Saved\PackageRelease\KazanPlayableTour\Candidate') -Force | Out-Null
exit 0
'@
    ($PublicInputAst.ParamBlock.Extent.Text + "`n" + $PublicInputBody) |
        Set-Content -LiteralPath (Join-Path $GuardPackageDir 'prepare_release_inputs.ps1') -Encoding Ascii
    @'
param($ReleaseDir)
$root = (& git -C $PSScriptRoot rev-parse --show-toplevel).Replace('/', '\')
Move-Item -LiteralPath (Join-Path $root 'tmp\assembled-fixture') -Destination $ReleaseDir
exit 0
'@ | Set-Content -LiteralPath (Join-Path $GuardPackageDir 'prepare_release.ps1') -Encoding Ascii
    'throw "Signing was reached before review."' |
        Set-Content -LiteralPath (Join-Path $GuardPackageDir 'sign_release.ps1') -Encoding Ascii
    '/Saved/' | Add-Content -LiteralPath (Join-Path $GuardCheckout '.gitignore') -Encoding Ascii
    & git -C $GuardCheckout init -q
    if ($LASTEXITCODE -ne 0) { throw 'Could not initialize the release source fixture.' }
    New-Item -ItemType Directory -Path $GuardInputRoot -Force | Out-Null
    $GuardSentinel = Join-Path $GuardInputRoot 'sentinel.txt'
    'protected' | Set-Content -LiteralPath $GuardSentinel -Encoding Ascii
    Assert-Fails -MessagePattern '*resolve*HEAD*' -Action {
        & $GuardScript -ReleaseVersion '3.0.0' -SkipSigning
    }
    & git -C $GuardCheckout add -- .gitignore Makefile scripts tools PRODUCT_TERMS.txt fixture.json
    & git -C $GuardCheckout -c user.name=release-test -c user.email=release-test@localhost commit -q -m 'fixture'
    if ($LASTEXITCODE -ne 0) { throw 'Could not commit the release source fixture.' }
    $GuardHead = & git -C $GuardCheckout rev-parse HEAD
    Assert-Fails -MessagePattern '*requires SOURCE_COMMIT*' -Action {
        & $GuardScript -ReleaseVersion '3.0.0' -SourceCommit 'HEAD'
    }
    Assert-Fails -MessagePattern '*does not match*HEAD*' -Action {
        & $GuardScript -ReleaseVersion '3.0.0' -SourceCommit ('a' * 40)
    }
    $GuardDirtyFile = Join-Path $GuardCheckout 'untracked.txt'
    'uncommitted' | Set-Content -LiteralPath $GuardDirtyFile -Encoding Ascii
    Assert-Fails -MessagePattern '*requires a clean frozen source checkout*' -Action {
        & $GuardScript -ReleaseVersion '3.0.0' -SkipSigning
    }
    if ((Get-Content -LiteralPath $GuardSentinel -Raw).Trim() -cne 'protected' -or
        (Test-Path -LiteralPath $GuardReleaseRoot)) {
        throw 'Rejected frozen source changed the existing release state.'
    }
    Remove-Item -LiteralPath $GuardDirtyFile
    $DenyPython = Join-Path $GuardCheckout 'tmp\deny-python'
    New-Item -ItemType File -Path $DenyPython | Out-Null
    Assert-Fails -MessagePattern '*Fixture pinned Python unavailable*' -Action {
        & $GuardScript -ReleaseVersion '3.0.2' -SkipSigning
    }
    $FailureLog = Get-ChildItem -LiteralPath (Join-Path $GuardCheckout 'tmp\release\logs\v3.0.2') `
        -Recurse -File -Filter 'progress.jsonl' | Select-Object -First 1
    $FailureEvents = @(Get-Content -LiteralPath $FailureLog.FullName | ForEach-Object { $_ | ConvertFrom-Json })
    if ($FailureEvents[-1].stage -ne 'Release 3.0.2' -or $FailureEvents[-1].status -ne 'FAIL' -or
        $FailureEvents[-1].error -notlike '*Fixture pinned Python unavailable*' -or
        $null -eq $FailureEvents[-1].elapsed_seconds) {
        throw 'The journal did not close the failed attempt with its original error and total time.'
    }
    if (-not (Test-Path -LiteralPath $GuardSentinel)) {
        throw 'A missing prerequisite changed release inputs before source admission.'
    }
    Remove-Item -LiteralPath $DenyPython
    & {
        $ErrorActionPreference = 'Continue'
        $MakeOutput = (& make -C $GuardCheckout release 3.0.0 2>&1 | ForEach-Object { [string]$_ }) -join "`n"
        if ($LASTEXITCODE -eq 0 -or -not $MakeOutput.Contains("Fixture received source commit: $GuardHead")) {
            throw "Default make release did not pass HEAD to release preparation: $MakeOutput"
        }
    }
    Assert-Fails -MessagePattern "Fixture received source commit: $GuardHead" -Action {
        & $GuardScript -ReleaseVersion '3.0.0' -SkipSigning
    }
    Assert-Fails -MessagePattern "Fixture received source commit: $GuardHead" -Action {
        & $GuardScript -ReleaseVersion '3.0.0' -SkipSigning -SourceCommit $GuardHead
    }
    $RetainedSource = Join-Path $GuardInputRoot 'v3.0.1\public-source'
    $StaleInputRoot = Join-Path $GuardInputRoot 'v3.0.2'
    New-Item -ItemType Directory -Path $RetainedSource, $StaleInputRoot | Out-Null
    'retained reviewed source' | Set-Content -LiteralPath (Join-Path $RetainedSource 'fixture.txt') -Encoding Ascii
    $RetainedBefore = Get-InventoryDigest -Directory $RetainedSource
    $StaleInput = Join-Path $StaleInputRoot 'stale.txt'
    'stale source' | Set-Content -LiteralPath $StaleInput -Encoding Ascii
    foreach ($UnsafeInput in $GuardInputRoot, (Split-Path -Parent $RetainedSource)) {
        Assert-Fails -MessagePattern '*InputRoot overlaps the managed release input store*' -Action {
            & $GuardScript -ReleaseVersion '3.0.2' -SkipSigning -InputRoot $UnsafeInput
        }
    }
    $CustomInput = Join-Path $GuardCheckout 'tmp\custom-inputs'
    New-Item -ItemType Directory -Path $CustomInput | Out-Null
    'explicit input' | Set-Content -LiteralPath (Join-Path $CustomInput 'fixture.txt') -Encoding Ascii
    $CustomBefore = Get-InventoryDigest -Directory $CustomInput
    Assert-Fails -MessagePattern 'Public input preparation received a nonempty destination.' -Action {
        & $GuardScript -ReleaseVersion '3.0.2' -SkipSigning -InputRoot $CustomInput
    }
    if ((Get-InventoryDigest -Directory $CustomInput) -cne $CustomBefore) {
        throw 'Fresh preparation modified an explicitly supplied input directory.'
    }
    Assert-Fails -MessagePattern 'Fixture continued after the performance budget miss.' -Action {
        & $GuardScript -ReleaseVersion '3.0.2' -SkipSigning
    }
    if (!(Test-Path -LiteralPath $RetainedSource) -or
        (Get-InventoryDigest -Directory $RetainedSource) -cne $RetainedBefore -or
        (Test-Path -LiteralPath $StaleInput)) {
        throw 'Fresh preparation must replace only the requested version inputs.'
    }
    & {
        $ErrorActionPreference = 'Continue'
        $Fast = (& make -C $GuardCheckout release 3.0.2 'RELEASE_CHECKS=performance=off,reinstall=off' 2>&1) -join "`n"
        if ($LASTEXITCODE -eq 0 -or $Fast -notmatch 'Fixture started correctness-only player validation') {
            throw "Make did not select correctness-only player validation. $Fast"
        }
        $Reuse = (& make -C $GuardCheckout release 3.0.2 'RELEASE_CHECKS=performance=reuse' 2>&1) -join "`n"
        if ($LASTEXITCODE -eq 0 -or $Reuse -notmatch 'Performance reuse requires a current candidate' -or
                $Reuse -match '\[RUN\] Public release inputs') {
            throw "Performance reuse started work without compatible measured evidence. $Reuse"
        }
        $Diagnostic = (& make -C $GuardCheckout release 3.0.2 RELEASE_SIGN=0 'RELEASE_CHECKS=dependency=off') -join "`n"
        if ($LASTEXITCODE -ne 0 -or $Diagnostic -notmatch 'diagnostic_only' -or
                $Diagnostic -match '\[RUN\] Player candidate validation|\[CHECKPOINT\]' -or
                (Test-Path -LiteralPath (Join-Path $GuardCheckout 'tmp\release\v3.0.2'))) {
            throw "Public diagnostics produced a release candidate or ran player validation. $Diagnostic"
        }
    }
    Write-PendingRelease -Directory (Join-Path $GuardCheckout 'tmp\assembled-fixture') -ReleaseVersion '3.0.0'
    New-Item -ItemType File -Path (Join-Path $GuardCheckout 'tmp\enable-checkpoint') | Out-Null
    $Checkpoint = (& make -C $GuardCheckout release 3.0.0) -join "`n"
    if ($LASTEXITCODE -ne 0 -or $Checkpoint -notmatch '\[CHECKPOINT\]' -or
        $Checkpoint -notmatch [regex]::Escape("Source admission $GuardHead") -or
        (Test-Path -LiteralPath (Join-Path $GuardReleaseRoot 'github\SHA256SUMS.txt.asc'))) {
        throw "Plain Make did not pin HEAD and stop at the unsigned checkpoint: $Checkpoint"
    }
    $ProgressLog = ($Checkpoint -split "`n" | Where-Object { $_ -match '^\[Release\] Progress log ' }) `
        -replace '^\[Release\] Progress log ', ''
    $Stages = @(Get-Content -LiteralPath $ProgressLog | ForEach-Object { $_ | ConvertFrom-Json })
    if (-not ($Stages | Where-Object { $_.stage -eq 'Release workspace assembly' -and $_.status -eq 'PASS' }) -or
        -not ($Stages | Where-Object { $_.stage -eq 'Release review' -and $_.status -eq 'WAIT' }) -or
        $Stages[-1].stage -ne 'Release 3.0.0' -or $Stages[-1].status -ne 'PASS' -or
        $Stages[-1].outcome -ne 'review_pending' -or $null -eq $Stages[-1].elapsed_seconds) {
        throw 'The journal did not retain the observed assembly and review stages.'
    }
    $BeforeResume = Get-InventoryDigest -Directory $GuardReleaseRoot
    $Resume = (& make -C $GuardCheckout release 3.0.0 RELEASE_SIGN=0) -join "`n"
    if ($LASTEXITCODE -ne 0 -or (Get-InventoryDigest -Directory $GuardReleaseRoot) -cne $BeforeResume) {
        throw 'Resuming the 3.0.0 checkpoint changed the retained candidate.'
    }
    $ResumeLog = ($Resume -split "`n" | Where-Object { $_ -match '^\[Release\] Progress log ' }) `
        -replace '^\[Release\] Progress log ', ''
    $ResumeEvents = @(Get-Content -LiteralPath $ResumeLog | ForEach-Object { $_ | ConvertFrom-Json })
    if (-not ($ResumeEvents | Where-Object {
            $_.stage -eq 'Release workspace recovery and verification' -and $_.status -eq 'PASS'
        }) -or $ResumeEvents[-1].outcome -ne 'unsigned_release_verified') {
        throw 'The journal did not close the recovery and unsigned resume stages.'
    }
    $InterruptedManifestPath = Join-Path $GuardReleaseRoot 'github\release_manifest.json'
    $InterruptedManifest = Get-Content -LiteralPath $InterruptedManifestPath -Raw | ConvertFrom-Json
    $InterruptedManifest.player_source | Add-Member -NotePropertyName revision -NotePropertyValue $GuardHead
    $InterruptedManifest.player_source | Add-Member -NotePropertyName source_state_sha256 -NotePropertyValue ('a' * 64)
    $InterruptedManifest | Add-Member -NotePropertyName performance_review -NotePropertyValue @{
        status = 'not_run'; operator_decision = 'not_required'; source_revision = $GuardHead
        source_state_sha256 = $InterruptedManifest.player_source.source_state_sha256
        shipping_executable_sha256 = $InterruptedManifest.player_source.shipping_executable_sha256
        shipping_package_sha256 = $InterruptedManifest.player_source.package_tree_sha256
    }
    $InterruptedManifest | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $InterruptedManifestPath -Encoding Ascii
    $InterruptedStatePath = Join-Path $GuardReleaseRoot 'release-workspace.json'
    $InterruptedState = Get-Content -LiteralPath $InterruptedStatePath -Raw | ConvertFrom-Json
    $InterruptedState.status = 'awaiting_game_adoption'
    $InterruptedState | ConvertTo-Json | Set-Content -LiteralPath $InterruptedStatePath -Encoding Ascii
    $Candidate = Join-Path $GuardCheckout 'Saved\PackageRelease\KazanPlayableTour\Candidate'
    Move-Item -LiteralPath (Join-Path $GuardReleaseRoot 'game') -Destination (Join-Path $Candidate 'Windows')
    Move-Item -LiteralPath (Join-Path $GuardReleaseRoot 'package_summary.txt') -Destination $Candidate
    $WorkspaceBeforeConflict = Get-InventoryDigest -Directory $GuardReleaseRoot
    $CandidateBeforeConflict = Get-InventoryDigest -Directory $Candidate
    & {
        $ErrorActionPreference = 'Continue'
        $Conflict = (& make -C $GuardCheckout release 3.0.0 RELEASE_SIGN=0 'RELEASE_CHECKS=performance=run' 2>&1) -join "`n"
        if ($LASTEXITCODE -eq 0 -or $Conflict -notmatch 'performance evidence differs from RELEASE_CHECKS') {
            throw "Conflicting performance mode did not refuse the interrupted release. $Conflict"
        }
    }
    if (!(Test-Path -LiteralPath $Candidate -PathType Container) -or
        (Get-InventoryDigest -Directory $Candidate) -cne $CandidateBeforeConflict -or
        (Get-InventoryDigest -Directory $GuardReleaseRoot) -cne $WorkspaceBeforeConflict) {
        throw 'A conflicting performance mode changed the interrupted workspace or moved its Candidate.'
    }
    & make -C $GuardCheckout release 3.0.0 RELEASE_SIGN=0 'RELEASE_CHECKS=performance=off'
    if ($LASTEXITCODE -ne 0 -or (Test-Path -LiteralPath (Join-Path $Candidate 'Windows'))) {
        throw 'The matching performance mode did not complete game adoption.'
    }
    Write-PendingRelease -Directory $SchemaMismatchRoot -ReleaseVersion "3.0.0"
    & $ReleaseScript -ReleaseVersion "3.0.0" -ReleaseDir $SchemaMismatchRoot -SkipSigning
    if (-not $?) { throw "Windows-only 3.0.0 workspace did not resume without Linux." }
    $StatePath = Join-Path $SchemaMismatchRoot "release-workspace.json"
    $State = Get-Content -LiteralPath $StatePath -Raw | ConvertFrom-Json
    $State.schema = "alis-release-workspace-unknown"
    $State | ConvertTo-Json | Set-Content -LiteralPath $StatePath -Encoding Ascii
    $RejectedBefore = Get-InventoryDigest -Directory $SchemaMismatchRoot
    Assert-Fails -MessagePattern "*Unsupported release workspace schema*" -Action {
        & $ReleaseScript -ReleaseVersion "3.0.0" -ReleaseDir $SchemaMismatchRoot -SkipSigning
    }
    if ($RejectedBefore -cne (Get-InventoryDigest -Directory $SchemaMismatchRoot)) {
        throw "Rejected workspace schema changed the existing release."
    }

    Write-PendingRelease -Directory $WorkspaceRoot -ReleaseVersion "2.0.98"
    $WorkspaceBefore = Get-InventoryDigest -Directory $WorkspaceRoot
    & $ReleaseScript -ReleaseVersion "2.0.98" -ReleaseDir $WorkspaceRoot -SkipSigning
    if (-not $?) {
        throw "Unsigned release did not accept the game/github workspace."
    }
    $WorkspaceAfter = Get-InventoryDigest -Directory $WorkspaceRoot
    if ($WorkspaceBefore -cne $WorkspaceAfter) {
        throw "Unsigned release mutated the game/github workspace."
    }

    Write-PendingRelease -Directory $ReleaseDir
    foreach ($EphemeralRoot in $EphemeralRoots) {
        New-Item -ItemType Directory -Path (Join-Path $EphemeralRoot "stale\.git") -Force | Out-Null
    }
    $Before = Get-InventoryDigest -Directory $ReleaseDir
    Push-Location $ProjectRoot
    try {
        & make release 2.0.97 RELEASE_SIGN=0
        if ($LASTEXITCODE -ne 0) {
            throw "Unsigned make release entrypoint failed."
        }
    }
    finally {
        Pop-Location
    }
    $After = Get-InventoryDigest -Directory $ReleaseDir
    if ($Before -cne $After) {
        throw "Unsigned release entrypoint mutated the prepared release."
    }
    if ((Test-Path -LiteralPath (Join-Path $ReleaseDir "github\SHA256SUMS.txt")) -or
        (Test-Path -LiteralPath (Join-Path $ReleaseDir "github\SHA256SUMS.txt.asc")) -or
        (Test-Path -LiteralPath (Join-Path $ReleaseDir "game\Verification\SHA256SUMS.txt"))) {
        throw "Unsigned release entrypoint created signing outputs."
    }
    foreach ($EphemeralRoot in $EphemeralRoots) {
        if (-not (Test-Path -LiteralPath (Join-Path $EphemeralRoot 'stale\.git'))) {
            throw "Release entrypoint removed another run's scratch: $EphemeralRoot"
        }
    }

    New-Item -ItemType Directory -Path $FinalRemote -Force | Out-Null
    & git -c init.defaultBranch=main init -q $FinalRemote
    & git -C $FinalRemote config user.name "release-test"
    & git -C $FinalRemote config user.email "release-test@localhost"
    Set-Content -LiteralPath (Join-Path $FinalRemote "README.md") -Value "fixture" -Encoding Ascii
    & git -C $FinalRemote add README.md
    & git -C $FinalRemote commit -q -m "fixture"
    if ($LASTEXITCODE -ne 0) {
        throw "Could not prepare final source cleanup fixture."
    }
    Assert-Fails -MessagePattern "*refs/tags/v2.0.97*" -Action {
        & $ReleaseScript `
            -ReleaseVersion "2.0.97" `
            -FinalPublicSourceRoot $FinalRemote
    }

    Remove-Item -LiteralPath $ReleaseDir -Recurse -Force
    Write-PendingRelease -Directory $ReleaseDir -Schema "alis-release-manifest-v2"
    $ArchiveRoot = Join-Path $TestParent "archive"
    $ArchivesBefore = @(
        Get-ChildItem -LiteralPath $ArchiveRoot -Directory -Filter "v2.0.97-flat-*" -ErrorAction SilentlyContinue |
            ForEach-Object FullName
    )
    Assert-Fails -MessagePattern "*Required release input directory is missing*" -Action {
        & $ReleaseScript `
            -ReleaseVersion "2.0.97" `
            -ReleaseDir $ReleaseDir `
            -PublicSourceRoot (Join-Path $TestParent "missing-public-source") `
            -SkipSigning
    }
    if (Test-Path -LiteralPath $ReleaseDir) {
        throw "Obsolete unsigned release was not deleted before fresh preparation."
    }
    $ArchivesAfter = @(
        Get-ChildItem -LiteralPath $ArchiveRoot -Directory -Filter "v2.0.97-flat-*" -ErrorAction SilentlyContinue |
            ForEach-Object FullName
    )
    if (($ArchivesBefore -join "`n") -cne ($ArchivesAfter -join "`n")) {
        throw "Obsolete unsigned release cleanup must not create an archive copy."
    }

    Write-PendingRelease -Directory $ReleaseDir -Schema "alis-release-manifest-v2"
    Set-Content -LiteralPath (Join-Path $ReleaseDir "SHA256SUMS.txt") -Value "fixture" -Encoding Ascii
    Assert-Fails -MessagePattern "*signed or incomplete signing output*" -Action {
        & $ReleaseScript -ReleaseVersion "2.0.97" -ReleaseDir $ReleaseDir -SkipSigning
    }
    if (-not (Test-Path -LiteralPath $ReleaseDir -PathType Container)) {
        throw "Ambiguous obsolete release must remain unchanged for inspection."
    }

    if (Test-Path -LiteralPath $ReleaseDir) {
        Remove-Item -LiteralPath $ReleaseDir -Recurse -Force
    }
    Write-PendingRelease -Directory $ReleaseDir -Status "ready_for_signature"
    $ReadyManifestPath = Join-Path $ReleaseDir "github\release_manifest.json"
    $ReadyManifest = Get-Content -LiteralPath $ReadyManifestPath -Raw | ConvertFrom-Json
    $ReadyManifest | Add-Member -NotePropertyName approval_scope -NotePropertyValue "game"
    $ReadyManifest | ConvertTo-Json -Depth 8 |
        Set-Content -LiteralPath $ReadyManifestPath -Encoding Ascii
    Assert-Fails -MessagePattern "*Game-only approval cannot be promoted*" -Action {
        & $ReleaseScript -ReleaseVersion "2.0.97" -ReleaseDir $ReleaseDir
    }
    $ReadyManifest.approval_scope = "full"
    $ReadyManifest | ConvertTo-Json -Depth 8 |
        Set-Content -LiteralPath $ReadyManifestPath -Encoding Ascii
    Assert-Fails -MessagePattern "*expected pending_owner_approval*" -Action {
        & $ReleaseScript -ReleaseVersion "2.0.97" -ReleaseDir $ReleaseDir -SkipSigning
    }

    Assert-Fails -MessagePattern "*does not match*pattern*" -Action {
        & $ReleaseScript -ReleaseVersion "2.0" -ReleaseDir $ReleaseDir -SkipSigning
    }

    Assert-Fails -MessagePattern "*ReleaseDir must remain under*tmp*" -Action {
        & $ReleaseScript `
            -ReleaseVersion "2.0.97" `
            -ReleaseDir (Join-Path $ProjectRoot "Saved\ReleaseOutsideTmp") `
            -SkipSigning
    }

    Assert-Fails -MessagePattern "*Required release input directory is missing*" -Action {
        & $ReleaseScript `
            -ReleaseVersion "2.0.96" `
            -InputRoot (Join-Path $TestParent "missing-inputs") `
            -ReleaseDir (Join-Path $TestParent "v2.0.96") `
            -PublicSourceRoot (Join-Path $TestParent "missing-public-source") `
            -SkipSigning
    }

    Assert-Fails -MessagePattern "*requires an existing reviewed release workspace*" -Action {
        & $ReleaseScript `
            -ReleaseVersion "2.0.96" `
            -ReleaseDir (Join-Path $TestParent "v2.0.96") `
            -Target Game
    }

    Write-Host "[OK] Release entrypoint unsigned contract passed"
}
finally {
    if (Test-Path -LiteralPath $GuardCheckout) {
        $ResolvedGuardCheckout = (Resolve-Path -LiteralPath $GuardCheckout).Path
        if ($ResolvedGuardCheckout -cne $GuardCheckout) {
            throw "Refusing to remove unexpected release source fixture: $ResolvedGuardCheckout"
        }
        Remove-Item -LiteralPath $ResolvedGuardCheckout -Recurse -Force
    }
    foreach ($EphemeralRoot in $EphemeralRoots) {
        if (Test-Path -LiteralPath $EphemeralRoot) {
            Remove-Item -LiteralPath $EphemeralRoot -Recurse -Force
        }
    }
    if (Test-Path -LiteralPath $FinalRemote) {
        Remove-Item -LiteralPath $FinalRemote -Recurse -Force
    }
    if (Test-Path -LiteralPath $TestRoot) {
        $ResolvedParent = [IO.Path]::GetFullPath($TestParent).TrimEnd('\', '/')
        $ResolvedTestRoot = (Resolve-Path -LiteralPath $TestRoot).Path
        if (-not $ResolvedTestRoot.StartsWith(
                $ResolvedParent + [IO.Path]::DirectorySeparatorChar,
                [StringComparison]::OrdinalIgnoreCase)) {
            throw "Refusing to remove unexpected test path: $ResolvedTestRoot"
        }
        Remove-Item -LiteralPath $ResolvedTestRoot -Recurse -Force
    }
    if (Test-Path -LiteralPath $WorkspaceRoot) {
        $ResolvedWorkspaceRoot = (Resolve-Path -LiteralPath $WorkspaceRoot).Path
        Remove-Item -LiteralPath $ResolvedWorkspaceRoot -Recurse -Force
    }
    if (Test-Path -LiteralPath $SchemaMismatchRoot) {
        $ResolvedSchemaMismatchRoot = (Resolve-Path -LiteralPath $SchemaMismatchRoot).Path
        Remove-Item -LiteralPath $ResolvedSchemaMismatchRoot -Recurse -Force
    }
}
