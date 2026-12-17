$ErrorActionPreference = 'Stop'

Describe 'Automated UE launch ownership' {
    BeforeAll {
        $projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\..'))
        $packagedSource = Get-Content -LiteralPath (
            Join-Path $projectRoot 'scripts\ue\test\smoke\packaged_boot_test.ps1') -Raw
        $editorSource = Get-Content -LiteralPath (
            Join-Path $projectRoot 'scripts\ue\test\smoke\boot_test.bat') -Raw
        $fixedViewSource = Get-Content -LiteralPath (
            Join-Path $projectRoot 'scripts\ue\world\test\capture_packaged_fixed_view.ps1') -Raw
        $coldTestSource = Get-Content -LiteralPath (
            Join-Path $projectRoot 'scripts\ue\test\unit\run_cpp_tests_safe.ps1') -Raw
        $persistentTestSource = Get-Content -LiteralPath (
            Join-Path $projectRoot 'scripts\ue\test\unit\persistent_editor_session.ps1') -Raw
    }

    It 'runs the packaged smoke gate offscreen and hidden' {
        $packagedSource | Should -Match '"-RenderOffScreen"'
        $packagedSource | Should -Match '-WindowStyle Hidden'
    }

    It 'runs the editor smoke gate offscreen and hidden' {
        $editorSource | Should -Match "'-RenderOffScreen'"
        $editorSource | Should -Match '-WindowStyle Hidden'
    }

    It 'runs packaged fixed-view evidence offscreen and hidden' {
        $fixedViewSource | Should -Match "'-RenderOffScreen'"
        $fixedViewSource | Should -Match '-WindowStyle Hidden'
        $fixedViewSource | Should -Match '"-UserDir=\$userDir"'
    }

    It 'runs cold render-capable automation offscreen without a process window' {
        $coldTestSource | Should -Match ' -RenderOffScreen'
        $coldTestSource | Should -Match 'CreateNoWindow\s*=\s*\$true'
    }

    It 'isolates the persistent editor and its Live Coding windows from the input desktop' {
        $persistentTestSource | Should -Match '"-RenderOffScreen"'
        $persistentTestSource | Should -Match 'AutomationDesktop'
        $persistentTestSource | Should -Not -Match 'Start-Process'
        . "$projectRoot/scripts/ue/test/lib/owned_test_process.ps1"
        $root = Join-Path $projectRoot ('tmp/test/desktop/' + [guid]::NewGuid().ToString('N'))
        Initialize-ProjectOwnedTestProcess $root
        $name = 'ProjectTest' + [guid]::NewGuid().ToString('N')
        $desktop = [Project.Testing.ProjectOwnedTestProcess+AutomationDesktop]::new($name)
        try {
            $child = $desktop.Start((Get-Process -Id $PID).Path,
                '-NoProfile -NonInteractive -Command "Add-Type -AssemblyName System.Windows.Forms; [Windows.Forms.SystemInformation]::MonitorCount; Start-Sleep 20"')
            try {
                $deadline = [Diagnostics.Stopwatch]::StartNew()
                do {
                    Start-Sleep -Milliseconds 100
                    $child.Refresh()
                    $isolated = [Project.Testing.ProjectOwnedTestProcess+AutomationDesktop]::Contains($child, $name)
                } until ($isolated -or $child.HasExited -or $deadline.Elapsed.TotalSeconds -ge 10)
                $isolated | Should -BeTrue
                $desktop.Dispose()
                [Project.Testing.ProjectOwnedTestProcess+AutomationDesktop]::Contains($child, $name) | Should -BeTrue
                [Project.Testing.ProjectOwnedTestProcess+AutomationDesktop]::Contains((Get-Process -Id $PID), $name) | Should -BeFalse
            } finally {
                if (!$child.HasExited) { $child.Kill(); $child.WaitForExit(5000) | Should -BeTrue }
                $child.Dispose()
            }
        } finally { $desktop.Dispose() }
    }

    It 'leaves the native MCP listener available for a separate editor' {
        $setting = '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False'
        $persistentTestSource | Should -Match ([regex]::Escape($setting))
        $persistentTestSource | Should -Not -Match '-ModelContextProtocolStartServer'
    }
}
