# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.

BeforeAll {
    . (Join-Path $PSScriptRoot '..\generated_content_transaction.ps1')
    . (Join-Path $PSScriptRoot '..\generated_manifest.ps1')
    . (Join-Path $PSScriptRoot '..\actor_placement_operation.ps1')
    . (Join-Path $PSScriptRoot 'producer_identity_test_helpers.ps1')
    $script:RepositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..\..')).Path
}

Describe 'ProjectWorld generated-authority audit' {
    It 'resolves a durable placement profile inside the owning map tree' {
        $roots = @{ DataRoot = (Join-Path $TestDrive 'Data'); GeneratedPackageRoot = '/Fixture/Generated/' }
        { Resolve-ProjectWorldActorPlacementProfile $TestDrive $roots '/Other/Generated/Test' } | Should -Throw '*outside*'
        { Resolve-ProjectWorldActorPlacementProfile $TestDrive $roots '/Fixture/Generated/../Other' } | Should -Throw '*placement root*'
    }
    It 'checks artifact bytes, empty scopes, placement profiles and producer identity on every run' {
        $projectRoot = Join-Path $TestDrive ([System.Guid]::NewGuid().ToString('N'))
        $ownerRoot = Join-Path $projectRoot 'Plugins\World\ProjectWorldTestData'
        $contentRoot = Join-Path $ownerRoot 'Content'
        $manifestRoot = Join-Path $ownerRoot 'Data\Manifests'
        $schemaRoot = Join-Path $projectRoot 'Plugins\World\ProjectWorld\Data\Schemas'
        $mapFile = Join-Path $contentRoot 'Generated\P0\L_TestWorld.umap'
        New-Item -ItemType Directory -Path `
            (Split-Path -Parent $mapFile), $manifestRoot, $schemaRoot -Force | Out-Null
        Set-Content -LiteralPath (Join-Path $ownerRoot 'ProjectWorldTestData.uplugin') `
            -Value '{"FileVersion":3,"CanContainContent":true}' -NoNewline
        Set-Content -LiteralPath $mapFile -Value 'map-bytes' -NoNewline
        foreach ($schema in @(
            'project_world_active_manifest_set.schema.json',
            'project_world_generated_manifest.schema.json')) {
            Copy-Item -LiteralPath (Join-Path $script:RepositoryRoot "Plugins\World\ProjectWorld\Data\Schemas\$schema") `
                -Destination $schemaRoot
        }
        New-ProjectWorldProducerIdentityFixture -RepositoryRoot $script:RepositoryRoot `
            -ProjectRoot $projectRoot | Out-Null

        $mapPackage = '/ProjectWorldTestData/Generated/P0/L_TestWorld'
        $identity = [ordered]@{
            compile_result_sha256 = 'a' * 64
            presentation_profile_sha256 = 'b' * 64
            runtime_profile_sha256 = 'none'
            authored_overlay_profile_sha256 = 'none'
            map_package = $mapPackage
        }
        $mapScopeId = Get-ProjectWorldMapScopeId `
            -MapPackage $mapPackage -GeneratedPackageRoot '/ProjectWorldTestData/Generated/'
        $presentationScopeId = Get-ProjectWorldPresentationScopeId -ProfileId 'test_profile'
        $mapPaths = @(Get-ProjectWorldGeneratedPaths `
            -ContentRoot $contentRoot -MapPackage $mapPackage `
            -GeneratedPackageRoot '/ProjectWorldTestData/Generated/')
        $emptyPaths = @()
        $profile = Write-ProjectWorldFixtureFile -Root $projectRoot -RelativePath 'Plugins/World/ProjectWorldTestData/Data/ActorPlacement/P0/L_TestWorld.json' -Text '{}'
        $placementId = Get-ProjectWorldActorPlacementScopeId -MapScopeId $mapScopeId
        $placementIdentity = @{
            map_package = $mapPackage; actor_placement_profile_sha256 = Get-ProjectWorldFileSha256 -Path $profile
            compile_result_sha256 = 'none'; presentation_profile_sha256 = 'none'; runtime_profile_sha256 = 'none'
        }
        $candidates = @(
            (New-ProjectWorldCandidateManifest -ProjectRoot $projectRoot -ScopeId $placementId -Generation 1 `
                -OwningLayer 'actor_placement' -OperationId ('a1' * 16) -InputIdentity $placementIdentity `
                -ScopePaths $emptyPaths -ConsumerReferences @($mapScopeId) `
                -GeneratorFingerprint (Get-ProjectWorldGeneratorFingerprint -ProjectRoot $projectRoot -ProducerId 'actor_placement:v1')),
            (New-ProjectWorldCandidateManifest -ProjectRoot $projectRoot `
                -ScopeId $mapScopeId -Generation 1 -OwningLayer 'map' `
                -OperationId ('a1' * 16) -InputIdentity $identity -ScopePaths $mapPaths `
                -ConsumerReferences @() -GeneratorFingerprint (Get-ProjectWorldGeneratorFingerprint `
                    -ProjectRoot $projectRoot -ProducerId 'map:v1')),
            (New-ProjectWorldCandidateManifest -ProjectRoot $projectRoot `
                -ScopeId $presentationScopeId -Generation 1 -OwningLayer 'presentation' `
                -OperationId ('a1' * 16) -InputIdentity $identity -ScopePaths $emptyPaths `
                -ConsumerReferences @($mapScopeId) -GeneratorFingerprint (Get-ProjectWorldGeneratorFingerprint `
                    -ProjectRoot $projectRoot -ProducerId 'presentation:v1')))
        Publish-ProjectWorldActiveSet -ManifestRoot $manifestRoot `
            -TransactionId ('b2' * 16) -OperationId 'empty-scope' `
            -CandidateManifests $candidates | Out-Null

        $audit = (Resolve-Path (Join-Path $PSScriptRoot '..\audit_generated_authority.ps1')).Path
        $evidence = Join-Path $projectRoot 'audit.json'
        $generatedRoot = Join-Path $contentRoot 'Generated'
        powershell.exe -NoProfile -ExecutionPolicy Bypass -Command `
            "& '$audit' -ProjectRoot '$projectRoot' -WorldDataPlugin 'ProjectWorldTestData' -ManifestRoot '$manifestRoot' -GeneratedRoots @('$generatedRoot') -EvidencePath '$evidence'" | Out-Null

        $LASTEXITCODE | Should -Be 0
        $accepted = Get-Content -LiteralPath $evidence -Raw | ConvertFrom-Json
        $accepted.status | Should -Be 'accepted'
        ($accepted.scopes | Where-Object scope_id -eq $placementId).current_actor_placement_profile_sha256 |
            Should -Be $placementIdentity.actor_placement_profile_sha256
        ($accepted.scopes | Where-Object scope_id -eq $mapScopeId).verified_artifact_bytes | Should -Be 9

        function Assert-RefusedAudit([string]$Failure) {
            powershell.exe -NoProfile -File $audit -ProjectRoot $projectRoot -WorldDataPlugin ProjectWorldTestData -EvidencePath $evidence | Out-Null
            $LASTEXITCODE | Should -Be 1
            $receipt = Get-Content -LiteralPath $evidence -Raw | ConvertFrom-Json
            $receipt.status | Should -Be 'rejected'
            ($receipt.failures -join ' ') | Should -Match $Failure
            $receipt.active_set.sha256 | Should -Be $accepted.active_set.sha256
        }

        $locked = [IO.File]::Open($mapFile, 'Open', 'Read', 'None')
        try { Assert-RefusedAudit 'authority_audit_execution' }
        finally { $locked.Dispose() }
        $attributes = [IO.File]::GetAttributes($mapFile)
        try {
            [IO.File]::SetAttributes($mapFile, [IO.FileAttributes]::Hidden)
            Assert-RefusedAudit 'hidden artifact'
        }
        finally { [IO.File]::SetAttributes($mapFile, $attributes) }
        $stamp = [IO.File]::GetLastWriteTimeUtc($mapFile)
        [IO.File]::WriteAllText($mapFile, 'map-other')
        [IO.File]::SetLastWriteTimeUtc($mapFile, $stamp)
        Assert-RefusedAudit 'drifted artifact'
        [IO.File]::ReadAllText($mapFile) | Should -Be 'map-other'
        Remove-Item -LiteralPath $mapFile
        Assert-RefusedAudit 'missing artifact'
        [IO.File]::Exists($mapFile) | Should -BeFalse
        [IO.File]::WriteAllText($mapFile, 'map-bytes')
        $extra = Join-Path $generatedRoot 'extra.uasset'
        [IO.File]::WriteAllText($extra, 'extra')
        Assert-RefusedAudit 'unowned_scan'
        Remove-Item -LiteralPath $extra

        [IO.File]::WriteAllText($profile, '{"placements":[]}')
        powershell.exe -NoProfile -File $audit -ProjectRoot $projectRoot -WorldDataPlugin ProjectWorldTestData -EvidencePath $evidence | Out-Null
        $LASTEXITCODE | Should -Be 1
        $changed = Get-Content -LiteralPath $evidence -Raw | ConvertFrom-Json
        ($changed.checks | Where-Object name -eq 'actor_placement_profiles').passed | Should -BeFalse
        $changed.active_set.sha256 | Should -Be $accepted.active_set.sha256
        [IO.File]::WriteAllText($profile, '{}')

        Remove-Item -LiteralPath (Join-Path $projectRoot 'Plugins\World\ProjectWorld\Data\Producers\map.json')
        $staleEvidence = Join-Path $projectRoot 'stale-audit.json'
        powershell.exe -NoProfile -ExecutionPolicy Bypass -Command `
            "& '$audit' -ProjectRoot '$projectRoot' -WorldDataPlugin 'ProjectWorldTestData' -ManifestRoot '$manifestRoot' -GeneratedRoots @('$generatedRoot') -EvidencePath '$staleEvidence'" | Out-Null
        $LASTEXITCODE | Should -Be 1
        $stale = Get-Content -LiteralPath $staleEvidence -Raw | ConvertFrom-Json
        $stale.status | Should -Be 'rejected'
        @($stale.scopes | Where-Object { $_.producer_id -eq 'map:v1' })[0].generator_fingerprint_expected |
            Should -BeNullOrEmpty
        @($stale.scopes | Where-Object { $_.producer_id -eq 'map:v1' })[0].generator_fingerprint_is_current |
            Should -BeFalse
        @($stale.checks | Where-Object { $_.name -eq 'generator_fingerprint_current' })[0].passed |
            Should -BeFalse
        @($stale.checks | Where-Object { $_.name -eq 'artifacts_intact' })[0].passed |
            Should -BeTrue
        @($stale.checks | Where-Object { $_.name -eq 'unowned_scan' })[0].passed |
            Should -BeTrue
    }
}
