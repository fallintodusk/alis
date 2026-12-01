#Requires -Version 5.1

Describe 'ProjectCinematic raw capture contract' {
    BeforeAll {
        $script:projectRoot = Split-Path -Parent (Split-Path -Parent `
                (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)))
        $script:wrapperPath = Join-Path $script:projectRoot `
            'scripts\ue\cinematic\run_shot_capture.ps1'
        $script:driverPath = Join-Path $script:projectRoot `
            'scripts\ue\cinematic\shot_capture_editor.py'
        $script:rawDocPath = Join-Path $script:projectRoot 'docs\cinematics\raw_capture.md'
        $script:shotBoardPath = Join-Path $script:projectRoot `
            'scripts\ue\cinematic\shots\README.md'
        $script:skillPath = Join-Path $script:projectRoot `
            '.claude\skills\alis-cinematics\SKILL.md'
        $script:gameModeHeaderPath = Join-Path $script:projectRoot `
            'Plugins\Editor\ProjectCinematic\Source\ProjectCinematic\Public\CinematicGameMode.h'
        $script:cleanupPath = Join-Path $script:projectRoot `
            'scripts\ue\cinematic\cleanup_workspace.ps1'

        $tokens = $null
        $errors = $null
        $wrapperAst = [System.Management.Automation.Language.Parser]::ParseFile(
            $script:wrapperPath, [ref]$tokens, [ref]$errors)
        foreach ($name in @('Assert-Shot', 'Assert-ShotMaster')) {
            $definition = $wrapperAst.Find({
                param($node)
                $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq $name
            }, $false)
            . ([scriptblock]::Create($definition.Extent.Text))
        }
    }

    It 'records enough identity to authenticate one raw take' {
        $wrapper = Get-Content -LiteralPath $wrapperPath -Raw
        $driver = Get-Content -LiteralPath $driverPath -Raw

        foreach ($field in @(
                'schema_version', 'status', 'sequence', 'camera_binding',
                'preset', 'scalability', 'engine_version', 'plan_sha256',
                'master_path', 'master_sha256', 'frame_sha256')) {
            $wrapper | Should -Match ([regex]::Escape($field))
        }
        $wrapper | Should -Not -Match '\[IO\.Path\]::GetRelativePath'
        $driver | Should -Match 'camera_binding'
        $driver | Should -Match 'get_id\(\)\.to_string\(\)'
        $driver | Should -Match 'preset='
    }

    It 'removes large render output when capture fails' {
        $wrapper = Get-Content -LiteralPath $wrapperPath -Raw
        $wrapper | Should -Match 'catch\s*\{'
        $wrapper | Should -Match 'Remove-ShotCaptureRenderScratch'
        $wrapper | Should -Match 'Stop-Process -Id \$editorPid'
    }

    It 'writes the unattended editor log without opening a log window' {
        $wrapper = Get-Content -LiteralPath $wrapperPath -Raw
        $wrapper | Should -Match '-WindowStyle Hidden'
        $wrapper | Should -Match "'-RenderOffscreen'"
        $wrapper | Should -Match "'-abslog=\{0\}'"
        $wrapper | Should -Not -Match "'-log'"
    }

    It 'accepts a verified output envelope and rejects same-count mismatches' {
        $stream = [pscustomobject]@{ nb_read_frames = '660'; width = 1920; height = 1080; avg_frame_rate = '60/2' }
        { Assert-ShotMaster $stream 660 1920 1080 30 } | Should -Not -Throw
        { Assert-ShotMaster $stream 660 480 270 30 } | Should -Throw '*Expected 480x270*'
        { Assert-ShotMaster $stream 660 1920 1080 24 } | Should -Throw '*Expected 24 fps*'
        { Assert-ShotMaster $stream 661 1920 1080 30 } | Should -Throw '*Expected 661*'
    }

    It 'rejects an unknown daylight field before checking the map or launching Unreal' {
        $scratch = Join-Path $projectRoot 'tmp/cinematic/contract-tests'
        New-Item -ItemType Directory -Path $scratch -Force | Out-Null
        $plan = Join-Path $scratch ("invalid_{0}.json" -f [Guid]::NewGuid().ToString('N'))
        try {
            [IO.File]::WriteAllText($plan, @'
{
  "$schema": "shot-plan.schema.json",
  "id": "invalid_contract_test",
  "map": "/ProjectWorldData/ThisMapMustNotExist",
  "duration": 5,
  "fps": 30,
  "fov": 75,
  "camera": [
    {"t": 0, "x": 0, "y": 0, "z": 0, "pitch": 0, "yaw": 0},
    {"t": 5, "x": 0, "y": 0, "z": 0, "pitch": 0, "yaw": 0}
  ],
  "daylight": {"start_utc": "2026-11-30T12:30:49Z", "advance_start_second": 1}
}
'@)
            $output = & powershell.exe -NoProfile -File $wrapperPath -PlanPath $plan -Preview 2>&1
            $LASTEXITCODE | Should -Not -Be 0
            $output | Out-String | Should -Match 'advance_start_second'
            $output | Out-String | Should -Not -Match 'Shot map does not exist|PREVIEW:'
        }
        finally {
            Remove-Item -LiteralPath $plan -Force
        }
    }

    It 'describes the implemented camera-following streaming source' {
        foreach ($path in @($rawDocPath, $shotBoardPath)) {
            $text = Get-Content -LiteralPath $path -Raw
            $text | Should -Not -Match 'pinned (at|near) world origin'
            $text | Should -Not -Match 'not follow(ing)? the camera'
            $text | Should -Match '3 km|3km'
            $text | Should -Match 'follow'
        }
        Get-Content -LiteralPath $skillPath -Raw | Should -Match 'docs/cinematics/raw_capture.md'
    }

    It 'gives offline wide shots a three-kilometre streaming envelope' {
        $header = Get-Content -LiteralPath $gameModeHeaderPath -Raw
        $header | Should -Match 'CinematicStreamingRadiusCm\s*=\s*300000\.0f'
    }

    It 'keeps the accepted final library while cleaning raw-shot working data' {
        $cleanup = Get-Content -LiteralPath $cleanupPath -Raw
        $cleanup | Should -Match '\[switch\]\$RawShotWorkingData'
        $cleanup | Should -Match 'Join-Path \$finalRoot ''manifest\.json'''
        $cleanup | Should -Match 'Assert-RawShotFinalManifest'
        $cleanup | Should -Match 'Get-FileHash -LiteralPath \$path -Algorithm SHA256'
        $cleanup | Should -Match '\$totalBytes -ne \[Int64\]\$manifest\.total_bytes'
        $cleanup | Should -Match '\$_\.FullName -ne \$finalRoot'
        $cleanup | Should -Match '\$preserved \+= ''Saved/CinematicRaw/Final'''
    }
}
