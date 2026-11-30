# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.
#Requires -Version 5.1

[CmdletBinding()]
param([Parameter(Mandatory = $true)][string]$CompileResult)
$ErrorActionPreference='Stop'
$world = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$project = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $world))
$run = Join-Path $project ("tmp/world/actor-placement/acceptance/" + [Guid]::NewGuid().ToString('N'))
. "$world/generated_content_transaction.ps1"
. "$world/generated_manifest.ps1"
$paths=Resolve-ProjectWorldDataRoots $project ProjectWorldTestData
$map='/ProjectWorldTestData/Generated/Twin/L_ProjectWorldTerritoryTwin'
$mapScope=Get-ProjectWorldMapScopeId $map $paths.GeneratedPackageRoot
$placementScope=Get-ProjectWorldActorPlacementScopeId $mapScope
$authority=Join-Path $run 'authority'
$profiles=Join-Path $run 'profiles'
$evidence=Join-Path $run 'evidence'
$owner=Join-Path $project 'Plugins/World/ProjectWorldTestData/Data'
$geometry=Join-Path $owner 'Profiles/Realization/synthetic_territory_twin.realization.json'
$profile=Join-Path $profiles 'placement.json'
$profileDocument=[ordered]@{
    '$schema'='../../../../../../Plugins/World/ProjectWorld/Data/Schemas/project_world_actor_placement.schema.json'
    schema_version=1
    map_package=$map
    placements=@(
        @{id='ambient'; level_package='/ProjectWorldTestData/Authored/Fixtures/L_ProjectWorldMarker'},
        @{id='secondary'; level_package='/ProjectWorldTestData/Authored/Fixtures/L_ProjectWorldMarker'; position_cm=@(1200,0,0)}
    )
}
function Run-Wrapper([string]$Name,[string[]]$Extra,[switch]$Fail) {
    $out=Join-Path $evidence "$Name.json"
    $parameters=@('-NoProfile','-ExecutionPolicy','Bypass','-File',"$world/realize_canonical_world.ps1",
        '-Map',$map,'-ManifestRoot',$authority,'-EvidencePath',$out,'-NonInteractive')+$Extra
    $preference = $ErrorActionPreference
    try {
        $ErrorActionPreference = 'Continue'
        & (Get-Process -Id $PID).Path @parameters *> "$out.wrapper.log"
        $code = $LASTEXITCODE
    }
    finally { $ErrorActionPreference = $preference }
    if (($code -ne 0) -ne [bool]$Fail) {
        Get-Content "$out.wrapper.log" -Tail 35
        throw "Unexpected exit for $Name ($code)"
    }
    if(-not $Fail){return Get-Content -LiteralPath $out -Raw | ConvertFrom-Json}
}
function Check([bool]$Condition,[string]$Message) { if(-not $Condition){throw $Message} }
function Get-Scope([string]$Id) { return (Read-ProjectWorldActiveSet $authority $project).Manifests[$Id] }
$shape=Get-Content -LiteralPath $geometry -Raw | ConvertFrom-Json
$layerPaths=@($shape.layers | ForEach-Object {Join-Path $paths.ContentRoot ([string]$_.artifact_root).Substring($paths.MountRoot.Length)})
if(Test-Path $authority){throw "Acceptance directory is occupied: $authority"}
New-Item -ItemType Directory -Force -Path $profiles,$evidence | Out-Null
$lock=Enter-ProjectWorldContentLock $project
$priorDelegation=Enable-ProjectGeneratedContentLockDelegation -Lock $lock
$records=@()
try {
    $records=@(New-ProjectWorldGeneratedSnapshot $paths.ContentRoot $map $paths.GeneratedPackageRoot "$run/outer-snapshot" $layerPaths)
    $baselineArgs=@('-CompileResult',$CompileResult,'-Mode','Apply','-EnrollManifests',
        '-PresentationProfile',"$owner/Presentation/synthetic_representative_v1.json",
        '-AuthoredOverlayProfile',"$owner/Authored/synthetic_territory_twin_v1.json",
        '-RuntimeProfile',"$owner/Runtime/synthetic_territory_twin_v1.json",
        '-RealizationProfile',$geometry,'-MaxRoads','0','-MaxBuildings','0')
    $r=Run-Wrapper '01-baseline' $baselineArgs
    Check ($r.status -ceq 'accepted') 'Baseline failed'
    $baseline=Read-ProjectWorldActiveSet $authority $project
    $baselineRecords=@($baseline.Record.scopes | ForEach-Object { "$($_.scope_id):$($_.manifest_sha256)" })
    Write-ProjectWorldJson $profileDocument $profile
    $placement=@('-ActorPlacementOnly','-Mode','Apply','-ActorPlacementProfile',$profile)
    $r=Run-Wrapper '02-placement-apply' ($placement + '-EnrollManifests')
    Check ($r.anchor_packages.Count -eq 2 -and $r.saved_anchors -eq 2) 'Initial placement did not save two anchors'
    $enrolled=Read-ProjectWorldActiveSet $authority $project
    $carried=@($enrolled.Record.scopes | Where-Object {$_.scope_id -ne $placementScope} | ForEach-Object { "$($_.scope_id):$($_.manifest_sha256)" })
    Check (($carried -join '.') -ceq ($baselineRecords -join '.')) 'An existing manifest changed'
    foreach($old in $baseline.Manifests.Values) { foreach($record in @($old.artifacts)){ Check ((Get-ProjectWorldFileSha256 (Join-Path $project $record.path)) -ceq $record.digest) "Protected file changed: $($record.path)" } }
    $r=Run-Wrapper '03-placement-noop' $placement
    Check ($r.saved_anchors -eq 0 -and (Read-ProjectWorldActiveSet $authority $project).Sha256 -ceq $enrolled.Sha256) 'Replay changed placements'
    $r=Run-Wrapper '04-native-validate' @('-ActorPlacementOnly','-Mode','Validate','-ActorPlacementProfile',$profile)
    Check ($r.saved_anchors -eq 0 -and $r.anchor_packages.Count -eq 2) 'Saved validation refused'
    $r=Run-Wrapper '04a-geometry-replay' $baselineArgs
    Check ($r.status -ceq 'accepted') 'Geometry replay refused the independent placements'
    Check ((Read-ProjectWorldActiveSet $authority $project).Sha256 -ceq $enrolled.Sha256) 'Geometry replay changed accepted authority'
    foreach($record in @($enrolled.Manifests[$placementScope].artifacts)){
        Check ((Get-ProjectWorldFileSha256 (Join-Path $project $record.path)) -ceq $record.digest) 'Geometry replay changed a placement anchor'
    }
    $anchors = @($enrolled.Manifests[$placementScope].artifacts | ForEach-Object { Join-Path $project $_.path })
    $anchorBytes = [IO.File]::ReadAllBytes($anchors[0])
    try {
        Remove-Item -LiteralPath $anchors[0]
        Run-Wrapper '04a-missing-anchor' $baselineArgs -Fail
        $refusal = Get-Content "$evidence/04a-missing-anchor.json.wrapper.log" -Raw
        Check ($refusal -match 'accepted artifact missing for scope' -and $refusal -match [regex]::Escape($placementScope)) 'Geometry Apply did not refuse missing placement authority'
        Check (-not (Test-Path "$evidence/04a-missing-anchor.json")) 'Missing anchor reached native generation'
        [IO.File]::WriteAllBytes($anchors[0], [byte[]](1, 2, 3))
        Run-Wrapper '04a-drifted-anchor' $baselineArgs -Fail
        Check ((Get-Content "$evidence/04a-drifted-anchor.json.wrapper.log" -Raw) -match 'artifact drifted in scope') 'Geometry Apply did not refuse drifted placement bytes'
        Check ((Read-ProjectWorldActiveSet $authority $project).Sha256 -ceq $enrolled.Sha256) 'Drift refusal changed authority'
    }
    finally {
        [IO.File]::WriteAllBytes($anchors[0], $anchorBytes)
    }
    Run-Wrapper '04b-missing-profile' @('-ActorPlacementOnly','-Mode','Apply') -Fail
    Check ((Get-Content "$evidence/04b-missing-profile.json.wrapper.log" -Raw) -match 'An enrolled actor placement scope requires') 'Enrolled scope accepted an absent profile'
    $profileDocument.placements[0].id=$true
    Write-ProjectWorldJson $profileDocument $profile
    Run-Wrapper '04c-invalid-id' $placement -Fail
    Check ((Get-Content "$evidence/04c-invalid-id.json.wrapper.log" -Raw) -match 'Invalid or duplicate actor placement') 'Boolean placement ID was not refused'
    Check ((Read-ProjectWorldActiveSet $authority $project).Sha256 -ceq $enrolled.Sha256) 'Refusal changed active set'
    $profileDocument.placements[0].id='ambient'
    $profileDocument.placements[0].position_cm=@(100,200,0)
    Write-ProjectWorldJson $profileDocument $profile
    Run-Wrapper '05-injected-rollback' ($placement + '-TestFailAfterSelfSavedActor') -Fail
    Check ((Get-Content "$evidence/05-injected-rollback.json.wrapper.log" -Raw) -match 'Injected failure after saving') 'Invalid failure injection'
    Check ((Read-ProjectWorldActiveSet $authority $project).Sha256 -ceq $enrolled.Sha256) 'Rollback changed active set'
    foreach($record in @($enrolled.Manifests[$placementScope].artifacts)){Check ((Get-ProjectWorldFileSha256 (Join-Path $project $record.path)) -ceq $record.digest) 'Rollback changed anchor'}
    $r=Run-Wrapper '06-one-change' $placement
    Check ($r.saved_anchors -eq 1 -and $r.anchor_packages.Count -eq 2) 'Edit rewrote a neighboring anchor'
    $beforeReconstruction = Read-ProjectWorldActiveSet $authority $project
    $placedScope = $beforeReconstruction.Manifests[$placementScope]
    foreach ($scope in $beforeReconstruction.Manifests.Values) {
        if ($scope.scope_id -like 'presentation_*') { continue }
        foreach ($record in $scope.artifacts) {
            $path = Assert-ProjectWorldOwnedPath $paths.ContentRoot (Join-Path $project $record.path)
            Remove-Item -LiteralPath $path
        }
    }
    $reconstructArgs = @($baselineArgs | Where-Object { $_ -ne '-EnrollManifests' }) + '-Reconstruct'
    $r=Run-Wrapper '06a-reconstruct-geometry' $reconstructArgs
    Check ($r.status -ceq 'accepted' -and @($anchors | Where-Object { Test-Path -LiteralPath $_ }).Count -eq 0) 'Geometry reconstruction must leave placement to its owner'
    $geometryEvidence = Get-Content "$evidence/06a-reconstruct-geometry.json.manifests.json" -Raw | ConvertFrom-Json
    Check ($geometryEvidence.pending_actor_placement_scope -ceq $placementScope) 'Reconstruction must report the unresolved placement scope'
    $r=Run-Wrapper '06b-reconstruct-placements' ($placement + '-Reconstruct')
    $expectedPackages = @($placedScope.artifacts.path -replace '^.+?/Content/', $paths.MountRoot -replace '\.uasset$', '' | Sort-Object)
    Check ($r.saved_anchors -eq 2 -and (@($r.anchor_packages | Sort-Object) -join ',') -ceq ($expectedPackages -join ',')) 'Reconstruction did not restore both placement identities'
    $r=Run-Wrapper '06c-validate-restored-placements' @('-ActorPlacementOnly','-Mode','Validate','-ActorPlacementProfile',$profile)
    Check ($r.anchor_packages.Count -eq 2) 'Reconstructed placements do not validate'
    $auditRoots = @(Get-ProjectWorldGeneratedPaths $paths.ContentRoot $map $paths.GeneratedPackageRoot) + $layerPaths
    & "$world/audit_generated_authority.ps1" -WorldDataPlugin ProjectWorldTestData -ManifestRoot $authority `
        -GeneratedRoots $auditRoots -EvidencePath "$evidence/06d-restored-authority.json"
    Check ($LASTEXITCODE -eq 0) 'Reconstructed map and placements failed the authority audit'
    $profileDocument.placements=@()
    Write-ProjectWorldJson $profileDocument $profile
    $r=Run-Wrapper '07-empty' $placement
    Check ($r.anchor_packages.Count -eq 0 -and $r.removed_anchors -eq 2 -and @( (Get-Scope $placementScope).artifacts ).Count -eq 0) 'Removal did not retain empty actor placement scope'
    $r=Run-Wrapper '08-empty-noop' $placement
    Check ($r.saved_anchors -eq 0 -and $r.removed_anchors -eq 0) 'Empty replay mutated'
    $retired = Run-Wrapper '09-delete-city' @('-CompileResult',$CompileResult,'-Mode','Delete')
    Check ($retired.status -ceq 'accepted') 'Native delete refused'
    $afterDelete=Read-ProjectWorldActiveSet $authority $project
    Check (-not $afterDelete.Manifests.Contains($placementScope)) 'City Delete retained an actor placement owner'
    Write-Output "Native actor placement lifecycle PASS. Evidence: $evidence"

}
finally {
    if($records.Count){
        Restore-ProjectWorldGeneratedSnapshot $paths.ContentRoot $map $paths.GeneratedPackageRoot $records
    }
    Disable-ProjectGeneratedContentLockDelegation -Prior $priorDelegation
    $lock.Dispose()
}

