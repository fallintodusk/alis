# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.

Set-StrictMode -Version Latest

function Assert-ProjectWorldActorPlacementArguments {
    param([System.Collections.IDictionary]$Arguments, [string]$MapPackage)
    foreach ($key in @('CompileResult', 'MaterialReferencesOnly', 'CanonicalRefinementSelection', 'ExecuteLayer',
        'DirtyUnit', 'PresentationProfile', 'PriorPresentationProfile', 'AuthoredOverlayProfile',
        'RuntimeProfile', 'RealizationProfile', 'TransientRealizationProfileRoot', 'MaxRoads', 'MaxBuildings',
        'RestoringCanonicalBaseOperationId', 'TestRejectAcceptedChild', 'TestTwinComparison')) {
        if ($Arguments.Keys -contains $key) { throw "-$key is a geometry input. Use the actor placement profile." }
    }
    if ($Arguments.Keys -contains 'WorldDataPlugin' -and
        -not $MapPackage.StartsWith("/$($Arguments['WorldDataPlugin'])/Generated/", [StringComparison]::Ordinal)) {
        throw 'Actor placement map is outside the explicitly selected World Data plugin.'
    }
}

function Resolve-ProjectWorldActorPlacementProfile {
    param([string]$ProjectRoot, [object]$Roots, [string]$MapPackage, [string]$ProfilePath)

    $placementRoot = Join-Path $Roots.DataRoot 'ActorPlacement'
    if (-not $MapPackage.StartsWith($Roots.GeneratedPackageRoot, [StringComparison]::Ordinal)) {
        throw "Placement map is outside its generated world-data root: $MapPackage"
    }
    $relative = $MapPackage.Substring($Roots.GeneratedPackageRoot.Length)
    $profile = if ($ProfilePath) { [IO.Path]::GetFullPath($ProfilePath) } else {
        [IO.Path]::GetFullPath((Join-Path $placementRoot "$relative.json"))
    }
    $prefix = [IO.Path]::GetFullPath($placementRoot).TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
    $scratch = [IO.Path]::GetFullPath((Join-Path $ProjectRoot 'tmp/world')).TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
    if ([IO.Path]::GetExtension($profile) -ine '.json' -or
        (-not $profile.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase) -and
         (-not $ProfilePath -or -not $profile.StartsWith($scratch, [StringComparison]::OrdinalIgnoreCase)))) {
        throw "Actor placement profile must be a JSON file under the World Data placement root or tmp/world: $profile"
    }
    if (Test-Path -LiteralPath $profile -PathType Leaf) { return $profile }
    if ($ProfilePath) { throw "Actor placement profile is missing: $profile" }
    return ''
}

function Invoke-ProjectWorldActorPlacementNative {
    param([string]$EditorCommand, [string]$ProjectRoot, [object]$Roots, [string]$MapPackage,
        [string]$ProfilePath, [string]$ResultPath, [ValidateSet('apply', 'validate')][string]$Mode)

    $directory = Split-Path -Parent $ResultPath
    New-Item -ItemType Directory -Path $directory -Force | Out-Null
    Assert-ProjectWorldEvidenceInputIsolation -ResultPath $ResultPath -CompileResultPath $ProfilePath -InputPaths @() -ProtectedRoots @() -AuxiliaryOutputPaths @()
    if (Test-Path -LiteralPath $ResultPath) { Remove-Item -LiteralPath $ResultPath -Force }
    $hash = Get-ProjectWorldFileSha256 -Path $ProfilePath
    $log = [IO.Path]::ChangeExtension($ResultPath, '.log')
    $arguments = @((Join-Path $ProjectRoot 'Alis.uproject'), '-run=ProjectWorldRealize',
        "-ActorPlacementProfile=$ProfilePath", "-Map=$MapPackage", "-Mode=$Mode", "-Result=$ResultPath",
        "-EnablePlugins=$($Roots.PluginName)", "-abslog=$log", '-unattended', '-nop4',
        '-nosplash', '-NoAssetRegistryCache', '-NoSound')
    $arguments += Get-ProjectWorldExecutionEnvelopeArguments -Rendering Disabled
    Assert-ProjectWorldExecutionEnvelope -Rendering Disabled -Arguments $arguments
    $native = Invoke-ProjectWorldNativeRealization $EditorCommand $arguments $ResultPath
    if ($null -ne $native.InvocationFailure) { throw $native.InvocationFailure }
    $receipt = $native.Result
    if ($null -eq $receipt) { throw "Native actor placement wrote no readable receipt. See $log" }
    if ($native.EngineExitCode -ne 0 -or $native.ChildStatus -cne 'accepted') {
        throw "Native actor placement $Mode failed for $MapPackage. $($receipt.detail) See $ResultPath"
    }
    if ([string]$receipt.map_package -cne $MapPackage -or [string]$receipt.actor_placement_profile_sha256 -cne $hash -or
        (Get-ProjectWorldFileSha256 -Path $ProfilePath) -cne $hash) {
        throw 'Native actor placement receipt does not match the selected map and profile.'
    }
    return $receipt
}

