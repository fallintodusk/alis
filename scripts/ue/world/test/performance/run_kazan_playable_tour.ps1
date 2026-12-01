# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.

#Requires -Version 5.1

[CmdletBinding()]
param(
    [int]$GameTimeoutSeconds = 720,
    [switch]$DescribeOperation,
    [switch]$AcceptInconclusivePerformance,
    [switch]$SkipPerformanceBenchmark,
    [string]$DevelopmentPreviewRoot
)

$ErrorActionPreference = 'Stop'
$worldRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$projectRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $worldRoot))
$packageScript = Join-Path $projectRoot 'scripts\ue\package\package_release.ps1'
$waterVerifier = Join-Path $projectRoot 'scripts\ue\world\test\water_temporal_stability.ps1'
$waterViewpointVerifier = Join-Path $projectRoot `
    'scripts\ue\world\test\verify_canonical_feature_viewpoint.ps1'
$compilerBootstrap = Join-Path $projectRoot 'tools\World\CanonicalCompilation\bootstrap.py'
$worldPythonResolver = Join-Path $projectRoot 'tools\World\ExecutionEnvironment\resolve_python_host.ps1'
$compilerProfile = Join-Path $projectRoot `
    'Plugins\World\ProjectWorldData\Data\Profiles\CanonicalCompilation\kazan_territory_v1.compile.json'
$runtimeProfile = Join-Path $projectRoot `
    'Plugins\World\ProjectWorldData\Data\Runtime\kazan_territory_512_1536_v1.json'
$activeManifestSet = Join-Path $projectRoot `
    'Plugins\World\ProjectWorldData\Data\Manifests\active_set.json'
$sourceStateTool = Join-Path $projectRoot 'scripts\ue\package\prepare_release.py'
$mapPackage = '/ProjectWorldData/Generated/Territory/L_ProjectWorldKazanTerritory'
$shippingWaterTargetXCentimeters = 0.0
$shippingWaterTargetYCentimeters = -80000.0
$runId = [Guid]::NewGuid().ToString('N')
$operationId = "kazan_playable_tour_$runId"
$evidenceRoot = Join-Path $projectRoot "Saved\Validation\WorldRealization\playable-tour\$runId"
$ownerRoot = Join-Path $projectRoot 'tmp\world\playable_tour'
$workRoot = Join-Path $ownerRoot $runId
$runtimeRoot = Join-Path $ownerRoot 'runtime'
$focusedProbeRoot = Join-Path $ownerRoot 'focused_slide'
$developmentPackage = Join-Path $runtimeRoot 'development'
$shippingPackage = Join-Path $runtimeRoot 'shipping'
$packageRoot = Join-Path $projectRoot 'Saved\PackageRelease\KazanPlayableTour'
$finalPackage = Join-Path $projectRoot 'Saved\PackageRelease\KazanPlayableTour\Candidate'
$previousFinalPackage = Join-Path $projectRoot 'Saved\PackageRelease\KazanPlayableTour\PreviousCandidate'
. (Join-Path $PSScriptRoot 'project_world_performance_evidence.ps1')
. (Join-Path $PSScriptRoot 'project_world_product_route_arguments.ps1')
. (Join-Path $PSScriptRoot 'project_world_packaged_game.ps1')
. (Join-Path $PSScriptRoot 'project_world_shipping_water_proof.ps1')
. (Join-Path $PSScriptRoot 'project_world_building_evidence.ps1')
. (Join-Path $PSScriptRoot 'project_world_development_preview.ps1')

function Assert-PlayableTour {
    param(
        [Parameter(Mandatory = $true)][bool]$Condition,
        [Parameter(Mandatory = $true)][string]$Message
    )
    if (-not $Condition) {
        throw $Message
    }
}

function Get-PlayableTourExecutable {
    param([Parameter(Mandatory = $true)][string]$PackageRoot)
    $candidates = @(Get-ChildItem -LiteralPath (Join-Path $PackageRoot 'Windows') `
        -Recurse -File -Filter 'Alis*.exe' |
        Where-Object { $_.FullName -match '[\\/]Alis[\\/]Binaries[\\/]Win64[\\/]' } |
        Sort-Object FullName)
    Assert-PlayableTour ($candidates.Count -eq 1) `
        "Expected exactly one staged game executable under $PackageRoot."
    return $candidates[0].FullName
}

function Get-PlayableTourSourceStateDigest {
    $output = @(& python $sourceStateTool source-state --source-root $projectRoot)
    Assert-PlayableTour ($LASTEXITCODE -eq 0) 'Unable to compute release source state.'
    Assert-PlayableTour ($output.Count -eq 1 -and $output[0] -match '^[a-f0-9]{64}$') `
        'Release source-state tool returned an invalid digest.'
    return $output[0]
}

function Assert-PlayableTourSourceState {
    param(
        [Parameter(Mandatory = $true)][string]$ExpectedSourceHash,
        [Parameter(Mandatory = $true)][string]$ExpectedRuntimeHash,
        [Parameter(Mandatory = $true)][string]$Stage
    )
    Assert-PlayableTour ((Get-PlayableTourSourceStateDigest) -ceq $ExpectedSourceHash) `
        "Source state changed during the playable-tour transaction at $Stage."
    $currentRuntimeHash = (Get-FileHash -LiteralPath $runtimeProfile -Algorithm SHA256).Hash.ToLowerInvariant()
    Assert-PlayableTour ($currentRuntimeHash -ceq $ExpectedRuntimeHash) `
        "Runtime profile changed during the playable-tour transaction at $Stage."
}

function Measure-PlayableTourHostLoad {
    return Measure-ProjectWorldPerformanceHostLoad
}

function Remove-PlayableTourWorkspace {
    param([Parameter(Mandatory = $true)][string]$Path)
    $owner = [IO.Path]::GetFullPath($ownerRoot).TrimEnd('\', '/')
    $target = [IO.Path]::GetFullPath($Path)
    if (-not $target.StartsWith(
            $owner + [IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase)) {
        throw "Playable-tour cleanup escaped its owner root: $target"
    }
    if (Test-Path -LiteralPath $target) {
        Remove-Item -LiteralPath $target -Recurse -Force
    }
}

function Remove-PlayableTourPackage {
    param([Parameter(Mandatory = $true)][string]$Path)
    $target = [IO.Path]::GetFullPath($Path).TrimEnd('\', '/')
    $allowed = @($finalPackage, $previousFinalPackage) | ForEach-Object {
        [IO.Path]::GetFullPath($_).TrimEnd('\', '/')
    }
    if (@($allowed | Where-Object {
                $_.Equals($target, [StringComparison]::OrdinalIgnoreCase)
            }).Count -ne 1) {
        throw "Playable-tour package cleanup escaped its exact owner targets: $target"
    }
    if (Test-Path -LiteralPath $target) {
        try {
            Remove-Item -LiteralPath $target -Recurse -Force -ErrorAction Stop
        }
        catch [System.IO.IOException] {
            # A terminal may keep the stable package root as its current directory.
            # Windows then refuses to rename/remove that directory even though its
            # one owned payload remains movable. Clear the payload and retain only
            # the empty stable root; publication below reuses it safely.
            $children = @(Get-ChildItem -LiteralPath $target -Force)
            foreach ($child in $children) {
                Remove-Item -LiteralPath $child.FullName -Recurse -Force
            }
            Assert-PlayableTour (@(Get-ChildItem -LiteralPath $target -Force).Count -eq 0) `
                "Playable-tour package root remained non-empty after bounded cleanup: $target"
            try {
                Remove-Item -LiteralPath $target -Force -ErrorAction Stop
            }
            catch [System.IO.IOException] {
                # Keeping an empty stable root is harmless and avoids fighting an
                # unrelated shell handle. Package payload authority is the Windows
                # child moved by Move-PlayableTourPackage.
            }
        }
    }
}

