# UEEnvSync.Tests.ps1 - machine-local writer unit tests + stale-cache
# recovery E2E. Run: Invoke-Pester scripts/setup/test/UEEnvSync.Tests.ps1

BeforeAll {
    $script:SetupDir = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
    $script:RepoRoot = (Resolve-Path (Join-Path $script:SetupDir "..\..")).Path
    Import-Module (Join-Path $script:SetupDir "UEEnvSync.psm1") -Force

    $script:NewL = "C:/Engines/UnrealEngine/UE_5.8"
    $script:NewS = "G:/Engines/UnrealEngine-5.8"
    $script:PreviousL = "C:/Engines/UnrealEngine/UE_5.7"
    $script:PreviousS = "G:/Engines/UnrealEngine-5.7"

    function Invoke-Rewrite([string]$Text) {
        Update-EngineRootsInString -Text $Text `
            -NewLauncherRoot $script:NewL -NewSourceRoot $script:NewS `
            -PreviousLauncherRoot $script:PreviousL `
            -PreviousSourceRoot $script:PreviousS
    }

    function Invoke-MachineSync([string]$SettingsPath, [string]$McpPath) {
        Sync-UEMachineLocalJson -NewLauncherRoot $script:NewL `
            -NewSourceRoot $script:NewS `
            -PreviousLauncherRoot $script:PreviousL `
            -PreviousSourceRoot $script:PreviousS `
            -SettingsPath $SettingsPath -McpPath $McpPath
    }
}

Describe "Convert-EngineRootStyle" {
    It "renders forward, backslash, msys and double-slash styles" {
        Convert-EngineRootStyle "C:/Engines/UnrealEngine/UE_5.8" "C:/X" |
            Should -Be "C:/Engines/UnrealEngine/UE_5.8"
        Convert-EngineRootStyle "C:/Engines/UnrealEngine/UE_5.8" "C:\X\Y" |
            Should -Be "C:\Engines\UnrealEngine\UE_5.8"
        Convert-EngineRootStyle "C:/Engines/UnrealEngine/UE_5.8" "/c/x" |
            Should -Be "/c/Engines/UnrealEngine/UE_5.8"
        Convert-EngineRootStyle "G:/Engines/UnrealEngine-5.8" "//G/x" |
            Should -Be "//G/Engines/UnrealEngine-5.8"
    }
}

Describe "Update-EngineRootsInString" {
    It "rewrites a grant EQUAL to the root (not only descendants)" {
        (Invoke-Rewrite "C:/Engines/UnrealEngine/UE_5.7").Text |
            Should -Be "C:/Engines/UnrealEngine/UE_5.8"
    }

    It "rewrites beneath the root, preserving the suffix" {
        (Invoke-Rewrite "C:/Engines/UnrealEngine/UE_5.7/Engine/Binaries/Win64").Text |
            Should -Be "C:/Engines/UnrealEngine/UE_5.8/Engine/Binaries/Win64"
    }

    It "preserves backslash style" {
        (Invoke-Rewrite "C:\Engines\UnrealEngine\UE_5.7\Engine").Text |
            Should -Be "C:\Engines\UnrealEngine\UE_5.8\Engine"
    }

    It "preserves msys style (PATH entries)" {
        (Invoke-Rewrite "/c/Engines/UnrealEngine/UE_5.7/Engine/Binaries/ThirdParty/Python3/Win64").Text |
            Should -Be "/c/Engines/UnrealEngine/UE_5.8/Engine/Binaries/ThirdParty/Python3/Win64"
    }

    It "rewrites source roots inside permission strings (double-slash style)" {
        (Invoke-Rewrite 'Read(//G/Engines/UnrealEngine-5.7/Engine/Source/**)').Text |
            Should -Be 'Read(//G/Engines/UnrealEngine-5.8/Engine/Source/**)'
    }

    It "preserves an unrelated recognized launcher root" {
        (Invoke-Rewrite "C:/Apps/Epic Games/UE_5.7/Engine").Text |
            Should -Be "C:/Apps/Epic Games/UE_5.7/Engine"
    }

    It "never touches a sibling like UE_5.70-other and does not block on it" {
        $r = Invoke-Rewrite "C:/Engines/UnrealEngine/UE_5.70-other/bin"
        $r.Text | Should -Be "C:/Engines/UnrealEngine/UE_5.70-other/bin"
        $r.Blockers.Count | Should -Be 0
    }

    It "preserves an unrelated unrecognized engine path" {
        $r = Invoke-Rewrite "D:/Engines/UE_5.7/foo"
        $r.Text | Should -Match "D:/Engines/UE_5\.7/foo"
        $r.Blockers.Count | Should -Be 0
    }

    It "moves selected 5.7 while retaining an intentional 5.5 grant" {
        $r = Invoke-Rewrite (
            "C:/Engines/UnrealEngine/UE_5.7/Engine;C:/Engines/UnrealEngine/UE_5.5/Engine")
        $r.Text | Should -Be (
            "C:/Engines/UnrealEngine/UE_5.8/Engine;C:/Engines/UnrealEngine/UE_5.5/Engine")
    }

    It "is idempotent on already-new values" {
        $r = Invoke-Rewrite "C:/Engines/UnrealEngine/UE_5.8/Engine"
        $r.Text | Should -Be "C:/Engines/UnrealEngine/UE_5.8/Engine"
        $r.Blockers.Count | Should -Be 0
    }
}

Describe "Sync-UEMachineLocalJson" {
    BeforeEach {
        $script:Tmp = Join-Path $TestDrive ([IO.Path]::GetRandomFileName())
        New-Item -ItemType Directory -Path $script:Tmp | Out-Null
        $script:SettingsPath = Join-Path $script:Tmp "settings.local.json"
        $script:McpPath = Join-Path $script:Tmp "mcp.json"

        Set-Content $script:SettingsPath -Value @'
{
  "env": {
    "UE_INSTALL_LOCATION": "C:\\Engines\\UnrealEngine\\UE_5.7",
    "PATH": "${PATH}:/c/Engines/UnrealEngine/UE_5.7/Engine/Binaries/ThirdParty/Python3/Win64",
    "CUSTOM_KEEP": "untouched"
  },
  "permissions": {
    "allow": ["Read(//G/Engines/UnrealEngine-5.7/Engine/Source/**)"],
    "additionalDirectories": ["E:/Projects/Alis", "C:/Engines/UnrealEngine/UE_5.7"]
  },
  "unknownTopLevel": { "keep": true }
}
'@
        Set-Content $script:McpPath -Value @'
{
  "mcpServers": {
    "unreal-mcp": { "type": "http", "url": "http://127.0.0.1:8000/mcp" }
  }
}
'@
    }

    It "rewrites engine grants and preserves the native HTTP endpoint" {
        $r = Invoke-MachineSync $script:SettingsPath $script:McpPath
        $r.Blockers.Count | Should -Be 0
        $r.Changed.Count | Should -Be 1

        $s = Get-Content $script:SettingsPath -Raw | ConvertFrom-Json
        $s.env.PSObject.Properties["UE_INSTALL_LOCATION"] | Should -BeNullOrEmpty
        $s.env.UE_PATH | Should -Be "C:\Engines\UnrealEngine\UE_5.8"
        $s.env.PATH | Should -Match "/c/Engines/UnrealEngine/UE_5.8/"
        $s.env.CUSTOM_KEEP | Should -Be "untouched"
        $s.permissions.allow[0] | Should -Be 'Read(//G/Engines/UnrealEngine-5.8/Engine/Source/**)'
        $s.permissions.additionalDirectories -contains "C:/Engines/UnrealEngine/UE_5.8" |
            Should -BeTrue
        $s.unknownTopLevel.keep | Should -BeTrue

        $m = Get-Content $script:McpPath -Raw | ConvertFrom-Json
        $m.mcpServers.'unreal-mcp'.url | Should -Be 'http://127.0.0.1:8000/mcp'
    }

    It "is idempotent (second run changes nothing)" {
        Invoke-MachineSync $script:SettingsPath $script:McpPath | Out-Null
        $r2 = Invoke-MachineSync $script:SettingsPath $script:McpPath
        $r2.Changed.Count | Should -Be 0 `
            -Because ($r2 | ConvertTo-Json -Depth 8 -Compress)
    }

    It "retires only the two project-local editor bridges" {
        Set-Content $script:McpPath '{"mcpServers":{"blueprint-mcp":{},"ue-mcp":{},"docs":{"args":["C:/Engines/UnrealEngine/UE_5.7"]},"unreal-mcp":{"type":"http","url":"http://127.0.0.1:8042/mcp"}}}'
        Set-Content $script:SettingsPath '{"enabledMcpjsonServers":["docs","ue-mcp","unreal-mcp"],"disabledMcpjsonServers":["blueprint-mcp","archive"],"permissions":{"allow":["mcp__blueprint-mcp__*","mcp__ue-mcp__query","mcp__ue-mcp-docs__read","Bash(echo ue-mcp)"],"deny":["mcp__ue_mcp__write","mcp__docs__write"]}}'
        $result = Invoke-MachineSync $script:SettingsPath $script:McpPath
        $result.Blockers.Count | Should -Be 0
        $servers = (Get-Content $script:McpPath -Raw | ConvertFrom-Json).mcpServers
        ($servers.PSObject.Properties.Name -join ',') | Should -Be 'docs,unreal-mcp'
        $servers.docs.args[0] | Should -BeExactly 'C:/Engines/UnrealEngine/UE_5.7'
        $servers.'unreal-mcp'.url | Should -Be 'http://127.0.0.1:8042/mcp'
        $settings = Get-Content $script:SettingsPath -Raw | ConvertFrom-Json
        ($settings.enabledMcpjsonServers -join ',') | Should -Be 'docs,unreal-mcp'
        ($settings.disabledMcpjsonServers -join ',') | Should -Be 'archive'
        ($settings.permissions.allow -join ',') | Should -Be 'mcp__ue-mcp-docs__read,Bash(echo ue-mcp)'
        ($settings.permissions.deny -join ',') | Should -Be 'mcp__docs__write'
        (Invoke-MachineSync $script:SettingsPath $script:McpPath).Changed.Count | Should -Be 0
    }

    It "replaces a legacy-only route from the native project template" {
        Set-Content $script:McpPath '{"mcpServers":{"ue-mcp":{"command":"node"}}}'
        Set-Content $script:SettingsPath '{"enabledMcpjsonServers":["ue-mcp"]}'
        $result = Invoke-MachineSync $script:SettingsPath $script:McpPath
        $result.Blockers.Count | Should -Be 0
        $servers = (Get-Content $script:McpPath -Raw | ConvertFrom-Json).mcpServers
        $servers.PSObject.Properties.Name | Should -Be 'unreal-mcp'
        $servers.'unreal-mcp'.type | Should -Be 'http'
        $servers.'unreal-mcp'.url | Should -Be 'http://127.0.0.1:8000/mcp'
        (Get-Content $script:SettingsPath -Raw | ConvertFrom-Json).enabledMcpjsonServers | Should -Be 'unreal-mcp'
    }

    It "preserves an explicit project opt-out of the native route" {
        Set-Content $script:McpPath '{"mcpServers":{"ue-mcp":{}}}'
        Set-Content $script:SettingsPath '{"enabledMcpjsonServers":["ue-mcp"],"disabledMcpjsonServers":["unreal-mcp"]}'
        $result = Invoke-MachineSync $script:SettingsPath $script:McpPath
        $result.Blockers.Count | Should -Be 0
        $settings = Get-Content $script:SettingsPath -Raw | ConvertFrom-Json
        $settings.enabledMcpjsonServers.Count | Should -Be 0
        $settings.disabledMcpjsonServers | Should -Be 'unreal-mcp'
    }

    It "creates a one-time backup" {
        Invoke-MachineSync $script:SettingsPath $script:McpPath | Out-Null
        Test-Path "$($script:SettingsPath).engine-sync.bak" | Should -BeTrue
        (Get-Content "$($script:SettingsPath).engine-sync.bak" -Raw) |
            Should -Match "UE_INSTALL_LOCATION"
    }

    It "does NOT partially write when one file is invalid JSON" {
        Set-Content $script:McpPath -Value "{ this is not json"
        $before = Get-Content $script:SettingsPath -Raw
        $r = Invoke-MachineSync $script:SettingsPath $script:McpPath
        $r.Blockers.Count | Should -BeGreaterThan 0
        (Get-Content $script:SettingsPath -Raw) | Should -Be $before
    }

    It "preserves an unrelated unrecognized grant" {
        $s = Get-Content $script:SettingsPath -Raw | ConvertFrom-Json
        $s.permissions.additionalDirectories += "D:/WeirdPlace/UE_5.7"
        Set-Content $script:SettingsPath ($s | ConvertTo-Json -Depth 16)
        $r = Invoke-MachineSync $script:SettingsPath $script:McpPath
        $r.Blockers.Count | Should -Be 0
        $result = Get-Content $script:SettingsPath -Raw | ConvertFrom-Json
        $result.permissions.additionalDirectories |
            Should -Contain "D:/WeirdPlace/UE_5.7"
    }
}