function Get-ProjectWorldPlacementAnchorPaths {
    param([object]$Roots, [string]$MapPackage, [object]$Receipt)

    $mount = "/$($Roots.PluginName)/"
    $prefix = "${mount}__ExternalActors__/" + $MapPackage.Substring($mount.Length) + '/'
    $seen = @{}
    foreach ($package in @($Receipt.anchor_packages)) {
        if ($package -isnot [string] -or -not $package.StartsWith($prefix, [StringComparison]::Ordinal) -or
            $package.Substring($prefix.Length) -cnotmatch '^[A-Z0-9]/[A-Z0-9]{2}/[A-Z0-9]+$' -or
            $seen.ContainsKey($package)) {
            throw "Native actor placement receipt contains an invalid or duplicate external actor package: $package"
        }
        $seen[$package] = $true
        $path = Assert-ProjectWorldOwnedPath -ContentRoot $Roots.ContentRoot `
            -Path (Join-Path $Roots.ContentRoot ($package.Substring($mount.Length) + '.uasset'))
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
            throw "Native actor placement receipt references a missing anchor: $path"
        }
        $path
    }
}

function New-ProjectWorldActorPlacementManifestIfChanged {
    param([string]$ProjectRoot, [string]$MapPackage, [string]$MapScopeId, [string]$OperationId,
        [int]$Generation, [object]$Prior, [object]$Receipt, [AllowEmptyCollection()][string[]]$AnchorPaths)

    $scopeId = Get-ProjectWorldActorPlacementScopeId -MapScopeId $MapScopeId
    $fingerprint = Get-ProjectWorldGeneratorFingerprint -ProjectRoot $ProjectRoot -ProducerId 'actor_placement:v1'
    $identity = @{
        map_package = $MapPackage
        compile_result_sha256 = 'none'
        presentation_profile_sha256 = 'none'
        runtime_profile_sha256 = 'none'
        actor_placement_profile_sha256 = [string]$Receipt.actor_placement_profile_sha256
    }
    $candidate = New-ProjectWorldCandidateManifest -ProjectRoot $ProjectRoot -ScopeId $scopeId `
        -Generation $Generation -OwningLayer 'actor_placement' -OperationId $OperationId `
        -InputIdentity $identity -ScopePaths $AnchorPaths -ConsumerReferences @($MapScopeId) `
        -GeneratorFingerprint $fingerprint
    if ($null -eq $Prior -or
        [string]$Prior.input_identity.actor_placement_profile_sha256 -cne $identity.actor_placement_profile_sha256 -or
        -not (Test-ProjectWorldManifestUnchanged -PriorManifest $Prior -CandidateManifest $candidate -GeneratorFingerprint $fingerprint)) {
        return $candidate
    }
}

function Remove-ProjectWorldPriorPlacementAnchors {
    param([string]$ProjectRoot, [object]$Roots, [string]$MapPackage, [object]$Prior,
        [AllowEmptyCollection()][string[]]$AnchorPaths)

    if ($null -eq $Prior) { return }
    $mount = "/$($Roots.PluginName)/"
    $prefix = [IO.Path]::GetFullPath((Join-Path $Roots.ContentRoot ('__ExternalActors__/' + $MapPackage.Substring($mount.Length)))) +
        [IO.Path]::DirectorySeparatorChar
    foreach ($artifact in @($Prior.artifacts)) {
        $path = Assert-ProjectWorldOwnedPath -ContentRoot $Roots.ContentRoot -Path (Join-Path $ProjectRoot $artifact.path)
        if (-not $path.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase) -or [IO.Path]::GetExtension($path) -ine '.uasset') {
            throw "Actor placement manifest owns an artifact outside its map's external actors: $path"
        }
        if ($path -notin $AnchorPaths -and (Test-Path -LiteralPath $path -PathType Leaf)) {
            Remove-Item -LiteralPath $path -Force
        }
    }
}

