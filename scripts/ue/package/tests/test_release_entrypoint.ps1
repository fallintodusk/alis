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
$FinalCheckout = Join-Path $TestParent "final-public-source\v2.0.97"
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
if ($ReleaseSource -notmatch 'git\s+-c\s+core\.longpaths=true\s+clone' -or
    $ReleaseSource -notmatch 'git\s+-C\s+\$ResolvedFinal\s+config\s+core\.longpaths\s+true') {
    throw "Final public checkout must enable and persist Windows long-path support."
}
if ($ReleaseSource -notmatch '(?s)finally\s*\{.*Remove-Item\s+-LiteralPath\s+\$OwnedFinalPublicSource\s+-Recurse\s+-Force') {
    throw "Final public checkout must be removed after final source validation."
}
if ($ReleaseSource -notmatch '(?s)if \(\$HasSigningManifest\).*Consumer-side release verification failed.*Remove-AutomaticReleaseInputs' -or
    $ReleaseSource -notmatch '(?s)sign_release\.ps1.*Consumer-side release verification failed.*Remove-AutomaticReleaseInputs') {
    throw "Verified signed releases must remove their superseded automatic inputs."
}
$InputsCleanupIndex = $ReleaseSource.IndexOf('$InputsToReplace')
$PlayerGateIndex = $ReleaseSource.IndexOf('$AcceptanceScript')
if ($InputsCleanupIndex -lt 0 -or $PlayerGateIndex -lt 0 -or $InputsCleanupIndex -gt $PlayerGateIndex) {
    throw "Fresh automatic preparation must remove stale inputs before the player gate can fail."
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
    $GuardWorldDir = Join-Path $GuardCheckout 'scripts\ue\world'
    $GuardPerformanceDir = Join-Path $GuardWorldDir 'test\performance'
    New-Item -ItemType Directory -Path $GuardPackageDir, $GuardPerformanceDir | Out-Null
    Copy-Item -LiteralPath $ReleaseScript, (Join-Path $PackageDir 'release_platforms.py') -Destination $GuardPackageDir
    foreach ($Helper in 'project_world_performance_evidence.ps1', 'project_world_development_preview.ps1') {
        Copy-Item -LiteralPath (Join-Path $PackageDir "..\world\test\performance\$Helper") -Destination $GuardPerformanceDir
    }
    '/tmp/' | Set-Content -LiteralPath (Join-Path $GuardCheckout '.gitignore') -Encoding Ascii
    @'
param($Mode, $ReleaseVersion, [switch]$AcceptInconclusivePerformance)
if ($ReleaseVersion -eq '3.0.2') { return '{"state":"candidate_missing"}' }
'{"state":"accepted","composite":"fixture.json"}'
'@ | Set-Content -LiteralPath (Join-Path $GuardWorldDir 'accept_playable_tour_candidate.ps1') -Encoding Ascii
    @'
param([switch]$AcceptInconclusivePerformance, [string]$DevelopmentPreviewRoot)
if (!$DevelopmentPreviewRoot) { throw 'Fixture pooled performance rejected.' }
. (Join-Path $PSScriptRoot 'project_world_performance_evidence.ps1')
. (Join-Path $PSScriptRoot 'project_world_development_preview.ps1')
$Root = (& git -C $PSScriptRoot rev-parse --show-toplevel).Replace('/', '\')
$Candidate = Join-Path $Root 'tmp\fixtures\Candidate'
New-Item -ItemType Directory -Path "$Candidate\Windows" | Out-Null
'package bytes' | Set-Content -LiteralPath "$Candidate\Windows\Alis.exe" -Encoding Ascii
$Digest = Get-ProjectWorldPackagePayloadDigest -Path $Candidate
$Performance = [pscustomobject]@{
    status = 'rejected'; streaming_failures = 0; frame_p95_budget_ms = 16.67; frame_p95_ms = 21.936
    development_package = $Candidate; development_package_sha256 = $Digest
}
Save-ProjectWorldDevelopmentPreview -ProjectRoot $Root -PreviewRoot $DevelopmentPreviewRoot `
    -PackageRoot $Candidate -Performance $Performance -City 'Manhattan'
exit 0
'@ | Set-Content -LiteralPath (Join-Path $GuardPerformanceDir 'run_kazan_playable_tour.ps1') -Encoding Ascii
    @'
param($ReleaseVersion, $InputRoot, $SourceCommit)
throw "Fixture received source commit: $SourceCommit"
'@ | Set-Content -LiteralPath (Join-Path $GuardPackageDir 'prepare_release_inputs.ps1') -Encoding Ascii
    & git -C $GuardCheckout init -q
    if ($LASTEXITCODE -ne 0) { throw 'Could not initialize the release source fixture.' }
    New-Item -ItemType Directory -Path $GuardInputRoot -Force | Out-Null
    $GuardSentinel = Join-Path $GuardInputRoot 'sentinel.txt'
    'protected' | Set-Content -LiteralPath $GuardSentinel -Encoding Ascii
    Assert-Fails -MessagePattern '*resolve*HEAD*' -Action {
        & $GuardScript -ReleaseVersion '3.0.0' -SkipSigning
    }
    & git -C $GuardCheckout add -- .gitignore scripts
    & git -C $GuardCheckout -c user.name=release-test -c user.email=release-test@localhost commit -q -m 'fixture'
    if ($LASTEXITCODE -ne 0) { throw 'Could not commit the release source fixture.' }
    $GuardHead = & git -C $GuardCheckout rev-parse HEAD
    Assert-Fails -MessagePattern '*requires SOURCE_COMMIT*' -Action {
        & $GuardScript -ReleaseVersion '3.0.0'
    }
    Assert-Fails -MessagePattern '*requires SOURCE_COMMIT*' -Action {
        & $GuardScript -ReleaseVersion '3.0.0' -SkipSigning -SourceCommit 'HEAD'
    }
    Assert-Fails -MessagePattern '*does not match*HEAD*' -Action {
        & $GuardScript -ReleaseVersion '3.0.0' -SkipSigning -SourceCommit ('a' * 40)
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
    Assert-Fails -MessagePattern "Fixture received source commit: $GuardHead" -Action {
        & $GuardScript -ReleaseVersion '3.0.0' -SkipSigning
    }
    Assert-Fails -MessagePattern "Fixture received source commit: $GuardHead" -Action {
        & $GuardScript -ReleaseVersion '3.0.0' -SkipSigning -SourceCommit $GuardHead
    }
    Assert-Fails -MessagePattern '*requires a new unsigned release rehearsal*' -Action {
        & $GuardScript -ReleaseVersion '3.0.2' -RetainDevelopmentPreviewOnPerformanceMiss
    }
    Assert-Fails -MessagePattern 'Fixture pooled performance rejected.' -Action {
        & $GuardScript -ReleaseVersion '3.0.2' -SkipSigning
    }
    & $GuardScript -ReleaseVersion '3.0.2' -SkipSigning -RetainDevelopmentPreviewOnPerformanceMiss
    $GuardPreview = Join-Path $GuardCheckout 'tmp\release\development-preview'
    $PreviewEvidence = Get-Content -LiteralPath "$GuardPreview\performance-aggregate.json" -Raw | ConvertFrom-Json
    if ($PreviewEvidence.playtest_city -cne 'Manhattan' -or $PreviewEvidence.status -cne 'rejected' -or
        (Get-Content -LiteralPath "$GuardPreview\package\Windows\Alis.exe" -Raw).Trim() -cne 'package bytes' -or
        (Test-Path -LiteralPath (Join-Path $GuardCheckout 'tmp\release\v3.0.2')) -or
        (Test-Path -LiteralPath $PreviewEvidence.development_package)) {
        throw 'Release coordinator did not preserve the exact rejected preview separately from machine acceptance.'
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
    Assert-Fails -MessagePattern "*Final public source binding failed*" -Action {
        & $ReleaseScript `
            -ReleaseVersion "2.0.97" `
            -PublicRemoteUrl $FinalRemote
    }
    if (Test-Path -LiteralPath $FinalCheckout) {
        throw "Failed final public source validation left its checkout behind."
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
            -Target Game `
            -PublicRemoteUrl (Join-Path $TestParent "must-not-be-read-public-remote")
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
