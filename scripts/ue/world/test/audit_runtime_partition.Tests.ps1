BeforeAll {
    $audit = Join-Path $PSScriptRoot '../audit_runtime_partition.ps1'
    $root = Join-Path (Resolve-Path "$PSScriptRoot/../../../..") 'Saved/Validation/WorldRealization'
    $output = Join-Path $root ([guid]::NewGuid().ToString('N') + '.json')
    $first = @{Map='/ProjectWorldData/Generated/A'; RuntimeProfiles=@($PSCommandPath)
        SelectedProfile='sample'; EvidencePath=$output}
}
Describe 'Static World partition batch preflight' {
    It 'refuses a second job with <bad> before changing existing evidence' -ForEach @(
        @{bad='duplicate map'; expected='*Duplicate*map*'}
        @{bad='same receipt'; expected='*Duplicate*result*'}
        @{bad='missing input'; expected='*Runtime profile does not exist*'}
        @{bad='existing directory'; expected='*file path*'}
        @{bad='trailing slash'; expected='*file path*'}
        @{bad='nested result'; expected='*overlapping*result*'}
        @{bad='parent result'; expected='*overlapping*result*'}
        @{bad='input alias'; expected='*overlaps*input*'}
    ) {
        $other = $first.Clone()
        $other.Map = '/ProjectWorldData/Generated/B'
        $other.EvidencePath = "$output.next.json"
        switch ($bad) {
            'duplicate map' { $other.Map = $first.Map.ToLowerInvariant() }
            'same receipt' { $other.EvidencePath = $first.EvidencePath.ToUpperInvariant() }
            'missing input' { $other.RuntimeProfiles = @("$output.absent") }
            'existing directory' { $other.EvidencePath = "$output.folder" }
            'trailing slash' { $other.EvidencePath = "$output.next\" }
            'nested result' { $other.EvidencePath = "$output/child.json" }
            'parent result' {
                $other.EvidencePath = "$output.other"
                $first = $first.Clone()
                $first.EvidencePath = "$output.other/child.json"
            }
            'input alias' { $other.RuntimeProfiles = @($output) }
        }
        try {
            [IO.Directory]::CreateDirectory($root) | Out-Null
            if ($bad -eq 'existing directory') { [IO.Directory]::CreateDirectory($other.EvidencePath) | Out-Null }
            [IO.File]::WriteAllText($output, 'unchanged')
            { & $audit -Batch @($first,$other) } | Should -Throw $expected
            [IO.File]::ReadAllText($output) | Should -BeExactly 'unchanged'
        }
        finally {
            [IO.File]::Delete($output)
            if ($bad -eq 'existing directory') { [IO.Directory]::Delete($other.EvidencePath) }
        }
    }
}