function Move-PlayableTourPackage {
    param(
        [Parameter(Mandatory = $true)][string]$Source,
        [Parameter(Mandatory = $true)][string]$Destination
    )

    $sourcePath = [IO.Path]::GetFullPath($Source).TrimEnd('\', '/')
    $destinationPath = [IO.Path]::GetFullPath($Destination).TrimEnd('\', '/')
    $allowed = @($finalPackage, $previousFinalPackage, $developmentPackage, $shippingPackage) |
        ForEach-Object { [IO.Path]::GetFullPath($_).TrimEnd('\', '/') }
    foreach ($candidate in @($sourcePath, $destinationPath)) {
        Assert-PlayableTour (@($allowed | Where-Object {
                    $_.Equals($candidate, [StringComparison]::OrdinalIgnoreCase)
                }).Count -eq 1) "Playable-tour package move escaped its exact owner roots: $candidate"
    }
    Assert-PlayableTour (Test-Path -LiteralPath $sourcePath -PathType Container) `
        "Playable-tour package move source is missing: $sourcePath"

    if (-not (Test-Path -LiteralPath $destinationPath)) {
        try {
            Move-Item -LiteralPath $sourcePath -Destination $destinationPath -ErrorAction Stop
            return
        }
        catch [System.IO.IOException] {
            # Fall through to payload rotation when Windows has the source root
            # open as another process's current directory.
        }
    }

    if (-not (Test-Path -LiteralPath $destinationPath)) {
        New-Item -ItemType Directory -Path $destinationPath -Force | Out-Null
    }
    Assert-PlayableTour (@(Get-ChildItem -LiteralPath $destinationPath -Force).Count -eq 0) `
        "Playable-tour package move destination is not empty: $destinationPath"
    $payload = @(Get-ChildItem -LiteralPath $sourcePath -Force)
    $windows = @($payload | Where-Object { $_.PSIsContainer -and $_.Name -ceq 'Windows' })
    $unexpected = @($payload | Where-Object {
            -not ($_.PSIsContainer -and $_.Name -ceq 'Windows') -and
            -not (-not $_.PSIsContainer -and $_.Name -ceq 'package_summary.txt')
        })
    Assert-PlayableTour ($windows.Count -eq 1 -and $unexpected.Count -eq 0) `
        "Playable-tour package root has an invalid payload shape: $sourcePath"
    $moved = [Collections.Generic.List[string]]::new()
    try {
        foreach ($item in @($payload | Sort-Object @{ Expression = { $_.PSIsContainer } }, Name)) {
            Move-Item -LiteralPath $item.FullName -Destination $destinationPath -ErrorAction Stop
            $moved.Add($item.Name)
        }
    }
    catch {
        foreach ($name in @($moved | Select-Object -Last $moved.Count)) {
            $movedPath = Join-Path $destinationPath $name
            if (Test-Path -LiteralPath $movedPath) {
                Move-Item -LiteralPath $movedPath -Destination $sourcePath -ErrorAction SilentlyContinue
            }
        }
        throw
    }
    Assert-PlayableTour (@(Get-ChildItem -LiteralPath $sourcePath -Force).Count -eq 0) `
        "Playable-tour source root retained payload after rotation: $sourcePath"
    try {
        Remove-Item -LiteralPath $sourcePath -Force -ErrorAction Stop
    }
    catch [System.IO.IOException] {
        # Stable roots may remain empty while held by a shell. Transient roots
        # are removed by the owner cleanup in the transaction finally block.
    }
}

function Invoke-PlayableTourPackage {
    param(
        [Parameter(Mandatory = $true)][string]$OutputRoot,
        [Parameter(Mandatory = $true)][string]$Configuration
    )
    & $packageScript -OutputDir $OutputRoot -ClientConfig $Configuration `
        -RequiredCookMap $mapPackage
    Assert-PlayableTour ($LASTEXITCODE -eq 0) `
        "$Configuration launcher-engine packaging failed."
}

function Invoke-PlayableTourGame {
    param(
        [Parameter(Mandatory = $true)][string]$Executable,
        [Parameter(Mandatory = $true)][string]$Configuration,
        [Parameter(Mandatory = $true)][string]$RunOperationId,
        [Parameter(Mandatory = $true)][string]$CorrectnessPath,
        [Parameter(Mandatory = $true)][string]$LogPath,
        [string]$PerformancePath,
        [string]$CsvPath,
        [string]$SamplePath,
        [string]$ScreenshotPath,
        [string]$Stage = "Kazan $Configuration gameplay"
    )
    $routeParameters = @{
        Experience = 'KazanTerritory'; Map = $mapPackage
        Runtime = 'kazan_territory_512_1536_v1'; RuntimeHash = $script:runtimeProfileHash
        Edge = $script:edgeArgument; OperationId = $RunOperationId
        CorrectnessPath = $CorrectnessPath; LogPath = $LogPath
    }
    if ($Configuration -ceq 'Development') {
        $routeParameters.PerformancePath = $PerformancePath
        $routeParameters.CsvPath = $CsvPath; $routeParameters.SamplePath = $SamplePath
        $routeParameters.ScreenshotPath = $ScreenshotPath
    }
    if ($Configuration -ceq 'Shipping') {
        $routeParameters.BuildingReferencePath = $script:buildingReferencePath
    }
    $arguments = @(Get-ProjectWorldProductRouteArguments @routeParameters)
    Invoke-ProjectWorldPackagedGame -Executable $Executable -Arguments $arguments -Stage $Stage `
        -LogPath $(if ($Configuration -ceq 'Development') { $LogPath }) `
        -TimeoutSeconds $GameTimeoutSeconds `
        -TimeoutMessage "$Configuration playable-tour process exceeded the bounded timeout."
}

function Invoke-ShippingWaterProof {
    param([string]$Executable, [string]$ResultPath, [string]$ReferencePath,
          [string]$RepeatPath, [string]$ProductPath)
    Invoke-ProjectWorldShippingWaterProof -Executable $Executable -ResultPath $ResultPath `
        -ReferencePath $ReferencePath -RepeatPath $RepeatPath -ProductPath $ProductPath `
        -OperationId $operationId -Experience KazanTerritory -MapPackage $mapPackage `
        -RuntimeProfileId kazan_territory_512_1536_v1 -RuntimeProfileHash $script:runtimeProfileHash `
        -Target @($shippingWaterTargetXCentimeters, $shippingWaterTargetYCentimeters) `
        -GameTimeoutSeconds $GameTimeoutSeconds
}

function Read-ShippingWaterProof {
    param([string]$Path)
    Read-ProjectWorldShippingWaterProof -Path $Path -OperationId $operationId `
        -MapPackage $mapPackage -RuntimeProfileId kazan_territory_512_1536_v1 `
        -RuntimeProfileHash $script:runtimeProfileHash
}

function Assert-PlayableTourNormalExit {
    param(
        [Parameter(Mandatory = $true)][string]$LogPath,
        [Parameter(Mandatory = $true)][string]$Configuration
    )
    Assert-PlayableTour (Test-Path -LiteralPath $LogPath -PathType Leaf) `
        "$Configuration playable-tour log is missing."
    $log = Get-Content -LiteralPath $LogPath -Raw
    Assert-PlayableTour (
        $log.Contains('LogExit: Exiting.') -and
        $log.Contains('Log file closed') -and
        -not $log.Contains('Assertion failed:') -and
        -not $log.Contains('Fatal error:')) `
        "$Configuration playable-tour log does not prove a clean terminal exit."
}

function Read-PlayableTourCorrectness {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][string]$Configuration,
        [Parameter(Mandatory = $true)][string]$ExpectedOperationId
    )
    Assert-PlayableTour (Test-Path -LiteralPath $Path -PathType Leaf) `
        "$Configuration product-route receipt is missing."
    $receipt = Get-Content -LiteralPath $Path -Raw | ConvertFrom-Json
    Assert-PlayableTour (
        [string]$receipt.status -ceq 'accepted' -and
        [string]$receipt.operation_id -ceq $ExpectedOperationId -and
        [string]$receipt.map_package -ceq $mapPackage -and
        [string]$receipt.runtime_profile -ceq 'kazan_territory_512_1536_v1' -and
        [string]$receipt.runtime_profile_sha256 -ceq $runtimeProfileHash -and
        [string]$receipt.build_configuration -ceq $Configuration -and
        [string]$receipt.game_mode -ceq '/Script/ProjectSinglePlay.SinglePlayerGameMode' -and
        [string]$receipt.pawn_class -ceq '/Script/ProjectCharacter.DefinitionCharacter' -and
        [bool]$receipt.project_loading_provenance -and
        [bool]$receipt.possessed_player -and
        [bool]$receipt.grounded_player -and
        [bool]$receipt.normal_movement -and
        [bool]$receipt.terrain_collision -and
        [bool]$receipt.road_collision -and
        [bool]$receipt.building_collision -and
        [bool]$receipt.gameplay_interaction -and
        [bool]$receipt.center_unloaded_at_edge -and
        [bool]$receipt.edge_loaded -and
        [bool]$receipt.center_reloaded -and
        [bool]$receipt.preview_flight_restored -and
        [string]$receipt.gpu_adapter -ceq 'NVIDIA GeForce RTX 4070' -and
        [string]$receipt.rhi -ceq 'D3D12') `
        "$Configuration product-route receipt failed its identity/correctness contract."
    Assert-PlayableTour (Test-Path -LiteralPath ([string]$receipt.screenshot) -PathType Leaf) `
        "$Configuration product-route screenshot is missing."
    if ($Configuration -ceq 'Shipping') { Assert-ProjectWorldBuildingEvidence -Receipt $receipt }
    return $receipt
}

function Read-PlayableTourPerformance {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][string]$ExpectedOperationId,
        [Parameter(Mandatory = $true)][string]$ExpectedSamplePath,
        [Parameter(Mandatory = $true)][int]$ProcessExitCode
    )
    Assert-PlayableTour (Test-Path -LiteralPath $Path -PathType Leaf) `
        'Development performance receipt is missing.'
    $receipt = Get-Content -LiteralPath $Path -Raw | ConvertFrom-Json
    $initialCenterCells = @($receipt.initial_center_cell_ids)
    $unloadedCenterCells = @($receipt.unloaded_center_cell_ids)
    $reloadedCenterCells = @($receipt.reloaded_center_cell_ids)
    $completedCenterCycles = @($unloadedCenterCells | Where-Object {
            $reloadedCenterCells -contains $_ -and $initialCenterCells -contains $_
        })
    $outcome = Get-ProjectWorldPerformanceChildOutcome -Receipt $receipt `
        -ProcessExitCode $ProcessExitCode
    Assert-PlayableTour $outcome.valid `
        'Development child failed outside the aggregatable Frame p95 decision.'
    Assert-PlayableTour (
        [string]$receipt.operation_id -ceq $ExpectedOperationId -and
        [string]$receipt.build_configuration -ceq 'Development' -and
        $receipt.requires_cooked_data -is [bool] -and $receipt.requires_cooked_data -and
        [string]$receipt.gpu_adapter -ceq 'NVIDIA GeForce RTX 4070' -and
        [string]$receipt.rhi -ceq 'D3D12' -and
        [string]$receipt.quality_preset -ceq 'High' -and
        [int]$receipt.resolution_x -eq 2560 -and
        [int]$receipt.resolution_y -eq 1440 -and
        (Test-ProjectWorldPerformanceEnvelopeReceipt -Receipt $receipt) -and
        [int]$receipt.streaming_failures -eq 0 -and
        [bool]$receipt.center_cell_streaming_cycle -and
        $initialCenterCells.Count -eq [int]$receipt.initial_center_cell_count -and
        $unloadedCenterCells.Count -eq [int]$receipt.unloaded_center_cell_count -and
        $reloadedCenterCells.Count -eq [int]$receipt.reloaded_center_cell_count -and
        $completedCenterCycles.Count -gt 0 -and
        [bool]$receipt.playable_tour -and
        [string]$receipt.input_method -ceq `
            'APlayerController::InputKey/FInputKeyEventArgs::CreateSimulated' -and
        [int]$receipt.input_event_count -gt 0 -and
        [bool]$receipt.pause_menu_opened -and
        [bool]$receipt.pause_menu_closed -and
        [int]$receipt.waypoints_reached -ge 3 -and
        [double]$receipt.ascent_cm -gt 4000.0 -and
        [double]$receipt.descent_cm -gt 3000.0 -and
        [double]$receipt.horizontal_displacement_cm -gt 100000.0 -and
        [bool]$receipt.collision_blocked_descent -and
        [bool]$receipt.collision_slide) `
        'Development playable-tour performance/input contract was rejected.'
    Assert-PlayableTour (Test-Path -LiteralPath ([string]$receipt.csv_capture) -PathType Leaf) `
        'Development CSV capture is missing.'
    Assert-PlayableTour (
        $null -ne $receipt.PSObject.Properties['raw_sample_capture'] -and
        ([IO.Path]::GetFullPath([string]$receipt.raw_sample_capture)).Equals(
            [IO.Path]::GetFullPath($ExpectedSamplePath),
            [StringComparison]::OrdinalIgnoreCase) -and
        (Test-Path -LiteralPath $ExpectedSamplePath -PathType Leaf)) `
        'Development exact collector-sample capture is missing or unauthenticated.'
    Assert-PlayableTour (Test-Path -LiteralPath ([string]$receipt.playable_tour_screenshot) -PathType Leaf) `
        'Development playable-tour screenshot is missing.'
    return $receipt
}

if ($DescribeOperation) {
    $edge = Get-ProjectWorldCanonicalProductEdge -ProjectRoot $projectRoot `
        -CompilerProfile $compilerProfile -CellFile 'cell_x8_y-2.json' -HeightCentimeters 10000
    return [pscustomobject]@{
        Name = 'Kazan'; Experience = 'KazanTerritory'; Map = $mapPackage
        Runtime = 'kazan_territory_512_1536_v1'; RuntimePath = $runtimeProfile
        Edge = $edge; InteractionRequired = $true; PreciseCenterReturn = $false; Radius = 2500.0
    }
}

Assert-PlayableTour (-not $DevelopmentPreviewRoot -or (-not $AcceptInconclusivePerformance -and -not $SkipPerformanceBenchmark)) `
    'Development preview retention and a release performance waiver are mutually exclusive.'
New-Item -ItemType Directory -Path $evidenceRoot, $ownerRoot, $packageRoot -Force | Out-Null
$worldPython = @(& $worldPythonResolver)
Assert-PlayableTour ($LASTEXITCODE -eq 0 -and $worldPython.Count -eq 1) `
    'Unable to resolve the pinned World Python host.'
$worldPython = $worldPython[0]
if (Test-Path -LiteralPath $previousFinalPackage) {
    if (Test-Path -LiteralPath $finalPackage) {
        Remove-PlayableTourPackage -Path $previousFinalPackage
    }
    else {
        Move-PlayableTourPackage -Source $previousFinalPackage -Destination $finalPackage
    }
}
Remove-PlayableTourWorkspace -Path $runtimeRoot
Remove-PlayableTourWorkspace -Path $focusedProbeRoot
New-Item -ItemType Directory -Path $workRoot, $runtimeRoot -Force | Out-Null
if (Test-Path -LiteralPath $finalPackage) {
    Move-PlayableTourPackage -Source $finalPackage -Destination $previousFinalPackage
}
$accepted = $false
try {
    Write-ProjectWorldPackagedStage -Name 'Preparing packaged world validation'
    $runtimeProfileHash = (Get-FileHash -LiteralPath $runtimeProfile -Algorithm SHA256).Hash.ToLowerInvariant()
    $sourceStateHash = Get-PlayableTourSourceStateDigest
    $sourceRevision = (& git -C $projectRoot rev-parse HEAD).Trim()
    Assert-PlayableTour ($LASTEXITCODE -eq 0 -and -not [string]::IsNullOrWhiteSpace($sourceRevision)) `
        'Unable to freeze the playable-tour source revision.'
    $materializeOutput = @(& $worldPython -S $compilerBootstrap materialize --profile $compilerProfile)
    Assert-PlayableTour ($LASTEXITCODE -eq 0 -and $materializeOutput.Count -gt 0) `
        'Canonical authority materialization failed.'
    $materialized = $materializeOutput[-1] | ConvertFrom-Json
    Assert-PlayableTour ([string]$materialized.status -ceq 'accepted') `
        'Canonical authority materialization was not accepted.'
    Assert-PlayableTourSourceState -ExpectedSourceHash $sourceStateHash `
        -ExpectedRuntimeHash $runtimeProfileHash -Stage 'after authority materialization'
    $compileResultValue = [string]$materialized.result_path
    $compileResult = if ([IO.Path]::IsPathRooted($compileResultValue)) {
        [IO.Path]::GetFullPath($compileResultValue)
    }
    else {
        [IO.Path]::GetFullPath((Join-Path $projectRoot $compileResultValue))
    }
    $waterAuthorityPath = Join-Path $evidenceRoot 'water-viewpoint-authority.json'
    & $waterViewpointVerifier -CompileResult $compileResult `
        -ActiveManifestSet $activeManifestSet `
        -UnrealXCentimeters $shippingWaterTargetXCentimeters `
        -UnrealYCentimeters $shippingWaterTargetYCentimeters `
        -FeatureId 'alis:osm:relation:7493502' -FeatureClass 'water' `
        -ReceiptPath $waterAuthorityPath | Out-Null
    Assert-PlayableTour ($LASTEXITCODE -eq 0) 'Shipping Water viewpoint authority verification failed.'
    $waterAuthority = Get-Content -LiteralPath $waterAuthorityPath -Raw | ConvertFrom-Json
    Assert-PlayableTour (
        [string]$waterAuthority.status -ceq 'accepted' -and
        [string]$waterAuthority.target_cell_id -ceq 'grid_413718bc833994e5:x1:y1' -and
        [string]$waterAuthority.feature_id -ceq 'alis:osm:relation:7493502' -and
        [string]$waterAuthority.feature_class -ceq 'water') `
        'Shipping Water viewpoint authority receipt is invalid.'
    $edgeCell = Get-Content -LiteralPath `
        (Join-Path (Split-Path -Parent $compileResult) 'canonical\cells\cell_x8_y-2.json') `
        -Raw | ConvertFrom-Json
    $coverage = Get-Content -LiteralPath `
        (Join-Path (Split-Path -Parent $compileResult) 'canonical\coverage.json') `
        -Raw | ConvertFrom-Json
    $edgeX = (([double]$edgeCell.bounds[0] + [double]$edgeCell.bounds[2]) / 2.0 -
        [double]$coverage.engine_georeference_origin[0]) * 100.0
    $edgeY = -((([double]$edgeCell.bounds[1] + [double]$edgeCell.bounds[3]) / 2.0 -
        [double]$coverage.engine_georeference_origin[1]) * 100.0)
    $edgeArgument = '{0},{1},10000' -f `
        $edgeX.ToString('0.###', [Globalization.CultureInfo]::InvariantCulture), `
        $edgeY.ToString('0.###', [Globalization.CultureInfo]::InvariantCulture)

    $developmentRoot = Join-Path $evidenceRoot 'development'
    New-Item -ItemType Directory -Path $developmentRoot -Force | Out-Null
    Assert-PlayableTourSourceState -ExpectedSourceHash $sourceStateHash `
        -ExpectedRuntimeHash $runtimeProfileHash -Stage 'before Development packaging'
    Invoke-ProjectReleaseStage -Stage 'Development package' -Operation {
        Invoke-PlayableTourPackage -OutputRoot $developmentPackage -Configuration 'Development'
    }
    Write-ProjectWorldPackagedStage -Name 'Verifying Development package'
    Assert-PlayableTourSourceState -ExpectedSourceHash $sourceStateHash `
        -ExpectedRuntimeHash $runtimeProfileHash -Stage 'after Development packaging'
    Move-PlayableTourPackage -Source $developmentPackage -Destination $finalPackage
    $developmentExecutable = Get-PlayableTourExecutable -PackageRoot $finalPackage
    $developmentPackageHash = Get-ProjectWorldPackagePayloadDigest -Path $finalPackage
    $developmentExecutableHash = (Get-FileHash -LiteralPath $developmentExecutable `
        -Algorithm SHA256).Hash.ToLowerInvariant()
    $hostLoadWindows = [Collections.Generic.List[object]]::new()
    $developmentChildren = [Collections.Generic.List[object]]::new()
    $developmentExitCodes = [Collections.Generic.List[int]]::new()
    $developmentRunCount = if ($SkipPerformanceBenchmark) { 1 } else { 3 }
    $developmentStage = if ($SkipPerformanceBenchmark) { 'Kazan Development correctness' } else { 'Kazan Development performance' }
    for ($developmentIndex = 1; $developmentIndex -le $developmentRunCount; ++$developmentIndex) {
        $childName = "run-{0:D2}" -f $developmentIndex
        $childRoot = Join-Path $developmentRoot $childName
        New-Item -ItemType Directory -Path $childRoot -Force | Out-Null
        $childOperationId = "$operationId-development-$childName"
        $childCorrectnessPath = Join-Path $childRoot 'product-route.json'
        $childPerformancePath = Join-Path $childRoot 'performance.json'
        $childCsvPath = Join-Path $childRoot 'performance.csv'
        $childSamplePath = Join-Path $childRoot 'performance.samples.csv'
        $childScreenshotPath = Join-Path $childRoot 'playable-tour.png'
        $childLogPath = Join-Path $childRoot 'game.log'
        $benchmarkArguments = @{}
        if (!$SkipPerformanceBenchmark) {
            $benchmarkArguments = @{ PerformancePath = $childPerformancePath; CsvPath = $childCsvPath
                SamplePath = $childSamplePath; ScreenshotPath = $childScreenshotPath }
            $beforeLoad = Measure-PlayableTourHostLoad
            $hostLoadWindows.Add([pscustomobject]@{ phase = "$childName-before"
                cpu_percent = $beforeLoad.cpu_percent; gpu_percent = $beforeLoad.gpu_percent })
        }
        $childExitCode = Invoke-PlayableTourGame `
            -Executable $developmentExecutable -Configuration 'Development' `
            -Stage "$developmentStage - run $developmentIndex of $developmentRunCount" `
            -RunOperationId $childOperationId `
            -CorrectnessPath $childCorrectnessPath -LogPath $childLogPath @benchmarkArguments
        if (!$SkipPerformanceBenchmark) {
            $afterLoad = Measure-PlayableTourHostLoad
            $hostLoadWindows.Add([pscustomobject]@{ phase = "$childName-after"
                cpu_percent = $afterLoad.cpu_percent; gpu_percent = $afterLoad.gpu_percent })
        }
        Assert-PlayableTour ($childExitCode -eq 0 -or (!$SkipPerformanceBenchmark -and $childExitCode -eq 10)) `
            "Development child $childName exited abnormally with code $childExitCode."
        Assert-PlayableTourNormalExit -LogPath $childLogPath -Configuration 'Development'
        Assert-PlayableTourSourceState -ExpectedSourceHash $sourceStateHash `
            -ExpectedRuntimeHash $runtimeProfileHash `
            -Stage "after Development execution $childName"
        $childCorrectness = Read-PlayableTourCorrectness `
            -Path $childCorrectnessPath -Configuration 'Development' `
            -ExpectedOperationId $childOperationId
        $childPerformance = if (!$SkipPerformanceBenchmark) {
            Read-PlayableTourPerformance -Path $childPerformancePath -ExpectedOperationId $childOperationId `
                -ExpectedSamplePath $childSamplePath -ProcessExitCode $childExitCode
        }
        Assert-PlayableTour ((Get-ProjectWorldPackagePayloadDigest -Path $finalPackage) -ceq `
                $developmentPackageHash) `
            "Development package payload bytes changed during $childName."
        $developmentExitCodes.Add($childExitCode)
        $developmentChildren.Add([pscustomobject][ordered]@{
                ExpectedOperationId = $childOperationId
                ExpectedProcessExitCode = $childExitCode
                ReceiptPath = $childPerformancePath
                SamplePath = $childSamplePath
                RichCsvPath = $childCsvPath
                CorrectnessPath = $childCorrectnessPath
                LogPath = $childLogPath
                ProductScreenshotPath = [string]$childCorrectness.screenshot
                PlayableScreenshotPath = [string]$childPerformance.playable_tour_screenshot
            })
    }
    $performancePolicy = Join-Path $projectRoot 'scripts/ue/package/release_performance.py'
    if (!$SkipPerformanceBenchmark) {
        Write-ProjectWorldPackagedStage -Name 'Evaluating Kazan Development performance'
        $developmentPerformance = New-ProjectWorldPerformanceAggregate `
            -Children @($developmentChildren) -OperationId $operationId `
            -SourceRevision $sourceRevision -SourceStateSha256 $sourceStateHash `
            -RuntimeProfileSha256 $runtimeProfileHash `
            -ExpectedExecutable $developmentExecutable `
            -ExpectedExecutableSha256 $developmentExecutableHash `
            -ExpectedPackage $finalPackage -ExpectedPackageSha256 $developmentPackageHash `
            -HostLoadWindows @($hostLoadWindows)
        $developmentAggregatePath = Join-Path $developmentRoot 'performance-aggregate.json'
        [IO.File]::WriteAllText(
            $developmentAggregatePath,
            ($developmentPerformance | ConvertTo-Json -Depth 12) + "`n",
            [Text.UTF8Encoding]::new($false))
        if ($DevelopmentPreviewRoot -and $developmentPerformance.status -ceq 'rejected') {
            Save-ProjectWorldDevelopmentPreview -ProjectRoot $projectRoot -PreviewRoot $DevelopmentPreviewRoot `
                -PackageRoot $finalPackage -Performance $developmentPerformance -City 'Kazan'
            exit 0
        }
        if ($AcceptInconclusivePerformance) {
            $decision = @(& python $performancePolicy decide --receipt $developmentAggregatePath `
                    --accept-inconclusive-performance)
            Assert-PlayableTour ($LASTEXITCODE -eq 0 -and $decision.Count -eq 1) `
                'Release performance waiver rejected the Development evidence.'
            $developmentDecision = $decision[0] | ConvertFrom-Json
            Assert-PlayableTour ([string]$developmentDecision.status -cin @('accepted', 'inconclusive')) `
                'Release performance decision is unknown.'
        }
        Assert-PlayableTour ($AcceptInconclusivePerformance -or [string]$developmentPerformance.status -ceq 'accepted') `
            ("Development pooled performance rejected: {0}" -f `
                [string]$developmentPerformance.acceptance_reason)
    }
    # The Development payload already contains both configured public maps. Prove Manhattan
    # against these exact bytes before the Shipping candidate replaces them.
    $manhattanEvidence = @(& (Join-Path $PSScriptRoot `
                'run_manhattan_showcase_prototype.ps1') `
            -ExistingDevelopmentPackageRoot $finalPackage `
            -ExpectedPackagePayloadSha256 $developmentPackageHash `
            -ExpectedExecutableSha256 $developmentExecutableHash `
            -ReportPerformanceMiss:([bool]$DevelopmentPreviewRoot) `
            -SkipPerformanceBenchmark:$SkipPerformanceBenchmark `
            -AcceptInconclusivePerformance:$AcceptInconclusivePerformance)
    Assert-PlayableTour ($LASTEXITCODE -eq 0 -and $manhattanEvidence.Count -eq 1 -and
        (Test-Path -LiteralPath $manhattanEvidence[0] -PathType Leaf)) `
        'Manhattan performance did not accept the shared Development package.'
    $manhattanPerformancePath = $manhattanEvidence[0]
    if ($DevelopmentPreviewRoot) {
        $manhattanPerformance = (Get-Content -LiteralPath $manhattanPerformancePath -Raw | ConvertFrom-Json).performance
        if ($manhattanPerformance.status -ceq 'rejected') {
            Save-ProjectWorldDevelopmentPreview -ProjectRoot $projectRoot -PreviewRoot $DevelopmentPreviewRoot `
                -PackageRoot $finalPackage -Performance $manhattanPerformance -City 'Manhattan'
            exit 0
        }
    }
    Remove-PlayableTourPackage -Path $finalPackage

    $shippingRoot = Join-Path $evidenceRoot 'shipping'
    New-Item -ItemType Directory -Path $shippingRoot -Force | Out-Null
    $shippingCorrectnessPath = Join-Path $shippingRoot 'product-route.json'
    $shippingLogPath = Join-Path $shippingRoot 'game.log'
    $script:buildingReferencePath = New-ProjectWorldBuildingReference -ProjectRoot $projectRoot `
        -MapPackage $mapPackage -RuntimeProfileHash $runtimeProfileHash -EvidenceRoot $shippingRoot `
        -RealizationProfile (Join-Path $projectRoot `
            'Plugins/World/ProjectWorldData/Data/Profiles/Realization/kazan_territory_v1.realization.json')
    Assert-PlayableTourSourceState -ExpectedSourceHash $sourceStateHash `
        -ExpectedRuntimeHash $runtimeProfileHash -Stage 'before Shipping packaging'
    Invoke-ProjectReleaseStage -Stage 'Shipping package' -Operation {
        Invoke-PlayableTourPackage -OutputRoot $shippingPackage -Configuration 'Shipping'
    }
    Write-ProjectWorldPackagedStage -Name 'Verifying Shipping package'
    Assert-PlayableTourSourceState -ExpectedSourceHash $sourceStateHash `
        -ExpectedRuntimeHash $runtimeProfileHash -Stage 'after Shipping packaging'
    Move-PlayableTourPackage -Source $shippingPackage -Destination $finalPackage
    $shippingExecutable = Get-PlayableTourExecutable -PackageRoot $finalPackage
    $shippingExitCode = Invoke-PlayableTourGame `
        -Executable $shippingExecutable -Configuration 'Shipping' `
        -RunOperationId $operationId `
        -CorrectnessPath $shippingCorrectnessPath -LogPath $shippingLogPath
    Assert-PlayableTour ($shippingExitCode -eq 0) `
        "Shipping playable-tour process exited abnormally with code $shippingExitCode."
    # Launcher-engine Shipping has no logging support; exit status and the authenticated
    # same-process product receipt are its terminal evidence.
    if (Test-Path -LiteralPath $shippingLogPath -PathType Leaf) {
        Assert-PlayableTourNormalExit -LogPath $shippingLogPath -Configuration 'Shipping'
    }
    Assert-PlayableTourSourceState -ExpectedSourceHash $sourceStateHash `
        -ExpectedRuntimeHash $runtimeProfileHash -Stage 'after Shipping execution'
    $shippingCorrectness = Read-PlayableTourCorrectness `
        -Path $shippingCorrectnessPath -Configuration 'Shipping' `
        -ExpectedOperationId $operationId
    $shippingWaterResultPath = Join-Path $shippingRoot 'water-proof.json'
    $shippingWaterReferencePath = Join-Path $shippingRoot 'water.png'
    $shippingWaterRepeatPath = Join-Path $shippingRoot 'water.control.png'
    $shippingWaterProductPath = Join-Path $shippingRoot 'water-product.png'
    $shippingWaterTemporalPath = Join-Path $shippingRoot 'water-temporal.json'
    Write-ProjectWorldPackagedStage -Name 'Kazan Shipping water validation'
    $shippingWaterExitCode = Invoke-ShippingWaterProof `
        -Executable $shippingExecutable -ResultPath $shippingWaterResultPath `
        -ReferencePath $shippingWaterReferencePath -RepeatPath $shippingWaterRepeatPath `
        -ProductPath $shippingWaterProductPath
    Assert-PlayableTour ($shippingWaterExitCode -eq 0) `
        "Shipping Water proof exited abnormally with code $shippingWaterExitCode."
    $shippingWater = Read-ShippingWaterProof -Path $shippingWaterResultPath
    & $waterVerifier -ReferencePath $shippingWaterReferencePath `
        -RepeatPath $shippingWaterRepeatPath -ReceiptPath $shippingWaterTemporalPath
    Assert-PlayableTour ($LASTEXITCODE -eq 0) 'Shipping Water temporal verification failed.'
    $shippingWaterTemporal = Get-Content -LiteralPath $shippingWaterTemporalPath -Raw | ConvertFrom-Json
    Assert-PlayableTour ([string]$shippingWaterTemporal.status -ceq 'accepted') `
        'Shipping Water temporal receipt was not accepted.'
    Assert-PlayableTourSourceState -ExpectedSourceHash $sourceStateHash `
        -ExpectedRuntimeHash $runtimeProfileHash -Stage 'after Shipping Water proof'
    $shippingPackageHash = Get-ProjectWorldPackagePayloadDigest -Path $finalPackage
    $shippingExecutableHash = (Get-FileHash -LiteralPath $shippingExecutable `
        -Algorithm SHA256).Hash.ToLowerInvariant()
    Write-ProjectWorldPackagedStage -Name 'Preparing Manhattan Shipping validation'
    $manhattanShippingEvidence = @(& (Join-Path $PSScriptRoot 'run_manhattan_showcase_prototype.ps1') `
        -ExistingShippingPackageRoot $finalPackage -ExpectedPackagePayloadSha256 $shippingPackageHash `
        -ExpectedExecutableSha256 $shippingExecutableHash -GameTimeoutSeconds $GameTimeoutSeconds)
    Assert-PlayableTour ($LASTEXITCODE -eq 0 -and $manhattanShippingEvidence.Count -eq 1 -and
        (Test-Path -LiteralPath $manhattanShippingEvidence[0] -PathType Leaf)) `
        'Manhattan gameplay/Water did not accept the final shared Shipping package.'

    $artifactPaths = [ordered]@{
        manhattan_shipping_proof = $manhattanShippingEvidence[0]
        shipping_correctness = $shippingCorrectnessPath
        shipping_building_reference = $script:buildingReferencePath
        shipping_product_screenshot = [string]$shippingCorrectness.screenshot
        shipping_water_proof = $shippingWaterResultPath
        shipping_water_viewpoint_authority = $waterAuthorityPath
        shipping_water_reference = [string]$shippingWater.reference_screenshot
        shipping_water_repeat = [string]$shippingWater.repeat_screenshot
        shipping_water_product = [string]$shippingWater.final_color_screenshot
        shipping_water_temporal = $shippingWaterTemporalPath
    }
    if ($SkipPerformanceBenchmark) { $artifactPaths.manhattan_development_correctness = $manhattanPerformancePath }
    else {
        $artifactPaths.development_performance_aggregate = $developmentAggregatePath
        $artifactPaths.manhattan_development_performance = $manhattanPerformancePath
    }
    for ($developmentIndex = 0; $developmentIndex -lt $developmentChildren.Count; ++$developmentIndex) {
        $child = $developmentChildren[$developmentIndex]
        $prefix = "development_run_{0:D2}" -f ($developmentIndex + 1)
        $artifactPaths["${prefix}_correctness"] = [string]$child.CorrectnessPath
        $artifactPaths["${prefix}_log"] = [string]$child.LogPath
        $artifactPaths["${prefix}_product_screenshot"] = [string]$child.ProductScreenshotPath
        if (!$SkipPerformanceBenchmark) {
            $artifactPaths["${prefix}_performance"] = [string]$child.ReceiptPath
            $artifactPaths["${prefix}_samples"] = [string]$child.SamplePath
            $artifactPaths["${prefix}_csv"] = [string]$child.RichCsvPath
            $artifactPaths["${prefix}_playable_screenshot"] = [string]$child.PlayableScreenshotPath
        }
    }
    if (Test-Path -LiteralPath $shippingLogPath -PathType Leaf) {
        $artifactPaths['shipping_log'] = $shippingLogPath
    }
    $artifactHashes = [ordered]@{}
    foreach ($entry in $artifactPaths.GetEnumerator()) {
        Assert-PlayableTour (Test-Path -LiteralPath $entry.Value -PathType Leaf) `
            "Composite artifact is missing: $($entry.Key)"
        $artifactHashes[$entry.Key] = (Get-FileHash -LiteralPath $entry.Value `
            -Algorithm SHA256).Hash.ToLowerInvariant()
    }

    Assert-PlayableTourSourceState -ExpectedSourceHash $sourceStateHash `
        -ExpectedRuntimeHash $runtimeProfileHash -Stage 'before composite publication'
    $composite = [ordered]@{
        schema_version = 1
        status = if (!$SkipPerformanceBenchmark -and $AcceptInconclusivePerformance -and
            ($developmentDecision.status -ceq 'inconclusive' -or
             (Get-Content -LiteralPath $manhattanPerformancePath -Raw | ConvertFrom-Json).status -ceq
                'accepted_with_performance_waiver')) { 'accepted_with_performance_waiver' } else { 'accepted' }
        operation_id = $operationId
        revision = $sourceRevision
        source_state_sha256 = $sourceStateHash
        map_package = $mapPackage
        runtime_profile = 'kazan_territory_512_1536_v1'
        runtime_profile_sha256 = $runtimeProfileHash
        engine_route = 'launcher_installed'
        machine_profile_id = 'rtx4070_primary'
        development_exit_codes = @($developmentExitCodes)
        development_executable_sha256 = $developmentExecutableHash
        development_package_sha256 = $developmentPackageHash
        development_package_digest_scope = 'payload_excluding_runtime_state'
        shipping_exit_code = $shippingExitCode
        shipping_water_exit_code = $shippingWaterExitCode
        shipping_executable_sha256 = $shippingExecutableHash
        shipping_package_sha256 = $shippingPackageHash
        shipping_package_digest_scope = 'payload_excluding_runtime_state'
        package_digest_excluded_runtime_state = @(
            'Windows/Alis/LocalAppData',
            'Windows/Alis/Saved',
            'Windows/Engine/Saved'
        )
        shipping_water_target_xy_error_cm = [double]$shippingWater.target_xy_error_cm
        shipping_water_target_cell_id = [string]$waterAuthority.target_cell_id
        shipping_water_feature_id = [string]$waterAuthority.feature_id
        shipping_water_final_color_capture_source = [string]$shippingWater.final_color_capture_source
        shipping_water_final_color_camera_location_cm = @($shippingWater.final_color_camera_location_cm)
        shipping_water_final_color_camera_rotation_deg = @($shippingWater.final_color_camera_rotation_deg)
        shipping_water_final_color_field_of_view_degrees = `
            [double]$shippingWater.final_color_field_of_view_degrees
        shipping_water_blue_pixel_union = [Int64]$shippingWaterTemporal.metrics.blue_pixel_union
        shipping_water_blue_classification_flip_ratio = `
            [double]$shippingWaterTemporal.metrics.blue_classification_flip_ratio
        shipping_water_mean_blue_channel_delta = `
            [double]$shippingWaterTemporal.metrics.mean_blue_channel_delta
        artifacts = $artifactPaths
        artifact_sha256 = $artifactHashes
        cleanup_result = 'pending'
        final_package = $finalPackage
        previous_package = if (Test-Path -LiteralPath $previousFinalPackage) {
            $previousFinalPackage
        } else { $null }
    }
    if ($SkipPerformanceBenchmark) { $composite.development_performance = 'off' }
    else {
        foreach ($metric in 'frame_p95_ms', 'frame_p99_ms', 'game_p95_ms', 'render_p95_ms', 'gpu_p95_ms',
            'peak_process_physical_bytes', 'peak_gpu_local_bytes', 'streaming_failures') {
            $composite[$metric] = $developmentPerformance.$metric
        }
    }

    Write-ProjectWorldPackagedStage -Name 'Verifying Shipping evidence for both cities'
    $shippingReviewInput = Join-Path $workRoot 'shipping-review-input.json'
    [IO.File]::WriteAllText($shippingReviewInput, ($composite | ConvertTo-Json -Depth 14))
    & python (Join-Path $projectRoot 'scripts/ue/package/release_shipping.py') `
        --receipt $shippingReviewInput --source-root $projectRoot | Out-Null
    Assert-PlayableTour ($LASTEXITCODE -eq 0) 'Both-city Shipping artifact authentication failed.'
    if ($AcceptInconclusivePerformance -or $SkipPerformanceBenchmark) {
        $reviewInput = Join-Path $workRoot 'performance-review-input.json'
        [IO.File]::WriteAllText($reviewInput, ($composite | ConvertTo-Json -Depth 12))
        $review = @(& python $performancePolicy compose --receipt $reviewInput `
                --source-root $projectRoot --accept-inconclusive-performance)
        Assert-PlayableTour ($LASTEXITCODE -eq 0 -and $review.Count -eq 1) `
            'Release performance review did not authenticate both cities.'
        $composite.performance_review = $review[0] | ConvertFrom-Json
    }
    $resolvedFinalPackage = [IO.Path]::GetFullPath($finalPackage)
    $resolvedFinalRoot = [IO.Path]::GetFullPath(
        (Join-Path $projectRoot 'Saved\PackageRelease\KazanPlayableTour')).TrimEnd('\', '/')
    Assert-PlayableTour ($resolvedFinalPackage.StartsWith(
            $resolvedFinalRoot + [IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase)) `
        'Final package destination escaped the playable-tour Saved root.'
    $composite.cleanup_result = 'owner_tmp_cleaned'
    $compositePath = Join-Path $evidenceRoot 'composite.json'
    $compositeJson = $composite | ConvertTo-Json -Depth 12
    [IO.File]::WriteAllText(
        $compositePath,
        $compositeJson + "`n",
        [Text.UTF8Encoding]::new($false))
    $accepted = $true
    Write-Host "[ProjectWorldPlayableTour] Decision $($composite.status): $compositePath"
    Write-Host "[ProjectWorldPlayableTour] Final package: $finalPackage" -ForegroundColor Green
}
finally {
    if (-not $accepted) {
        Remove-PlayableTourPackage -Path $finalPackage
        if (Test-Path -LiteralPath $previousFinalPackage) {
            Move-PlayableTourPackage -Source $previousFinalPackage -Destination $finalPackage
        }
    }
    Remove-PlayableTourWorkspace -Path $workRoot
    Remove-PlayableTourWorkspace -Path $runtimeRoot
}

if (-not $accepted) {
    exit 1
}
