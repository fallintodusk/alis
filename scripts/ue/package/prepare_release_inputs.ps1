#Requires -Version 5.1
# License terms: see repository root LICENSE.

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$')]
    [string]$ReleaseVersion,
    [Parameter(Mandatory = $true)]
    [string]$InputRoot,
    [string]$SourceCommit,
    [string]$PublicAssetRoot,
    [ValidateSet('reinstall', 'license', 'public-build', 'dependency', 'map-load')]
    [string[]]$DisabledChecks = @()
)

$ErrorActionPreference = "Stop"
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $ScriptDir))
$PrivateProjectRoot = $ProjectRoot
. (Join-Path $ScriptDir 'release_progress.ps1')
$IsolatedWorkspace = $null
$ReleaseTag = "v$ReleaseVersion"
if (!(Get-Variable ProjectReleaseProgressPath -ValueOnly -ErrorAction SilentlyContinue)) {
    $ProjectReleaseProgressPath = New-ProjectReleaseJournal -ProjectRoot $PrivateProjectRoot -ReleaseTag $ReleaseTag
}
$InputRoot = [IO.Path]::GetFullPath($InputRoot)
$TmpRoot = [IO.Path]::GetFullPath((Join-Path $ProjectRoot "tmp")).TrimEnd('\', '/')
$TmpPrefix = $TmpRoot + [IO.Path]::DirectorySeparatorChar
if (-not $InputRoot.StartsWith($TmpPrefix, [StringComparison]::OrdinalIgnoreCase)) {
    throw "InputRoot must remain under $TmpRoot`: $InputRoot"
}
$DiagnosticPrefix = (Join-Path $TmpRoot 'release\diagnostic') + [IO.Path]::DirectorySeparatorChar
$DiagnosticOnly = @($DisabledChecks | Where-Object { $_ -ne 'reinstall' }).Count -gt 0
if ($DiagnosticOnly -and !$InputRoot.StartsWith($DiagnosticPrefix, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Required public checks can only be omitted for diagnostic inputs.'
}
if ('public-build' -in $DisabledChecks -and ('dependency' -notin $DisabledChecks -or 'map-load' -notin $DisabledChecks)) {
    throw 'Dependency and map-load checks require the public build.'
}
if (Test-Path -LiteralPath $InputRoot) {
    throw "Automatic release InputRoot must not exist: $InputRoot"
}

$WorkParent = $null
$WorkRoot = $null
$PublicSource = $null
$Developer = $null
$Reports = $null
$ManifestProjection = $null
$CleanCheckout = Join-Path (Join-Path $PrivateProjectRoot "tmp\release\c") `
    ([guid]::NewGuid().ToString("N"))
$InputsPromoted = $false
$MapReceipt = $null
$MapLog = $null
$DependencyReport = $null
$PreparationFailure = $null

function Invoke-Checked {
    param(
        [Parameter(Mandatory = $true)][string]$Description,
        [Parameter(Mandatory = $true)][scriptblock]$Action,
        [string]$Check
    )
    if ($Check -and $Check -in $DisabledChecks) {
        Write-ProjectReleaseProgress -Status SKIP -Stage $Description -Outcome 'not_run'
        return
    }
    Invoke-ProjectReleaseStage -Stage $Description -Operation {
        & $Action
        if ($LASTEXITCODE -ne 0) {
            throw "$Description failed with exit code $LASTEXITCODE."
        }
    }
}

function Invoke-PublicReleaseComposition {
    param(
        [Parameter(Mandatory = $true)][string]$ManifestRoot,
        [Parameter(Mandatory = $true)][string]$AssetRoot
    )

    Invoke-Checked "Public World manifest staging" {
        & python (Join-Path $ProjectRoot "scripts\git\mirror\stage_public_world_manifests.py") `
            --source-root $ManifestRoot --asset-root $AssetRoot --output-root $ManifestProjection
    }

    $PrivacyReport = Join-Path $Reports "public-source-privacy.json"
    $MirrorArguments = @(
        "--remote-url", "https://github.com/fallintodusk/alis.git",
        "--branch", "release/$ReleaseTag-source",
        "--dry-run", "--official-release", "--force",
        "--developer-release-dir", $Developer,
        "--developer-version", $ReleaseVersion,
        "--candidate-dir", $PublicSource,
        "--public-world-manifest-root", $ManifestProjection,
        "--developer-asset-root", $AssetRoot,
        "--report", $PrivacyReport
    )
    Invoke-Checked "Public source/developer projection" {
        & (Join-Path $ProjectRoot "scripts\git\mirror\mirror_to_github.ps1") @MirrorArguments
    }
}

