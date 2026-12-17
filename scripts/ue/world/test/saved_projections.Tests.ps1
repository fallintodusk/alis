# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.

BeforeAll {
    $hostRoot = Join-Path $TestDrive 'scripts/ue/world'
    $integration = Join-Path $hostRoot 'test/integration'
    $config = Join-Path $TestDrive 'scripts/config'
    New-Item -ItemType Directory -Force $integration, $config | Out-Null
    Copy-Item "$PSScriptRoot/../execution_envelope.ps1" $hostRoot
    foreach ($name in 'verify_terrain_projection', 'verify_saved_world_projection', 'saved_world_receipt') {
        Copy-Item "$PSScriptRoot/integration/$name.ps1" $integration
    }
    Set-Content "$config/Resolve-UEConfig.ps1" @'
function Resolve-UEConfig { @{UE_PATH=$projectRoot} }
Set-Alias -Name (Join-Path $projectRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe') -Value Invoke-ProjectionFixture
'@
    function Get-TestDigest($text) {
        $sha = [Security.Cryptography.SHA256]::Create()
        try { ([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($text)))).Replace('-', '').ToLowerInvariant() }
        finally { $sha.Dispose() }
    }
    function Invoke-ProjectionFixture {
        $launches.Add(($args -join ' '))
        $values = @{}
        foreach ($arg in $args) {
            if ($arg -match '^-(\w+)=(.*)$') { $values[$Matches[1]] = $Matches[2] }
        }
        $destination = $values.Result
        if ($values.run -eq 'ProjectWorldMeshTerrainAudit') {
            $records = '[{"kind":"base","key":"cell"},{"kind":"section","key":"mesh"}]'
            $audit = @{schema='project-world-mesh-terrain-audit:v2';status='accepted';map=$values.Map
                compile_result_sha256=$request.ExpectedCompileHash;terrain_projection_json=$records
                terrain_projection_sha256=(Get-TestDigest $records);terrain_projection_record_count=2
                sections=@('mesh');terrain_base_identity_tags=@(@{cell='cell';tags=@('ProjectWorld.MeshTerrain.Cell=cell')})}
            if ($fault -eq 'wrong-input') { $audit.compile_result_sha256 = 'f' * 64 }
            $audit | ConvertTo-Json -Depth 6 | Set-Content $values.Result
            $destination = $values['SavedWorldResult']
        }
        if ($destination -and $fault -ne 'missing') {
            $part = @{record_count=2;projection_json='[{},{}]';sha256=(Get-TestDigest '[{},{}]')}
            $receipt = @{schema='project-world-saved-projection:v1';status='accepted';map_package=$values.Map
                map=$part;buildings=$part.Clone()}
            if ($fault -eq 'digest') { $receipt.buildings.sha256 = '0' * 64 }
            if ($fault -eq 'wrong-map') { $receipt.map_package = '/Other' }
            if ($fault -eq 'profile-drift') { Set-Content $values.RealizationProfile 'changed' }
            $receipt | ConvertTo-Json -Depth 4 | Set-Content $destination
        }
        $global:LASTEXITCODE = if ($fault -eq 'exit') { 4 } else { 0 }
    }
}

Describe 'Saved World projection dispatch' {
    BeforeEach {
        $fault = ''
        $launches = [Collections.Generic.List[string]]::new()
        $folder = Join-Path $TestDrive ('Saved/Validation/WorldRealization/' + [guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Force $folder | Out-Null
        Set-Content "$TestDrive/compile.json" 'compiled'
        Set-Content "$TestDrive/profile.json" 'profile'
        $request = @{Map='/Fixture';WorldDataPlugin='ProjectWorldTestData';ExpectedBaseCount=1;ExpectedSectionCount=1
            CompileResult="$TestDrive/compile.json";RealizationProfile="$TestDrive/profile.json"
            ExpectedCompileHash=(Get-FileHash "$TestDrive/compile.json").Hash.ToLowerInvariant()
            EvidencePath="$folder/terrain.json";SavedWorldEvidencePath="$folder/world.json"}
    }

    It 'reads both outputs in one rendered process with a fresh registry' {
        & "$integration/verify_terrain_projection.ps1" @request
        $launches.Count | Should -Be 1
        foreach ($flag in '-NoAssetRegistryCache','-AllowCommandletRendering','-DisablePython','-SavedWorldResult=', '-TerrainProjection') {
            $launches[0] | Should -Match $flag
        }
    }

    It 'keeps both individual routes available' {
        $request.Remove('RealizationProfile')
        $request.Remove('SavedWorldEvidencePath')
        & "$integration/verify_terrain_projection.ps1" @request
        & "$integration/verify_saved_world_projection.ps1" -Map /Fixture -RealizationProfile "$TestDrive/profile.json" `
            -WorldDataPlugin ProjectWorldTestData -EvidencePath "$folder/world.json"
        $launches.Count | Should -Be 2
        $launches[0] | Should -Not -Match '-SavedWorldResult='
        $launches[1] | Should -Match '-run=ProjectWorldSavedProjection'
    }

    It 'rejects <_> before launching and preserves prior evidence' -ForEach @('stale','alias','outside','partial','input','log') {
        $case = $_
        Set-Content "$folder/prior.json" 'protected'
        switch ($case) {
            stale { $request.SavedWorldEvidencePath = "$folder/prior.json" }
            alias { $request.SavedWorldEvidencePath = $request.EvidencePath }
            outside { $request.SavedWorldEvidencePath = "$TestDrive/out.json" }
            partial { $request.Remove('RealizationProfile') }
            input { $request.ExpectedCompileHash = '0' * 64 }
            log { $request.RealizationProfile = "$folder/terrain.log"; Set-Content $request.RealizationProfile 'protected' }
        }
        { & "$integration/verify_terrain_projection.ps1" @request } | Should -Throw
        $launches.Count | Should -Be 0
        Get-Content "$folder/prior.json" | Should -Be 'protected'
        if ($case -eq 'log') { Get-Content $request.RealizationProfile | Should -Be 'protected' }
    }

    It 'refuses a failed or incomplete pair for <_>' -ForEach @('missing','wrong-input','digest','wrong-map','profile-drift','exit') {
        $fault = $_
        { & "$integration/verify_terrain_projection.ps1" @request } | Should -Throw
        $launches.Count | Should -Be 1
    }
}
