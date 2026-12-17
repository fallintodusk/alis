# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.

Describe 'Realization package locality' {
    BeforeAll {
        . (Join-Path $PSScriptRoot 'realization_locality.ps1')
    }

    BeforeEach {
        $terrain = [pscustomobject]@{
            layer_id = 'terrain'
            generator_id = 'project_mesh_terrain'
            canonical_inputs = @([pscustomobject]@{unit_id='a'; sha256=('1' * 64)})
            final_dirty_units = @('a')
            post_apply_builder = @{prior_artifact_paths=@('old')}
            artifacts = @(
                @{path='base'; semantic_sha256=('2' * 64)}
                @{path='partition'; semantic_sha256=('3' * 64)}
                @{path='old'; semantic_sha256=('4' * 64)}
            )
        }
        $road = @{layer_id='roads'; generator_id='roads'; artifacts=@(@{path='road';semantic_sha256=('5' * 64)})}
        $result = @{layer_inventories=@($terrain,$road)}
    }

    It 'allows only fresh Mesh Terrain allocations and excludes prior builder output' {
        $before = Get-ProjectWorldLayerSemanticDigest $result
        $terrain.artifacts = @($terrain.artifacts[1],$terrain.artifacts[0])
        $terrain.artifacts[0].path = 'fresh'
        $terrain.post_apply_builder.prior_artifact_paths = @()
        Get-ProjectWorldLayerSemanticDigest $result | Should -BeExactly $before
        $terrain.artifacts[0].semantic_sha256 = '2' * 64
        Get-ProjectWorldLayerSemanticDigest $result | Should -Not -BeExactly $before
    }

    It 'keeps paths for non-terrain layers and refuses missing evidence' {
        $before = Get-ProjectWorldLayerSemanticDigest $result
        $road.artifacts[0].path = 'other'
        Get-ProjectWorldLayerSemanticDigest $result | Should -Not -BeExactly $before
        $road.artifacts[0].semantic_sha256 = ''
        { Get-ProjectWorldLayerSemanticDigest $result } | Should -Throw '*semantic*'
    }

    It 'refuses a shared over-selection, duplicate or omitted compiler cell' {
        foreach ($dirty in @('a,b','a,a','b')) {
            $terrain.final_dirty_units = $dirty.Split(',')
            { Assert-ProjectWorldDirtyCells $terrain @('a') } | Should -Throw '*terrain*'
        }
    }

    It 'rejects different compiler bytes even with identical layer semantics' {
        $result.input_sha256 = 'a' * 64
        $pin = $result.input_sha256
        Assert-ProjectWorldCompileIdentity $result $pin $pin
        { Assert-ProjectWorldCompileIdentity $result $pin ('b' * 64) } | Should -Throw '*compile*'
        $result.input_sha256 = 'b' * 64
        { Assert-ProjectWorldCompileIdentity $result $pin $pin } | Should -Throw '*compile*'
    }

    It 'rejects extra changed packages and missing source paths' {
        $before = @{base='a'; partition='b'}
        $after = @{base='c'; partition='b'}
        @(Compare-ProjectWorldTerrainSources $before $after 1) | Should -Be @('base')
        $after.partition = 'd'
        { Compare-ProjectWorldTerrainSources $before $after 1 } | Should -Throw '*source*'
        $after.Remove('partition')
        { Compare-ProjectWorldTerrainSources $before $after 1 } | Should -Throw '*source*'
    }
}
