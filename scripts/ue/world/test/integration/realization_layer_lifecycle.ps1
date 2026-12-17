# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.

#Requires -Version 5.1

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$CompileResult,

    [string]$PresentationProfile =
        'Plugins/World/ProjectWorldTestData/Data/Presentation/synthetic_representative_v1.json',

    [string]$AuthoredOverlayProfile =
        'Plugins/World/ProjectWorldTestData/Data/Authored/synthetic_territory_twin_v1.json',

    [string]$RealizationProfile =
        'Plugins/World/ProjectWorldTestData/Data/Profiles/Realization/synthetic_territory_twin.realization.json',

    [string]$RuntimeProfile =
        'Plugins/World/ProjectWorldTestData/Data/Runtime/synthetic_territory_twin_v1.json',

    [int]$ExpectedCellCount = 0,

    [double]$ExpectedSampleSpacingMeters = 0.0,

    [double]$MaximumGeoReferenceErrorMeters = 0.01,

    [switch]$RequireWater,

    [switch]$AllowProductionIsolation,

    [switch]$ProveReconstruction,

    [switch]$ProvePackageLocality
)

$ErrorActionPreference = 'Stop'
$worldRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$projectRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $worldRoot))
$wrapper = Join-Path $worldRoot 'realize_canonical_world.ps1'
. (Join-Path $worldRoot 'generated_content_transaction.ps1')
. (Join-Path $worldRoot 'generated_manifest.ps1')
. (Join-Path $PSScriptRoot 'realization_locality.ps1')

function Resolve-ProjectPath {
    param([Parameter(Mandatory = $true)][string]$Path)

    if ([System.IO.Path]::IsPathRooted($Path)) {
        return [System.IO.Path]::GetFullPath($Path)
    }
    return [System.IO.Path]::GetFullPath((Join-Path $projectRoot $Path))
}

function Assert-ProjectWorldIntegration {
    param(
        [Parameter(Mandatory = $true)][bool]$Condition,
        [Parameter(Mandatory = $true)][string]$Message
    )

    if (-not $Condition) {
        throw $Message
    }
}

function Get-ProjectWorldIntegrationDigest {
    param([Parameter(Mandatory = $true)][string[]]$Paths)

    $records = [System.Collections.Generic.List[string]]::new()
    foreach ($path in @($Paths | Sort-Object -Unique)) {
        $fullPath = [System.IO.Path]::GetFullPath($path)
        if (Test-Path -LiteralPath $fullPath -PathType Leaf) {
            $records.Add("$fullPath|$((Get-FileHash -LiteralPath $fullPath -Algorithm SHA256).Hash.ToLowerInvariant())")
            continue
        }
        if (-not (Test-Path -LiteralPath $fullPath -PathType Container)) {
            $records.Add("$fullPath|absent")
            continue
        }
        foreach ($file in Get-ChildItem -LiteralPath $fullPath -Recurse -File | Sort-Object FullName) {
            $records.Add("$($file.FullName)|$((Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant())")
        }
    }
    $bytes = [System.Text.Encoding]::UTF8.GetBytes(($records -join "`n"))
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        return ([System.BitConverter]::ToString($sha.ComputeHash($bytes))).Replace('-', '').ToLowerInvariant()
    }
    finally {
        $sha.Dispose()
    }
}

