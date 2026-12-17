# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.

function Assert-ProjectWorldCompileIdentity($Result, $Expected, $FileHash) {
    if ($Expected -cnotmatch '^[a-f0-9]{64}$' -or
        $Result.input_sha256 -cne $Expected -or $FileHash -cne $Expected) {
        throw 'Realization compile identity changed.'
    }
}

# The builder replaces compiled sections after native Apply captures its inventory.
# Compare the partition and source actors here. The saved audit checks compiled geometry.
function Get-ProjectWorldSourceArtifacts($Inventory) {
    if ($Inventory.generator_id -cne 'project_mesh_terrain') { return $Inventory.artifacts }
    $prior = $Inventory.post_apply_builder.prior_artifact_paths
    $sources = @($Inventory.artifacts | Where-Object { $_.path -cnotin $prior })
    if ($sources.Count -ne @($Inventory.canonical_inputs).Count + 1) {
        throw 'Incomplete Mesh Terrain source inventory.'
    }
    return $sources
}

function Get-ProjectWorldLayerSemanticDigest($Result) {
    $records = foreach ($layer in $Result.layer_inventories) {
        foreach ($artifact in (Get-ProjectWorldSourceArtifacts $layer)) {
            if ($artifact.semantic_sha256 -cnotmatch '^[a-f0-9]{64}$') {
                throw "Invalid semantic evidence for $($artifact.path)"
            }
            # Clean Mesh Terrain allocation generates new external actor GUIDs.
            $path = if ($layer.generator_id -cne 'project_mesh_terrain') { $artifact.path }
            "$($layer.layer_id)|$path|$($artifact.semantic_sha256)"
        }
    }
    if (!$records) { throw 'Empty layer semantic evidence.' }
    $bytes = [Text.Encoding]::UTF8.GetBytes((@($records | Sort-Object -CaseSensitive) -join "`n"))
    $sha = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-', '').ToLowerInvariant() }
    finally { $sha.Dispose() }
}

function Assert-ProjectWorldDirtyCells($Inventory, [string[]]$Expected) {
    $actual = @($Inventory.final_dirty_units | Sort-Object)
    if (!$Expected.Count -or ($actual -join '|') -cne (($Expected | Sort-Object) -join '|')) {
        throw "Unexpected dirty cells for $($Inventory.layer_id): $actual (expected $Expected)"
    }
}

function Compare-ProjectWorldTerrainSources($Before, $After, [int]$ExpectedCount) {
    $changed = @($Before.Keys | Where-Object { $Before[$_] -cne $After[$_] })
    if ($Before.Count -ne $After.Count -or @($Before.Keys | Where-Object { !$After.ContainsKey($_) }).Count -or
        $changed.Count -ne $ExpectedCount) {
        throw "Unexpected Mesh Terrain source churn: $changed"
    }
    return $changed | Sort-Object
}