try {
    if (-not $PublicAssetRoot) {
        if ($SourceCommit -cnotmatch '^[0-9a-f]{40}$') {
            throw 'Automatic release inputs require an exact 40-digit SourceCommit.'
        }
        . (Join-Path $ScriptDir 'isolated_source_workspace.ps1')
        . (Join-Path $ScriptDir 'release_definition_assets.ps1')
        $SeedPaths = @(
            'Plugins/World/ProjectWorldData/Data/Canonical',
            'Plugins/World/ProjectWorldData/Data/Profiles',
            'Plugins/World/ProjectWorldData/Content',
            'Plugins/World/ProjectWorldMeshTerrain/Content',
            'Plugins/Resources/ProjectMaterial/Content',
            'Plugins/Resources/ProjectTexture/Content'
        )
        $IsolatedWorkspace = Invoke-ProjectReleaseStage -Stage 'Detached source checkout' -Operation {
            New-ProjectIsolatedCommittedWorkspace -ProjectRoot $PrivateProjectRoot -SourceCommit $SourceCommit
        }
        $ProjectRoot = [string]$IsolatedWorkspace.checkout_root
        $ScriptDir = Join-Path $ProjectRoot 'scripts\ue\package'
        $DefinitionAssets = @(Get-ProjectReleaseDefinitionAssets -Root $ProjectRoot)
        . (Join-Path $ScriptDir 'public_world_projection.ps1')
        $ProducerInputs = @(Get-ProjectWorldPublicProducerInputs -ProjectRoot $ProjectRoot)
        $RequiredReleaseAssets = @(
            $SeedPaths + @($DefinitionAssets | ForEach-Object path) + $ProducerInputs +
            @('Content', 'Plugins') | Sort-Object -Unique)
        # Unreal scans every mounted asset package, including assets outside the
        # public payload. Verify their exact committed LFS bytes before launch.
        Invoke-ProjectReleaseStage -Stage 'Committed asset materialization and verification' -Operation {
            Initialize-ProjectIsolatedCommittedFiles -CheckoutRoot $ProjectRoot `
                -SourceCommit $SourceCommit -RequiredPaths $RequiredReleaseAssets
        }
        Assert-ProjectReleaseDefinitionAssets -Root $ProjectRoot -Assets $DefinitionAssets
        Invoke-Checked "Isolated World projection Editor build" {
            & (Join-Path $ProjectRoot 'scripts\ue\standalone\build.ps1')
        }
    }
    $WorkParent = Join-Path $ProjectRoot "tmp\release\work\$ReleaseTag"
    $WorkRoot = Join-Path $WorkParent ([guid]::NewGuid().ToString("N"))
    $PublicSource = Join-Path $WorkRoot "public-source"
    $Developer = Join-Path $WorkRoot "developer"
    $Reports = Join-Path $WorkRoot "reports"
    $ManifestProjection = Join-Path $WorkRoot "public-world-manifests"
    New-Item -ItemType Directory -Path $Reports -Force | Out-Null
    if ($PublicAssetRoot) {
        $ResolvedAssetRoot = [IO.Path]::GetFullPath($PublicAssetRoot)
        $ResolvedManifestRoot = Join-Path $ResolvedAssetRoot `
            'Plugins\World\ProjectWorldData\Data\Manifests'
        Invoke-PublicReleaseComposition -ManifestRoot $ResolvedManifestRoot `
            -AssetRoot $ResolvedAssetRoot
    }
    else {
        . (Join-Path $ScriptDir 'public_world_projection.ps1')
        Invoke-ProjectReleaseStage -Stage 'Public World projection' -Operation {
            Invoke-WithProjectWorldPublicProjection -ProjectRoot $ProjectRoot -WorkRoot $WorkRoot `
                -Action {
                    param($PublicManifestRoot, $LiveProjectRoot)
                    Invoke-PublicReleaseComposition -ManifestRoot $PublicManifestRoot `
                        -AssetRoot $LiveProjectRoot
                }
        }
    }

    $ComponentReport = Join-Path $Reports "effective-component-manifest.json"
    Invoke-Checked "Component-license manifest" -Check 'license' -Action {
        $Python = Get-Command python -ErrorAction Stop
        $ErrorActionPreference = 'Continue'
        $ComponentOutput = @(& $Python (Join-Path $PublicSource "scripts\ue\check\governance\generate_component_manifest.py") `
            --repo-root $PublicSource --tag $ReleaseTag --output $ComponentReport 2>&1)
        if ($LASTEXITCODE -ne 0) {
            $Detail = Protect-ProjectReleaseDiagnosticText -Text ($ComponentOutput -join "`n")
            throw "Component-license manifest failed with exit code ${LASTEXITCODE}. $Detail"
        }
        $ComponentOutput | ForEach-Object { Write-Host $_ }
    }

    Invoke-Checked "Isolated public checkout" {
        & git -c core.longpaths=true -c advice.detachedHead=false clone --quiet --no-local --branch $ReleaseTag `
            $PublicSource $CleanCheckout
    }
    Invoke-Checked "Public checkout long-path configuration" {
        & git -C $CleanCheckout config core.longpaths true
    }
    $Installer = Join-Path $CleanCheckout "scripts\git\mirror\install_developer_payload.ps1"
    Invoke-Checked "Developer payload installation" {
        & $Installer -ProjectRoot $CleanCheckout -ReleaseDir $Developer
    }
    Invoke-Checked "Developer payload no-op reinstall" -Check 'reinstall' -Action {
        & $Installer -ProjectRoot $CleanCheckout -ReleaseDir $Developer
    }

    . (Join-Path $PrivateProjectRoot "scripts\config\Resolve-UEConfig.ps1")
    $PrivateConfig = Resolve-UEConfig -ConfigDir (Join-Path $PrivateProjectRoot "scripts\config")
    $LocalConfig = Join-Path $CleanCheckout "scripts\config\ue_path.local.conf"
    "UE_PATH=$($PrivateConfig.UE_PATH.Replace('\', '/'))" | Set-Content -LiteralPath $LocalConfig -Encoding Ascii
    Invoke-Checked "Public developer build" -Check 'public-build' -Action {
        & (Join-Path $CleanCheckout "scripts\ue\standalone\build.ps1")
    }
    Invoke-Checked "Public skill projection" {
        & (Join-Path $CleanCheckout "scripts\agents\link_codex_skills.ps1")
        & (Join-Path $CleanCheckout "scripts\agents\link_codex_skills.ps1") -Verify
    }

    $DependencyReport = Join-Path $Reports "developer-dependency-report.json"
    Invoke-Checked "Developer dependency audit" -Check 'dependency' -Action {
        & (Join-Path $CleanCheckout "scripts\git\mirror\audit_developer_payload.ps1") `
            -OutputPath $DependencyReport
    }
    $MapReceipt = Join-Path $Reports "public-world-map-load.json"
    $MapLog = Join-Path $CleanCheckout 'Saved\Logs\release-map-load.log'
    New-Item -ItemType Directory -Path (Split-Path -Parent $MapLog) -Force | Out-Null
    $env:ALIS_PUBLIC_MAP_RECEIPT = $MapReceipt
    try {
        $Editor = Join-Path $PrivateConfig.UE_PATH "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
        $MapVerifier = Join-Path $CleanCheckout "scripts\ue\editor\level\verify_public_world_maps.py"
        Invoke-Checked "Kazan/Manhattan map load" -Check 'map-load' -Action {
            & $Editor (Join-Path $CleanCheckout "Alis.uproject") -run=pythonscript `
                "-script=$MapVerifier" -unattended -nop4 -NoSound -NullRHI "-abslog=$MapLog"
        }
    }
    finally {
        Remove-Item Env:ALIS_PUBLIC_MAP_RECEIPT -ErrorAction SilentlyContinue
    }
    if ('map-load' -notin $DisabledChecks) {
        $MapResult = Get-Content -LiteralPath $MapReceipt -Raw | ConvertFrom-Json
        if ($MapResult.status -cne "accepted" -or @($MapResult.maps).Count -ne 2) {
            throw "Public map-load receipt was not accepted."
        }
    }
    $Status = @(& git -C $CleanCheckout status --porcelain=v1 --untracked-files=all)
    if ($LASTEXITCODE -ne 0 -or ($Status | Where-Object { $_ -notmatch '^!!' -and -not [string]::IsNullOrWhiteSpace($_) })) {
        throw "Public verification checkout did not remain clean."
    }

    if ($IsolatedWorkspace -and !$DiagnosticOnly) {
        [ordered]@{
            schema = 'project-release-input-source:v1'
            source_commit = [string]$IsolatedWorkspace.source_commit
            projection_profiles = @('kazan_territory_public_v1', 'manhattan_showcase_public_v1')
            result = 'accepted'
        } | ConvertTo-Json -Depth 4 | Set-Content `
            -LiteralPath (Join-Path $Reports 'source-identity.json') -Encoding Ascii
    }

    Remove-Item -LiteralPath $ManifestProjection -Recurse -Force
    New-Item -ItemType Directory -Path (Split-Path -Parent $InputRoot) -Force | Out-Null
    [IO.Directory]::Move($WorkRoot, $InputRoot)
    $InputsPromoted = $true
    $InputDescription = if ($DiagnosticOnly) { 'Public diagnostic inputs' } else { 'Release inputs' }
    Write-Host "[OK] $InputDescription prepared: $InputRoot" -ForegroundColor Green
}
catch {
    $PreparationFailure = $_
    try {
        $auditRoot = Join-Path $CleanCheckout 'tmp\release\developer\dependency-audit'
        $auditLog = Get-ChildItem -LiteralPath $auditRoot -Filter 'unreal.log' -File -Recurse `
            -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1
        $paths = @($MapReceipt, $MapLog, $DependencyReport)
        if ($auditLog) { $paths += $auditLog.FullName }
        $retained = @(Save-ProjectReleaseDiagnostics -Paths $paths)
        if ($retained.Count) {
            Write-ProjectReleaseProgress -Status INFO -Stage 'Retained public verification diagnostics' -Diagnostics $retained
        }
    }
    catch {
        Write-Warning 'Public release verification diagnostics could not be collected.' -WarningAction Continue
    }
    throw
}
finally {
    try {
        if (Test-Path -LiteralPath $CleanCheckout) {
            Remove-Item -LiteralPath $CleanCheckout -Recurse -Force
        }
        if (-not $InputsPromoted -and $WorkRoot -and (Test-Path -LiteralPath $WorkRoot)) {
            Remove-Item -LiteralPath $WorkRoot -Recurse -Force
        }
        if ($WorkParent -and (Test-Path -LiteralPath $WorkParent) -and
            @(Get-ChildItem -LiteralPath $WorkParent -Force).Count -eq 0) {
            Remove-Item -LiteralPath $WorkParent -Force
        }
        if ($IsolatedWorkspace) {
            Remove-ProjectIsolatedSourceWorkspace -ProjectRoot $PrivateProjectRoot `
                -WorkspaceRoot ([string]$IsolatedWorkspace.workspace_root)
        }
    }
    catch {
        if (!$PreparationFailure) { throw }
        Write-ProjectReleaseProgress -Status FAIL -Stage 'Public preparation cleanup' -ErrorMessage $_.Exception.Message
    }
}