function Get-ProjectWorldIntegrationLayer {
    param(
        [Parameter(Mandatory = $true)][object]$Result,
        [Parameter(Mandatory = $true)][string]$LayerId
    )

    $matches = @($Result.layer_inventories | Where-Object { $_.layer_id -ceq $LayerId })
    Assert-ProjectWorldIntegration -Condition ($matches.Count -eq 1) `
        -Message "Expected one layer inventory: $LayerId"
    return $matches[0]
}

$compileResultPath = Resolve-ProjectPath -Path $CompileResult
$presentationPath = Resolve-ProjectPath -Path $PresentationProfile
$authoredPath = Resolve-ProjectPath -Path $AuthoredOverlayProfile
$realizationPath = Resolve-ProjectPath -Path $RealizationProfile
$realization = Get-Content -LiteralPath $realizationPath -Raw | ConvertFrom-Json
$worldDataPlugin = [string]$realization.world_data_plugin
$isProductionIsolation = $worldDataPlugin -ceq 'ProjectWorldData'
Assert-ProjectWorldIntegration -Condition (
    $worldDataPlugin -ceq 'ProjectWorldTestData' -or
    ($isProductionIsolation -and $AllowProductionIsolation)) `
    -Message 'Production isolation requires ProjectWorldData plus -AllowProductionIsolation.'
if ($ProvePackageLocality) {
    Assert-ProjectWorldIntegration -Condition (
        $worldDataPlugin -ceq 'ProjectWorldTestData' -and $ProveReconstruction) `
        -Message 'Package-locality proof requires TestData plus -ProveReconstruction.'
}
$mapPackage = [string]$realization.map_package
$roots = Resolve-ProjectWorldDataRoots -ProjectRoot $projectRoot -PluginName $worldDataPlugin
$mapPaths = @{
    ContentRoot = $roots.ContentRoot
    MapPackage = $mapPackage
    GeneratedPackageRoot = $roots.GeneratedPackageRoot
}
$runId = [System.Guid]::NewGuid().ToString('N')
$evidenceBucket = if ($isProductionIsolation) { '3a-territory-isolation' } else { '3-core-lifecycle' }
$evidenceRoot = Join-Path $projectRoot "Saved\Validation\WorldRealization\$evidenceBucket\$runId"
$manifestRoot = Join-Path $evidenceRoot 'manifests'
$workParent = Join-Path $projectRoot 'tmp\world\3-core-lifecycle'
$workRoot = Join-Path $workParent $runId
$snapshotRoot = Join-Path $workRoot 'outer-snapshot'
$layerPaths = @($realization.layers | ForEach-Object {
    $relative = ([string]$_.artifact_root).Substring($roots.MountRoot.Length).Replace(
        '/',
        [System.IO.Path]::DirectorySeparatorChar).TrimEnd('\', '/')
    Join-Path $roots.ContentRoot $relative
})
$statePaths = @(
    $layerPaths
    (Join-Path $roots.ContentRoot 'Authored')
    (Join-Path $manifestRoot 'active_set.json')
)
$powerShellExe = (Get-Process -Id $PID).Path
$priorDelegation = $null
$contentLock = $null
$snapshotRecords = @()
$packageLocality = $null
$packageLocalityProof = $null
$elapsed = [ordered]@{}

function Invoke-ProjectWorldIntegrationRun {
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        [Parameter(Mandatory = $true)][ValidateSet('Apply', 'Delete')][string]$Mode,
        [string]$RunCompileResult = $compileResultPath,
        [string[]]$ExtraArguments = @()
    )

    $evidencePath = Join-Path $evidenceRoot "$Name/result.json"
    $arguments = @(
        '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $wrapper,
        '-CompileResult', $RunCompileResult,
        '-Mode', $Mode,
        '-Map', $mapPackage,
        '-RealizationProfile', $realizationPath,
        '-RuntimeProfile', (Resolve-ProjectPath -Path $RuntimeProfile),
        '-ManifestRoot', $manifestRoot,
        '-EvidencePath', $evidencePath,
        '-MaxRoads', '0',
        '-MaxBuildings', '0',
        '-NonInteractive'
    )
    if ($Mode -eq 'Apply') {
        $arguments += @(
            '-PresentationProfile', $presentationPath,
            '-AuthoredOverlayProfile', $authoredPath
        )
    }
    $arguments += $ExtraArguments
    $clock = [Diagnostics.Stopwatch]::StartNew()
    & $powerShellExe @arguments | Out-Host
    $exitCode = $LASTEXITCODE
    $elapsed[$Name] = [Math]::Round($clock.Elapsed.TotalSeconds, 3)
    $result = if (Test-Path -LiteralPath $evidencePath -PathType Leaf) {
        Get-Content -LiteralPath $evidencePath -Raw | ConvertFrom-Json
    }
    else {
        $null
    }
    return [pscustomobject]@{ ExitCode = $exitCode; Path = $evidencePath; Result = $result }
}

function Get-ProjectWorldLocalityState($Result, $Active) {
    $terrain = Get-ProjectWorldIntegrationLayer $Result 'terrain'
    $water = Get-ProjectWorldIntegrationLayer $Result 'water'
    $mapId = Get-ProjectWorldMapScopeId -MapPackage $mapPackage -GeneratedPackageRoot $roots.GeneratedPackageRoot
    $map = $Active.Manifests[$mapId]
    if ($map.input_identity.compile_result_sha256 -cne $Result.input_sha256) {
        throw 'Map authority does not identify this geographic input.'
    }
    $scopes = @{}
    foreach ($id in $Active.Manifests.Keys) { $scopes[$id] = @() }
    $scopes[$mapId] = @($layerPaths) + @(Get-ProjectWorldGeneratedPaths @mapPaths)
    Test-ProjectWorldScopeDrift -ProjectRoot $projectRoot -ActiveSet $Active -ScopePathsById $scopes
    $bytes = @{}
    $semantics = @{}
    foreach ($source in (Get-ProjectWorldSourceArtifacts $terrain)) {
        $bytes.Add($source.path, (Get-ProjectWorldFileSha256 (Resolve-ProjectPath $source.path)))
        $semantics.Add($source.path, $source.semantic_sha256)
    }
    return @{
        Terrain = $terrain
        Water = $water
        Bytes = $bytes
        Semantics = $semantics
        MapGeneration = $map.generation
        TerrainGeneration = $Active.Manifests[$terrain.scope_id].generation
        WaterGeneration = $Active.Manifests[$water.scope_id].generation
    }
}

function Invoke-ProjectWorldLocalityEdit($Name, $Before, $InputPath, $TerrainCells, $WaterCells) {
    $run = Invoke-ProjectWorldIntegrationRun -Name $Name -Mode Apply -RunCompileResult $InputPath
    if ($run.ExitCode -or $run.Result.status -cne 'accepted' -or
        $run.Result.input_sha256 -cne (Get-ProjectWorldFileSha256 $InputPath)) {
        throw "Geographic edit failed: $Name"
    }
    $active = Read-ProjectWorldActiveSet -ManifestRoot $manifestRoot -ProjectRoot $projectRoot
    $after = Get-ProjectWorldLocalityState $run.Result $active
    Assert-ProjectWorldDirtyCells $after.Terrain $TerrainCells
    Assert-ProjectWorldDirtyCells $after.Water $WaterCells
    $changed = @(Compare-ProjectWorldTerrainSources $Before.Bytes $after.Bytes $TerrainCells.Count)
    $semantic = @(Compare-ProjectWorldTerrainSources $Before.Semantics $after.Semantics $TerrainCells.Count)
    if (($changed -join '|') -cne ($semantic -join '|') -or
        $after.MapGeneration -le $Before.MapGeneration -or $after.TerrainGeneration -le $Before.TerrainGeneration) {
        throw "Terrain package or authority drift: $Name"
    }
    $prior = @{}
    $current = @{}
    foreach ($row in $Before.Terrain.canonical_inputs) { $prior.Add($row.unit_id, $row.sha256) }
    foreach ($row in $after.Terrain.canonical_inputs) { $current.Add($row.unit_id, $row.sha256) }
    $cells = @(Compare-ProjectWorldTerrainSources $prior $current $TerrainCells.Count)
    if (($cells -join '|') -cne (($TerrainCells | Sort-Object) -join '|')) {
        throw "Changed Terrain inputs disagree with compiler: $Name"
    }
    $after.ChangedPaths = $changed
    $after.Run = $run
    return $after
}

function Get-ProjectWorldSavedTerrainHash($Run) {
    $directory = Split-Path -Parent $Run.Path
    $post = Get-Content -LiteralPath (Join-Path $directory 'terrain-postbuild-inventory.json') -Raw | ConvertFrom-Json
    $projection = Join-Path $directory 'terrain-projection.json'
    & (Join-Path $PSScriptRoot 'verify_terrain_projection.ps1') -Map $mapPackage -WorldDataPlugin $worldDataPlugin `
        -CompileResult $compileResultPath -ExpectedCompileHash $Run.Result.input_sha256 -EvidencePath $projection `
        -ExpectedBaseCount $Run.Result.canonical_cell_count -ExpectedSectionCount @($post.sections).Count | Out-Host
    return (Get-Content -LiteralPath $projection -Raw | ConvertFrom-Json).terrain_projection_sha256
}

try {
    if ($ProvePackageLocality) {
        $variantBuilder = Join-Path $PSScriptRoot 'generate_package_locality_variants.py'
        $variantRoot = Join-Path $workRoot 'canonical-variants'
        $variantOutput = & python $variantBuilder --output-root $variantRoot
        Assert-ProjectWorldIntegration -Condition ($LASTEXITCODE -eq 0) `
            -Message 'Canonical package-locality variants failed to compile.'
        $packageLocality = $variantOutput | ConvertFrom-Json
        $compileResultPath = [string]$packageLocality.base_compile_result
    }
    $contentLock = Enter-ProjectWorldContentLock -ProjectRoot $projectRoot
    $priorDelegation = Enable-ProjectGeneratedContentLockDelegation -Lock $contentLock
    Assert-ProjectGeneratedContentNoProjectUnrealProcess -ProjectFile (Join-Path $projectRoot 'Alis.uproject') -Purpose 'Isolated layer lifecycle'
    $initialPaths = @($layerPaths) + @(Get-ProjectWorldGeneratedPaths @mapPaths)
    $initialDigest = Get-ProjectWorldIntegrationDigest -Paths $initialPaths
    $snapshotRecords = @(New-ProjectWorldGeneratedSnapshot @mapPaths -SnapshotRoot $snapshotRoot -AdditionalPaths $layerPaths)
    $protectedAuthoredSha256 = Get-ProjectWorldIntegrationDigest `
        -Paths @((Join-Path $roots.ContentRoot 'Authored'))

    $baseCompileHash = Get-ProjectWorldFileSha256 $compileResultPath
    $first = Invoke-ProjectWorldIntegrationRun `
        -Name '01-first-apply' -Mode Apply -ExtraArguments @('-EnrollManifests')
    Assert-ProjectWorldIntegration -Condition ($first.ExitCode -eq 0 -and $first.Result.status -ceq 'accepted') `
        -Message 'First layer enrollment did not commit.'
    $firstTerrain = @($first.Result.layer_inventories | Where-Object { $_.layer_id -ceq 'terrain' })
    $firstWater = @($first.Result.layer_inventories | Where-Object { $_.layer_id -ceq 'water' })
    Assert-ProjectWorldIntegration -Condition ($firstTerrain.Count -eq 1) `
        -Message 'First Apply did not emit one terrain inventory.'
    if ($ExpectedCellCount -gt 0) {
        Assert-ProjectWorldIntegration -Condition (
            [int]$first.Result.canonical_cell_count -eq $ExpectedCellCount -and
            [int]$firstTerrain[0].metrics.sections -eq $ExpectedCellCount -and
            @($firstTerrain[0].canonical_inputs).Count -eq $ExpectedCellCount) `
            -Message "Mesh Terrain topology does not cover all $ExpectedCellCount canonical cells."
    }
    if ($ExpectedSampleSpacingMeters -gt 0.0) {
        Assert-ProjectWorldIntegration -Condition (
            [double]$first.Result.sample_spacing_m[0] -eq $ExpectedSampleSpacingMeters -and
            [double]$first.Result.sample_spacing_m[1] -eq $ExpectedSampleSpacingMeters) `
            -Message 'Canonical sample spacing does not match the production contract.'
    }
    Assert-ProjectWorldIntegration -Condition (
        [double]$first.Result.georeferencing_placement_error_m -le $MaximumGeoReferenceErrorMeters -and
        [int]$first.Result.hlod_proxy_actor_count -eq 0 -and
        [int]$first.Result.hlod_layer_reference_count -eq 0 -and
        [int]$first.Result.hlod_eligible_generated_actor_count -eq 0) `
        -Message 'Georeferencing tolerance or the zero-HLOD contract failed.'
    if ($RequireWater) {
        Assert-ProjectWorldIntegration -Condition ($firstWater.Count -eq 1) `
            -Message 'First Apply did not emit one water inventory.'
        Assert-ProjectWorldIntegration -Condition (
            [int]$firstWater[0].metrics.cell_actors -gt 0 -and
            [int]$firstWater[0].metrics.cell_actors -eq [int]$firstWater[0].metrics.mesh_assets) `
            -Message 'Persistent cell-local water inventory is incomplete.'
    }
    Assert-ProjectWorldIntegration -Condition (
        (Get-ProjectWorldIntegrationDigest -Paths @((Join-Path $roots.ContentRoot 'Authored'))) -ceq
        $protectedAuthoredSha256) -Message 'First Apply changed protected authored bytes.'
    $reconstructionDigest = Get-ProjectWorldLayerSemanticDigest $first.Result
    $compilePin = $baseCompileHash
    Assert-ProjectWorldCompileIdentity $first.Result $compilePin (Get-ProjectWorldFileSha256 $compileResultPath)
    $firstActive = Read-ProjectWorldActiveSet -ManifestRoot $manifestRoot -ProjectRoot $projectRoot
    $firstScopeHashes = @{}
    foreach ($entry in @($firstActive.Record.scopes)) {
        $firstScopeHashes[[string]$entry.scope_id] = [string]$entry.manifest_sha256
    }
    $firstLayerHashes = @{}
    foreach ($scopeId in @($firstActive.Manifests.Keys | Where-Object { $_ -like 'layer_*' })) {
        $entry = @($firstActive.Record.scopes | Where-Object { $_.scope_id -ceq $scopeId })
        Assert-ProjectWorldIntegration -Condition ($entry.Count -eq 1) `
            -Message "Active-set entry is missing for layer scope: $scopeId"
        $firstLayerHashes[$scopeId] = [string]$entry[0].manifest_sha256
    }

    $unchanged = Invoke-ProjectWorldIntegrationRun -Name '02-unchanged-apply' -Mode Apply
    Assert-ProjectWorldIntegration -Condition ($unchanged.ExitCode -eq 0 -and $unchanged.Result.status -ceq 'accepted') `
        -Message 'Unchanged Apply did not commit.'
    foreach ($inventory in @($unchanged.Result.layer_inventories)) {
        Assert-ProjectWorldIntegration -Condition (@($inventory.final_dirty_units).Count -eq 0) `
            -Message "Unchanged layer was not a semantic no-op: $($inventory.layer_id)"
    }
    Assert-ProjectWorldIntegration -Condition (
        [int]$unchanged.Result.changes.updated_actors -eq 0 -and
        @($unchanged.Result.layer_inventories | Where-Object {
            $_.layer_id -ceq 'water' -and [int]$_.metrics.triangles_written -ne 0
        }).Count -eq 0) `
        -Message 'Unchanged Apply rewrote generated map or layer state.'
    Assert-ProjectWorldIntegration -Condition (
        (Get-ProjectWorldIntegrationDigest -Paths @((Join-Path $roots.ContentRoot 'Authored'))) -ceq
        $protectedAuthoredSha256) -Message 'Unchanged Apply changed protected authored bytes.'
    $unchangedActive = Read-ProjectWorldActiveSet -ManifestRoot $manifestRoot -ProjectRoot $projectRoot
    foreach ($scopeId in $firstScopeHashes.Keys) {
        $entry = @($unchangedActive.Record.scopes | Where-Object { $_.scope_id -ceq $scopeId })
        Assert-ProjectWorldIntegration -Condition (
            $entry.Count -eq 1 -and [string]$entry[0].manifest_sha256 -ceq $firstScopeHashes[$scopeId]) `
            -Message "Unchanged Apply advanced generated authority: $scopeId"
    }

    $cellId = [string]$firstTerrain[0].canonical_inputs[0].unit_id
    $incremental = Invoke-ProjectWorldIntegrationRun `
        -Name '03-one-cell-apply' -Mode Apply `
        -ExtraArguments @('-DirtyUnit', "terrain=$cellId")
    Assert-ProjectWorldIntegration -Condition ($incremental.ExitCode -eq 0 -and $incremental.Result.status -ceq 'accepted') `
        -Message 'One-cell Apply did not commit.'
    foreach ($layerId in @('terrain', 'water')) {
        $inventory = @($incremental.Result.layer_inventories | Where-Object { $_.layer_id -ceq $layerId })
        Assert-ProjectWorldIntegration `
            -Condition ($inventory.Count -eq 1 -and @($inventory[0].final_dirty_units).Count -eq 1 -and
                [string]$inventory[0].final_dirty_units[0] -ceq $cellId) `
            -Message "One-cell dependency closure is wrong for layer: $layerId"
    }
    $incrementalActive = Read-ProjectWorldActiveSet -ManifestRoot $manifestRoot -ProjectRoot $projectRoot
    foreach ($scopeId in $firstLayerHashes.Keys) {
        $incrementalInventory = @($incremental.Result.layer_inventories | Where-Object {
            [string]$_.scope_id -ceq $scopeId
        })
        Assert-ProjectWorldIntegration -Condition ($incrementalInventory.Count -eq 1) `
            -Message "Incremental Apply has no inventory for layer scope: $scopeId"
        if (@($incrementalInventory[0].final_dirty_units).Count -gt 0) {
            # Explicit/downstream dirtiness authorizes regeneration. Immutable authority must
            # follow the actual bytes; only a zero-dirty layer is required to retain its manifest.
            continue
        }
        $entry = @($incrementalActive.Record.scopes | Where-Object { $_.scope_id -ceq $scopeId })
        Assert-ProjectWorldIntegration `
            -Condition ($entry.Count -eq 1 -and
                [string]$entry[0].manifest_sha256 -ceq $firstLayerHashes[$scopeId]) `
            -Message "Zero-dirty layer authority advanced: $scopeId"
    }
    Assert-ProjectWorldIntegration -Condition (
        (Get-ProjectWorldIntegrationDigest -Paths @((Join-Path $roots.ContentRoot 'Authored'))) -ceq
        $protectedAuthoredSha256) -Message 'One-cell Apply changed protected authored bytes.'

    if ($ProvePackageLocality) {
        $base = Get-ProjectWorldLocalityState $incremental.Result $incrementalActive
        $patch = @($packageLocality.terrain_changed_cell_id)
        $terrainEdit = Invoke-ProjectWorldLocalityEdit '03a-genuine-terrain-change' $base `
            $packageLocality.terrain_compile_result $patch $patch
        $hydrology = @($packageLocality.water_changed_terrain_cell_ids)
        $waterCells = @(($hydrology + $packageLocality.water_changed_cell_ids) | Sort-Object -Unique)
        $compileResultPath = $packageLocality.water_compile_result
        $waterEdit = Invoke-ProjectWorldLocalityEdit '03b-genuine-water-only-change' $terrainEdit `
            $compileResultPath $hydrology $waterCells
        if ($waterEdit.WaterGeneration -le $terrainEdit.WaterGeneration) {
            throw 'Water edit did not advance water authority.'
        }
        $compilePin = $waterEdit.Run.Result.input_sha256
        $reconstructionDigest = Get-ProjectWorldLayerSemanticDigest $waterEdit.Run.Result
        $packageLocalityProof = [ordered]@{
            TerrainCellId = $patch[0]
            TerrainBasePath = $terrainEdit.ChangedPaths[0]
            HydrologicTerrainCells = $hydrology
            TerrainManifestGeneration = $terrainEdit.TerrainGeneration
            WaterManifestGeneration = $waterEdit.WaterGeneration
            SavedTerrainSha256 = Get-ProjectWorldSavedTerrainHash $waterEdit.Run
        }
    }

    $beforeRejected = Get-ProjectWorldIntegrationDigest -Paths @($statePaths + @(Get-ProjectWorldGeneratedPaths @mapPaths))
    $rejected = Invoke-ProjectWorldIntegrationRun `
        -Name '04-rejected-out-of-domain' -Mode Apply `
        -ExtraArguments @('-DirtyUnit', "water=$(([string]$first.Result.grid_id)):x2147483647:y2147483647")
    Assert-ProjectWorldIntegration `
        -Condition ($rejected.ExitCode -ne 0 -and $rejected.Result.status -ceq 'rejected') `
        -Message 'The out-of-domain dirty operation was not rejected.'
    $afterRejected = Get-ProjectWorldIntegrationDigest -Paths @($statePaths + @(Get-ProjectWorldGeneratedPaths @mapPaths))
    Assert-ProjectWorldIntegration -Condition ($afterRejected -ceq $beforeRejected) `
        -Message 'Rejected mutation did not restore exact content and authority state.'

    $lifecycle = [System.Collections.Generic.List[string]]::new()
    @('first_apply', 'unchanged_apply', 'one_cell_apply') |
        ForEach-Object { $lifecycle.Add($_) }
    if ($ProvePackageLocality) {
        $lifecycle.Add('genuine_terrain_change')
        $lifecycle.Add('genuine_water_only_change')
    }
    $lifecycle.Add('rejected_rollback')
    if ($ProveReconstruction) {
        Remove-ProjectWorldGeneratedPaths @mapPaths
        foreach ($path in $layerPaths) {
            $ownedPath = Assert-ProjectWorldOwnedPath -ContentRoot $roots.ContentRoot -Path $path
            if (Test-Path -LiteralPath $ownedPath) {
                Remove-Item -LiteralPath $ownedPath -Recurse -Force
            }
        }
        Assert-ProjectWorldIntegration -Condition (
            @(Get-ProjectWorldGeneratedPaths @mapPaths).Count -eq 0 -and
            @($layerPaths | Where-Object { Test-Path -LiteralPath $_ }).Count -eq 0) `
            -Message 'Clean reconstruction precondition did not remove every generated scope.'
        $reconstructed = Invoke-ProjectWorldIntegrationRun `
            -Name '05-clean-reconstruction' -Mode Apply -ExtraArguments @('-Reconstruct')
        Assert-ProjectWorldIntegration -Condition (
            $reconstructed.ExitCode -eq 0 -and $reconstructed.Result.status -ceq 'accepted') `
            -Message 'Clean reconstruction did not commit.'
        Assert-ProjectWorldCompileIdentity $reconstructed.Result $compilePin (Get-ProjectWorldFileSha256 $compileResultPath)
        Assert-ProjectWorldIntegration -Condition (
            (Get-ProjectWorldLayerSemanticDigest $reconstructed.Result) -ceq $reconstructionDigest) `
            -Message 'Clean reconstruction changed generated-layer semantics.'
        Assert-ProjectWorldIntegration -Condition (
            (Get-ProjectWorldIntegrationDigest -Paths @((Join-Path $roots.ContentRoot 'Authored'))) -ceq
            $protectedAuthoredSha256) -Message 'Clean reconstruction changed protected authored bytes.'
        if ($ProvePackageLocality -and
            (Get-ProjectWorldSavedTerrainHash $reconstructed) -cne $packageLocalityProof.SavedTerrainSha256) {
            throw 'Clean reconstruction changed saved Terrain geometry.'
        }
        $lifecycle.Add('clean_reconstruction')
    }

    $deleteName = if ($ProveReconstruction) { '06-delete' } else { '05-delete' }
    $delete = Invoke-ProjectWorldIntegrationRun -Name $deleteName -Mode Delete
    Assert-ProjectWorldIntegration -Condition ($delete.ExitCode -eq 0 -and $delete.Result.status -ceq 'accepted') `
        -Message 'Delete did not commit.'
    $deletedActive = Read-ProjectWorldActiveSet -ManifestRoot $manifestRoot -ProjectRoot $projectRoot
    Assert-ProjectWorldIntegration -Condition ($deletedActive.Record.scopes.Count -eq 0) `
        -Message 'Delete left active realization scopes behind.'
    Assert-ProjectWorldIntegration -Condition (
        (Get-ProjectWorldIntegrationDigest -Paths @((Join-Path $roots.ContentRoot 'Authored'))) -ceq
        $protectedAuthoredSha256) -Message 'Delete changed protected authored bytes.'
    $lifecycle.Add('delete')

    if ((Get-ProjectWorldFileSha256 $compileResultPath) -cne $compilePin) { throw 'Final compile input changed.' }
    $summary = [ordered]@{
        schema_version = 1
        status = 'accepted'
        world_data_plugin = $worldDataPlugin
        realization_profile_id = [string]$realization.profile_id
        compile_result_sha256 = $baseCompileHash
        final_compile_result_sha256 = $compilePin
        host_seconds = $elapsed
        lifecycle = @($lifecycle)
        one_cell_dirty_unit = $cellId
        canonical_cell_count = [int]$first.Result.canonical_cell_count
        sample_spacing_m = @($first.Result.sample_spacing_m)
        terrain_section_count = [int]$firstTerrain[0].metrics.sections
        water_cell_actor_count = $(if ($firstWater.Count -eq 1) { [int]$firstWater[0].metrics.cell_actors } else { 0 })
        maximum_georeference_error_m = $MaximumGeoReferenceErrorMeters
        observed_georeference_error_m = [double]$first.Result.georeferencing_placement_error_m
        hlod_proxy_actor_count = [int]$first.Result.hlod_proxy_actor_count
        rejected_state_sha256 = $afterRejected
        unchanged_active_set_sha256 = $unchangedActive.Sha256
        protected_authored_sha256 = $protectedAuthoredSha256
        layer_semantic_reconstruction_sha256 = $(if ($ProveReconstruction) { $reconstructionDigest } else { $null })
        package_locality = $packageLocalityProof
        active_scope_count_after_delete = 0
    }
}
finally {
    try {
        if ($snapshotRecords.Count -gt 0) {
            Assert-ProjectGeneratedContentNoProjectUnrealProcess -ProjectFile (Join-Path $projectRoot 'Alis.uproject') -Purpose 'Layer fixture restoration'
            Restore-ProjectWorldGeneratedSnapshot @mapPaths -Records $snapshotRecords
            $paths = @($layerPaths) + @(Get-ProjectWorldGeneratedPaths @mapPaths)
            if ((Get-ProjectWorldIntegrationDigest -Paths $paths) -cne $initialDigest) {
                throw "Restoration mismatch. Snapshot retained at $snapshotRoot"
            }
        }
        if (Test-Path -LiteralPath $workRoot) {
            Remove-ProjectWorldGeneratedSnapshot -TransactionParent $workParent -TransactionRoot $workRoot
        }
    }
    finally {
        if ($null -ne $contentLock) {
            Disable-ProjectGeneratedContentLockDelegation -Prior $priorDelegation
            $contentLock.Dispose()
        }
    }
}

Write-ProjectWorldJson -Path (Join-Path $evidenceRoot 'summary.json') -Document $summary
Write-Host "[ProjectWorldLayerLifecycle] accepted: $(Join-Path $evidenceRoot 'summary.json')"