function Invoke-ProjectWorldActorPlacementDelta {
    param([string]$EditorCommand, [string]$ProjectRoot, [object]$Roots, [string]$MapPackage,
        [string]$ProfilePath, [string]$ResultPath, [object]$Prior,
        [switch]$TestFailAfterSave, [ref]$NativeAccepted)

    $old = @(if ($null -ne $Prior) { $Prior.artifacts | ForEach-Object { $_.path } })
    $paths = @(Get-ProjectWorldGeneratedPaths -ContentRoot $Roots.ContentRoot `
        -MapPackage $MapPackage -GeneratedPackageRoot $Roots.GeneratedPackageRoot)
    $before = @(Get-ProjectWorldScopeArtifactRecords -ProjectRoot $ProjectRoot -ScopePaths $paths |
        Where-Object { $_.path -notin $old })
    $receipt = Invoke-ProjectWorldActorPlacementNative $EditorCommand $ProjectRoot $Roots $MapPackage $ProfilePath $ResultPath 'apply'
    if ($null -ne $NativeAccepted) { $NativeAccepted.Value = $true }
    if ($TestFailAfterSave -and [int]$receipt.saved_anchors -gt 0) { throw 'Injected failure after saving a placement anchor.' }
    $anchors = @(Get-ProjectWorldPlacementAnchorPaths $Roots $MapPackage $receipt)
    $records = @(Get-ProjectWorldScopeArtifactRecords -ProjectRoot $ProjectRoot -ScopePaths $anchors)
    $current = @($records | ForEach-Object { $_.path })
    if (@($before | Where-Object { $_.path -in $current }).Count) {
        throw 'Actor placement writer claimed an already owned map artifact.'
    }
    Remove-ProjectWorldPriorPlacementAnchors $ProjectRoot $Roots $MapPackage $Prior $anchors
    $afterPaths = @(Get-ProjectWorldGeneratedPaths -ContentRoot $Roots.ContentRoot `
        -MapPackage $MapPackage -GeneratedPackageRoot $Roots.GeneratedPackageRoot)
    $protected = @(Get-ProjectWorldScopeArtifactRecords -ProjectRoot $ProjectRoot -ScopePaths $afterPaths |
        Where-Object { $_.path -notin $current })
    if ((ConvertTo-Json -InputObject $before -Depth 5 -Compress) -cne
        (ConvertTo-Json -InputObject $protected -Depth 5 -Compress)) {
        throw 'Actor placement writer changed the protected map census.'
    }
    return [pscustomobject]@{ Receipt = $receipt; Paths = $anchors; Records = $records }
}