Describe "combined machine-local transaction" {
    It "uses the selected engine's SDK in VS Code and preserves other settings" {
        $root = Join-Path $TestDrive 'ide'
        $engine = Join-Path $root 'Selected Engine'
        $batch = Join-Path $engine 'Engine\Build\BatchFiles'
        $sdk = Join-Path $engine 'Engine\Binaries\ThirdParty\DotNet\12.3\win-x64'
        $configDir = Join-Path $root 'scripts\config'
        $ide = Join-Path $root '.vscode'
        New-Item -ItemType Directory -Path $batch, $sdk, $configDir, $ide -Force | Out-Null
        Copy-Item (Join-Path $script:RepoRoot 'scripts\config\Resolve-UEConfig.ps1') $configDir
        Set-Content (Join-Path $configDir 'ue_path.conf') "UE_PATH=$engine"
        Set-Content (Join-Path $batch 'GetDotnetPath.bat') '@set "DOTNET_ROOT=%~dp0..\..\Binaries\ThirdParty\DotNet\12.3\win-x64"'
        $hostExe = Join-Path $sdk 'dotnet.exe'
        $settings = Join-Path $ide 'settings.json'
        $old = 'C:\Old Engine'
        @{ host = "$old\Engine\Binaries\ThirdParty\DotNet\8.0.300\win-x64\dotnet.exe"; other = 'D:\MySdk' } |
            ConvertTo-Json | Set-Content $settings
        $command = Join-Path $script:SetupDir 'setup_ue_env.ps1'
        $options = @('-ProjectRoot', $root, '-ConfigDir', $configDir, '-EnvScope', 'Process', '-PreviousLauncherRoot', $old)
        $before = [IO.File]::ReadAllText($settings)
        # A selected SDK without its executable must fail before rewriting any config.
        $previousErrorAction = $ErrorActionPreference
        try {
            $ErrorActionPreference = 'Continue'
            $output = & powershell.exe -NoProfile -File $command @options 2>&1
            $refused = $LASTEXITCODE
        } finally { $ErrorActionPreference = $previousErrorAction }
        $refused | Should -Not -Be 0
        ($output -join ' ') | Should -Match 'Invalid bundled'
        [IO.File]::ReadAllText($settings) | Should -BeExactly $before

        Set-Content $hostExe 'fixture'
        & powershell.exe -NoProfile -File $command @options | Out-Null
        $LASTEXITCODE | Should -Be 0
        $after = Get-Content $settings -Raw | ConvertFrom-Json
        $after.host | Should -BeExactly '${env:UE_PATH}\Engine\Binaries\ThirdParty\DotNet\12.3\win-x64\dotnet.exe'
        $after.other | Should -BeExactly 'D:\MySdk'
    }

    It "preflights VS Code before changing JSON or environment" {
        $root = Join-Path $TestDrive "combined"
        $configDir = Join-Path $root "scripts\config"
        $vsCodeDir = Join-Path $root ".vscode"
        New-Item -ItemType Directory -Path $configDir, $vsCodeDir -Force |
            Out-Null
        Copy-Item (Join-Path $script:RepoRoot `
            "scripts\config\Resolve-UEConfig.ps1") $configDir
        Set-Content (Join-Path $configDir "ue_path.conf") `
            "UE_PATH=$script:NewL"
        $settings = Join-Path $root "settings.local.json"
        $mcp = Join-Path $root "mcp.json"
        $launch = Join-Path $vsCodeDir "launch.json"
        Set-Content $settings '{"env":{"UE_PATH":"C:/Engines/UnrealEngine/UE_5.7"}}'
        Set-Content $mcp '{"mcpServers":{}}'
        Set-Content $launch `
            '{"configurations":[{"program":"C:/Engines/UnrealEngine/UE_5.7/Editor.exe"}]}'
        $settingsBefore = Get-Content $settings -Raw
        (Get-Item $launch).IsReadOnly = $true
        $previousErrorAction = $ErrorActionPreference
        try {
            # This child is expected to emit stderr and exit 1. Capture that
            # evidence even when the aggregate runner uses Stop globally.
            $ErrorActionPreference = "Continue"
            $out = & powershell.exe -NoProfile -ExecutionPolicy Bypass `
                -File (Join-Path $script:SetupDir "setup_ue_env.ps1") `
                -EnvScope Process -ConfigDir $configDir -ProjectRoot $root `
                -SettingsPath $settings -McpPath $mcp `
                -PreviousLauncherRoot $script:PreviousL 2>&1
            $exitCode = $LASTEXITCODE
        } finally {
            $ErrorActionPreference = $previousErrorAction
            (Get-Item $launch).IsReadOnly = $false
        }

        $exitCode | Should -Be 1
        ($out -join "`n") | Should -Match "read-only"
        (Get-Content $settings -Raw) | Should -Be $settingsBefore
    }
}

Describe "stale-cache recovery E2E (resolver fails -> setup repairs -> resolver passes)" {
    It "full cycle in a child powershell against the real repo conf" {
        $envPs1 = Join-Path $script:RepoRoot "scripts\config\env.ps1"
        $setup = Join-Path $script:SetupDir "setup_ue_env.ps1"
        $tmp = Join-Path $TestDrive "e2e"
        New-Item -ItemType Directory -Path $tmp | Out-Null
        Set-Content (Join-Path $tmp "settings.local.json") '{"env":{}}'
        Set-Content (Join-Path $tmp "mcp.json") '{"mcpServers":{}}'

        $scriptBlock = @"
`$Env:UE_PATH = 'C:\Stale\UE_9.9'
`$r1 = powershell.exe -NoProfile -ExecutionPolicy Bypass -File '$envPs1' 2>&1
`$rc1 = `$LASTEXITCODE
try {
    & '$setup' -EnvScope Process -SettingsPath '$tmp\settings.local.json' -McpPath '$tmp\mcp.json' -SkipVsCode | Out-Null
    `$rc2 = 0
} catch { `$rc2 = 1 }
`$r3 = powershell.exe -NoProfile -ExecutionPolicy Bypass -File '$envPs1' 2>&1
`$rc3 = `$LASTEXITCODE
Write-Output "RC1=`$rc1 RC2=`$rc2 RC3=`$rc3"
"@
        $out = powershell.exe -NoProfile -ExecutionPolicy Bypass -Command $scriptBlock
        $joined = ($out -join " ")
        $joined | Should -Match "RC1=1"  # stale env -> resolver hard fail
        $joined | Should -Match "RC2=0"  # setup repairs despite stale env
        $joined | Should -Match "RC3=0"  # resolver passes afterwards
    }
}