function Invoke-ProjectWorldActorPlacementOnly {
    param([string]$ProjectRoot, [string]$EditorCommand, [string]$MapPackage,
        [string]$Mode, [string]$ManifestRoot, [string]$ProfilePath, [string]$EvidencePath,
        [switch]$EnrollManifests, [switch]$DurableEnrollmentAuthorized, [switch]$NonInteractive,
        [switch]$Reconstruct, [switch]$TestFailAfterSave)

    if ($Mode -notin @('apply', 'validate') -or $MapPackage -cnotmatch '^/([A-Za-z][A-Za-z0-9_]*)/Generated/[A-Za-z0-9_/]+$') {
        throw 'Actor placement realization requires Apply or Validate and an explicit generated -Map.'
    }
    $roots = Resolve-ProjectWorldDataRoots -ProjectRoot $ProjectRoot -PluginName $Matches[1]
    $mapScope = Get-ProjectWorldMapScopeId -MapPackage $MapPackage -GeneratedPackageRoot $roots.GeneratedPackageRoot
    $scope = Get-ProjectWorldActorPlacementScopeId -MapScopeId $mapScope
    $profile = Resolve-ProjectWorldActorPlacementProfile -ProjectRoot $ProjectRoot -Roots $roots -MapPackage $MapPackage -ProfilePath $ProfilePath
    $manifestRoot = if ($ManifestRoot) { [IO.Path]::GetFullPath($ManifestRoot) } else { $roots.ManifestRoot }
    $durable = $manifestRoot.TrimEnd('\', '/') -ieq $roots.ManifestRoot.TrimEnd('\', '/')
    if ($durable -and $ProfilePath) {
        throw 'Durable actor placement uses the map-keyed profile from World Data.'
    }
    if ($Reconstruct -and ($Mode -ne 'apply' -or $EnrollManifests)) {
        throw 'Actor placement reconstruction requires Apply against an enrolled actor placement scope.'
    }
    if ($durable -and $TestFailAfterSave) { throw 'Actor placement failure injection requires transient authority.' }
    Assert-ProjectWorldProductionEnrollmentAllowed -EnrollManifests:$EnrollManifests -NonInteractive:$NonInteractive `
        -DurableEnrollmentAuthorized:$DurableEnrollmentAuthorized -WorldDataPlugin $roots.PluginName -TargetsDurableAuthority:$durable
    $id = [Guid]::NewGuid().ToString('N')
    $resultPath = if ($EvidencePath) { [IO.Path]::GetFullPath($EvidencePath) } else {
        Join-Path $ProjectRoot "tmp/world/actor-placement/$id/placement.json"
    }
    $scratch = [IO.Path]::GetFullPath((Join-Path $ProjectRoot 'tmp/world')) + [IO.Path]::DirectorySeparatorChar
    if (-not $resultPath.StartsWith($scratch, [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Actor placement receipts must be under tmp/world.'
    }
    if ($profile) {
        Assert-ProjectWorldEvidenceInputIsolation -ResultPath $resultPath -CompileResultPath $profile `
            -InputPaths @() -ProtectedRoots @($manifestRoot, (Join-Path $ProjectRoot 'tmp/world/inputs')) -AuxiliaryOutputPaths @()
    }
    $contentLock = Enter-ProjectWorldContentLock -ProjectRoot $ProjectRoot
    $authorityLock = $null
    try {
        $authorityLock = Enter-ProjectWorldAuthorityLock -ManifestRoot $manifestRoot
        if ($null -ne (Read-ProjectWorldTransactionJournal -ManifestRoot $manifestRoot)) {
            throw 'Interrupted World transaction. Run recover_generated_transaction.ps1.'
        }
        $active = Read-ProjectWorldActiveSet -ManifestRoot $manifestRoot -ProjectRoot $ProjectRoot
        if ($null -eq $active -or -not $active.Manifests.Contains($mapScope) -or
            [string]$active.Manifests[$mapScope].input_identity.map_package -cne $MapPackage) {
            throw 'Actor placement realization requires an accepted map under the selected authority.'
        }
        $prior = if ($active.Manifests.Contains($scope)) { $active.Manifests[$scope] } else { $null }
        if (-not $profile) {
            if ($null -ne $prior) { throw 'An enrolled actor placement scope requires its profile. Use an explicit empty placements array to remove its anchors.' }
            return
        }
        if ($Mode -eq 'apply' -and $null -eq $prior -and -not $EnrollManifests) {
            throw "Scope '$scope' needs enrollment via -EnrollManifests."
        }
        $paths = @(Get-ProjectWorldGeneratedPaths -ContentRoot $roots.ContentRoot `
            -MapPackage $MapPackage -GeneratedPackageRoot $roots.GeneratedPackageRoot)
        Test-ProjectWorldScopeDrift -ProjectRoot $ProjectRoot -ActiveSet $active -ScopePathsById @{ $mapScope = $paths }
        $oldRecords = @(if ($null -ne $prior) { $prior.artifacts })
        $oldPaths = @($oldRecords | ForEach-Object { Join-Path $ProjectRoot $_.path })
        if ($Reconstruct) {
            if ($null -eq $prior -or (Get-ProjectWorldFileSha256 -Path $profile) -cne [string]$prior.input_identity.actor_placement_profile_sha256) {
                throw 'Actor placement reconstruction requires its accepted placement profile.'
            }
            Test-ProjectWorldReconstructionScopeState -ProjectRoot $ProjectRoot -ActiveSet $active -ScopePathsById @{ $scope = $oldPaths }
        }
        elseif ($null -ne $prior) {
            Test-ProjectWorldScopeDrift -ProjectRoot $ProjectRoot -ActiveSet $active -ScopePathsById @{ $scope = $oldPaths }
        }
        if ($Mode -eq 'validate') {
            $receipt = Invoke-ProjectWorldActorPlacementNative $EditorCommand $ProjectRoot $roots $MapPackage $profile $resultPath $Mode
            $anchors = @(Get-ProjectWorldPlacementAnchorPaths $roots $MapPackage $receipt)
            if ($null -eq $prior -or $null -ne (New-ProjectWorldActorPlacementManifestIfChanged $ProjectRoot $MapPackage $mapScope $id `
                ([int]$prior.generation + 1) $prior $receipt $anchors)) {
                throw 'Saved placements do not match their accepted authority.'
            }
            return $receipt
        }
        Confirm-ProjectWorldMutation -Operation 'actor placement apply' -MapPackage $MapPackage `
            -ParticipatingScopes @{ $scope = $oldPaths } -ActiveSet $active `
            -AuthoredContentRoot (Join-Path $roots.ContentRoot 'Authored') -NonInteractive:$NonInteractive
        $generation = (Get-ProjectWorldHighestManifestGeneration -ManifestRoot $manifestRoot -ScopeId $scope) + 1
        $transactionParent = Join-Path $ProjectRoot 'tmp/world/world_realization/transactions'
        $transactionRoot = Join-Path $transactionParent $id
        $records = @(New-ProjectWorldGeneratedSnapshot -ContentRoot $roots.ContentRoot -MapPackage $MapPackage `
            -GeneratedPackageRoot $roots.GeneratedPackageRoot -SnapshotRoot $transactionRoot)
        $journalPath = Join-Path $manifestRoot 'journal.json'
        Write-ProjectWorldTransactionJournal -ManifestRoot $manifestRoot -Journal ([ordered]@{
            transaction_id = $id; phase = 'mutating'; operation = $(if ($Reconstruct) { 'reconstruct' } else { 'apply' }); map_package = $MapPackage
            snapshot_root = $transactionRoot
            snapshot_records = @($records | ForEach-Object { @{ source = $_.Source; backup = $_.Backup; existed = $_.Existed } })
            candidate_manifest_paths = @("scopes/$scope.$generation.json")
            prior_active_set_sha256 = $active.Sha256; expected_active_set_sha256 = ''
            mutation_scope_ids = @($scope); retired_scopes = @()
        })
        $accepted = $false
        $nativeAccepted = $false
        try {
            $delta = Invoke-ProjectWorldActorPlacementDelta $EditorCommand $ProjectRoot $roots $MapPackage $profile $resultPath $prior `
                -TestFailAfterSave:$TestFailAfterSave -NativeAccepted ([ref]$nativeAccepted)
            $receipt = $delta.Receipt
            $candidate = New-ProjectWorldActorPlacementManifestIfChanged $ProjectRoot $MapPackage $mapScope $id $generation $prior $receipt $delta.Paths
            if ($null -ne $candidate) {
                $null = Publish-ProjectWorldRealizationAuthority -ProjectRoot $ProjectRoot -ManifestRoot $manifestRoot `
                    -ActiveSet $active -TransactionId $id -Candidates @($candidate) -Retired @()
            }
            $accepted = $true
            return $receipt
        }
        finally {
            $null = Complete-ProjectWorldGeneratedTransaction -ContentRoot $roots.ContentRoot -MapPackage $MapPackage `
                -GeneratedPackageRoot $roots.GeneratedPackageRoot -Records $records -TransactionParent $transactionParent `
                -TransactionRoot $transactionRoot -ResultPath $resultPath -EngineExitCode $(if ($accepted) { 0 } else { 1 }) `
                -ChildStatus $(if ($nativeAccepted) { 'accepted' } else { 'rejected' }) -JournalPath $journalPath -ProjectRoot $ProjectRoot
        }
    }
    finally {
        if ($null -ne $authorityLock) { $authorityLock.Dispose() }
        $contentLock.Dispose()
    }
}
