BeforeAll {
    $unit = (Resolve-Path "$PSScriptRoot/..").Path
    $repo = (Resolve-Path "$unit/../../../..").Path
    $scratch = Join-Path $repo ('tmp/test/session/' + [guid]::NewGuid().ToString('N'))
    $fixture = Join-Path $scratch 'scripts/ue/test/unit'
    $state = Join-Path $scratch 'scripts/ue/artifacts/persistent'
    New-Item -ItemType Directory -Force $fixture, $state | Out-Null
    Copy-Item "$unit/*.ps1" $fixture
    $exe = Join-Path $scratch 'UnrealEditor-Unrelated.exe'
    Copy-Item "$env:SystemRoot/System32/ping.exe" $exe
    $testName = 'Project.World.Realization.Verify.BaselineRules'
}

Describe 'Persistent editor ownership' {
    It 'refuses a foreign MCP listener before launching an editor or probing the operator' {
        $config = New-Item -ItemType Directory -Force "$scratch/scripts/config"
        $update = New-Item -ItemType Directory -Force "$scratch/scripts/ue/update"
        Copy-Item "$unit/../../update/probe_unreal_mcp.py" $update.FullName
        Set-Content "$config/Resolve-UEConfig.ps1" 'function Resolve-UEConfig { @{UE_PATH = $PSScriptRoot} }'
        $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
        $listener.Start()
        try {
            $url = "http://127.0.0.1:$($listener.LocalEndpoint.Port)/mcp"
            @{mcpServers=@{'unreal-mcp'=@{type='http';url=$url}}} | ConvertTo-Json -Depth 4 |
                Set-Content -Encoding ascii "$scratch/.mcp.json"
            $result = & "$fixture/persistent_editor_start.ps1" -Mcp 3>&1
            $LASTEXITCODE | Should -Be 2
            "$result" | Should -Match 'Leaving the listener untouched'
            $listener.Pending() | Should -BeFalse
            Test-Path "$state/editor.pid" | Should -BeFalse
        } finally { $listener.Stop() }
    }

    It 'leaves a foreign editor and its command untouched even when a stale PID points at it' {
        $sentinel = Start-Process -FilePath $exe -ArgumentList '-t 127.0.0.1' -WindowStyle Hidden -PassThru
        try {
            Set-Content "$state/editor.pid" $sentinel.Id
            Set-Content "$state/command.txt" 'protected'
            & powershell.exe -NoProfile -File "$fixture/persistent_editor_stop.ps1" *> "$scratch/stop.log"
            $sentinel.HasExited | Should -BeFalse
            $LASTEXITCODE | Should -Not -Be 0
            Get-Content "$state/command.txt" | Should -Be 'protected'
        } finally {
            if (!$sentinel.HasExited) { $sentinel.Kill(); $sentinel.WaitForExit(5000) | Out-Null }
            $sentinel.Dispose()
        }
    }
}

Describe 'Session serialization and freshness' {
    BeforeEach {
        . "$fixture/persistent_editor_session.ps1"
        $prefix = Join-Path $state ([guid]::NewGuid().ToString('N'))
        $session = [pscustomobject]@{Prefix=$prefix; Process=(Get-Process -Id $PID)}
        Set-Content $sessionLog 'stale terminal'
    }

    It 'refuses a second client while the first holds the lock' {
        $lock = Enter-ProjectTestSession
        try { { Enter-ProjectTestSession } | Should -Throw }
        finally { $lock.Dispose() }
        (Enter-ProjectTestSession).Dispose()
    }

    It 'cannot overwrite an unclaimed command' {
        Set-Content "$prefix.command" 'first'
        { Send-ProjectEditorCommand $session 'second' } | Should -Throw
        Get-Content "$prefix.command" | Should -Be 'first'
    }

    It 'refuses Live Coding before dispatch when another editor is open' {
        Mock Get-Process { [pscustomobject]@{ Id = $PID + 1; ProcessName = 'UnrealEditor' } }
        { Invoke-ProjectLiveCoding $session 1 } | Should -Throw '*another editor*'
        Test-Path "$prefix.command" | Should -BeFalse
        Test-Path "$prefix.pending" | Should -BeFalse
    }

    It 'quarantines interrupted work and never accepts a previous terminal' {
        { Invoke-ProjectEditorRequest $session 'first' 'terminal' 1 } | Should -Throw '*timeout*'
        Remove-Item -LiteralPath "$prefix.command"
        { Invoke-ProjectEditorRequest $session 'second' 'terminal' 1 } | Should -Throw
        Test-Path "$prefix.command" | Should -BeFalse
        Test-Path "$prefix.pending" | Should -BeTrue
    }

    It 'distinguishes process exit from a completed test' {
        $session.Process = [pscustomobject]@{HasExited=$true}
        { Invoke-ProjectEditorRequest $session 'first' 'terminal' 1 } | Should -Throw '*exited*'
    }
}

Describe 'Automation census' {
    BeforeAll {
        . "$unit/test_census.ps1"
        $discovery = "Found 1 automation tests based on '^$testName$'"
        $start = "Test Started. Name={BaselineRules} Path={$testName}"
        $pass = "Test Completed. Result={Success} Name={BaselineRules} Path={$testName}"
        $queue = "LogAutomationCommandLine: Display: ...Automation Test Queue Empty 1 tests performed.`n"
        $valid = @($discovery,$start,$pass,$queue) -join "`n"
    }

    It 'accepts the exact completed test and distinguishes an assertion failure' {
        (Get-ProjectTestResult $valid -ExpectedTestNames $testName -Warm 6>$null) | Should -Be 0
        (Get-ProjectTestResult ($valid.Replace('Success','Fail')) -ExpectedTestNames $testName -Warm 6>$null) | Should -Be 1
    }

    It 'rejects malformed or mismatched evidence' {
        foreach ($sample in @(
            $valid.Replace($testName, $testName + 'Other'),
            $valid.Replace($start,''),
            $valid.Replace($pass,''),
            $valid.Replace($pass, "$pass`n$pass"),
            $valid.Replace($discovery, "$discovery`n$discovery"),
            $valid.Replace('1 tests', '2 tests'),
            $valid.Replace('Found 1', 'Found 2'),
            $valid.TrimEnd(),
            $valid.Replace($queue,''),
            "$discovery`n$pass`n$start`n$queue"
        )) {
            (Get-ProjectTestResult $sample -ExpectedTestNames $testName -Warm 6>$null) | Should -Be 2
        }
    }

    It 'preserves cold process status, expected IDs and required markers' {
        (Get-ProjectTestResult $valid 0 @($testName) @('BaselineRules') 6>$null) | Should -Be 0
        (Get-ProjectTestResult $valid 0 @('Different.Test') 6>$null) | Should -Be 2
        (Get-ProjectTestResult $valid 0 @($testName) @('absent marker') 6>$null) | Should -Be 2
        (Get-ProjectTestResult $valid 9 6>$null) | Should -Be 3
        (Get-ProjectTestResult ($valid.Replace('Success','Fail')) 9 6>$null) | Should -Be 3
    }

    It 'requires the selected set even when the queue and discovery counts agree' {
        . "$unit/Test-FilterShape.ps1"
        $other = 'Project.World.Realization.Verify.BuildingMassing'
        $names = @(Get-ProjectAnchoredTestNames ('^' + $other + '$+^' + $testName + '$'))
        $names.Count | Should -Be 2
        $events = @($discovery.Replace('Found 1','Found 2'),$start,$pass,
            $start.Replace($testName,$other),$pass.Replace($testName,$other),$queue.Replace('1 tests','2 tests')) -join "`n"
        (Get-ProjectTestResult $events -ExpectedTestNames $names -Warm 6>$null) | Should -Be 0
        (Get-ProjectTestResult ($events.Replace($other,'Other')) -ExpectedTestNames $names -Warm 6>$null) | Should -Be 2
        (Get-ProjectTestResult ($events.Replace('Success','Fail')) -ExpectedTestNames $names -Warm 6>$null) | Should -Be 1
        (Get-ProjectTestResult $valid -ExpectedTestNames $names 6>$null) | Should -Be 2
        @(Get-ProjectAnchoredTestNames '^Project.Test.One$+Project.Other').Count | Should -Be 0
    }
}

Describe 'Explicit failure rerun' {
    It 'anchors both failed paths and ignores the shutdown queue' {
        $log = Join-Path $scratch 'two.log'
        $other = $testName + 'Extended'
        @(
            "Test Completed. Result={Fail} Name={First} Path={$testName}"
            "Test Completed. Result={Fail} Name={Second} Path={$other}"
            'Automation Test Queue Empty 2 tests performed.'
            'Automation Test Queue Empty 0 tests performed.'
        ) | Set-Content $log
        Set-Content "$fixture/iterate.ps1" 'param($TestFilter,$Mode,$TimeoutSeconds,$CompileMode) $TestFilter; exit 0'
        $filter = & "$fixture/rerun_failed.ps1" -LogPath $log 6>$null
        $filter.Split('+') | Should -Contain ('^' + $testName + '$')
        $filter.Split('+') | Should -Contain ('^' + $other + '$')
    }
}

Describe 'Automatic editor reuse' {
    BeforeEach {
        $route = Join-Path $scratch ([guid]::NewGuid().ToString('N'))
        $runner = Join-Path $route 'test/unit'
        New-Item -ItemType Directory -Force $runner, "$route/standalone" | Out-Null
        Copy-Item "$unit/*.ps1" $runner
        $priorCold = $env:ALIS_NO_PERSISTENT_EDITOR
        $env:ALIS_NO_PERSISTENT_EDITOR = '0'
        Set-Content "$runner/owned_test_process.ps1" 'function Assert-ProjectColdTestAvailable { throw "cold blocked" }'
        Set-Content "$runner/Test-FilterShape.ps1" @'
function Test-ExactFilter { param($Filter) @{IsExact=$Filter -eq "Project.Exact"} }
function Write-BroadFilterRejection {}
'@
        Set-Content "$route/standalone/build.ps1" 'Add-Content "$PSScriptRoot/../calls" build; exit 0'
        Set-Content "$runner/test_census.ps1" 'function Get-ProjectTestResult { return 0 }'
        Set-Content "$runner/persistent_editor_session.ps1" @'
$root = "$PSScriptRoot/../.."
$sessionPid = "$root/ready"
function Enter-ProjectTestSession { [IO.File]::Open("$root/lock",'OpenOrCreate','ReadWrite','None') }
function Get-ProjectTestSession {
    param($Map,[switch]$NoRHI)
    if (Test-Path $sessionPid) {
        if ((Get-Content $sessionPid) -ne "$NoRHI") { throw 'incompatible' }
        @{Process=@{Id=42}}
    }
}
function Start-ProjectTestSession {
    param($Map,[switch]$NoRHI)
    Add-Content "$root/calls" start
    Set-Content $sessionPid "$NoRHI"
    Get-ProjectTestSession -NoRHI:$NoRHI
}
function Invoke-ProjectLiveCoding { Add-Content "$root/calls" live }
function Invoke-ProjectEditorRequest { Add-Content "$root/calls" run; 'ok' }
function Complete-ProjectEditorRequest {}
'@
    }
    AfterEach { $env:ALIS_NO_PERSISTENT_EDITOR = $priorCold }

    It 'refuses a partial exact gate even when the discovered subset passed' {
        Copy-Item "$unit/test_census.ps1","$unit/Test-FilterShape.ps1" $runner -Force
        Add-Content "$runner/persistent_editor_session.ps1" @'
$sessionProject = "$root/fixture.uproject"
function Get-ProjectTestEditor { 'fixture.exe' }
function Invoke-ProjectEditorRequest {
    Add-Content "$root/calls" run
    @(
        'Found 1 automation tests based on a filter'
        'Test Started. Name={One} Path={Project.Test.Gate.One}'
        'Test Completed. Result={Success} Name={One} Path={Project.Test.Gate.One}'
        "LogAutomationCommandLine: Display: ...Automation Test Queue Empty 1 tests performed.`n"
    ) -join "`n"
}
'@
        $filter = '^Project.Test.Gate.One$+^Project.Test.Gate.Two$'
        & "$runner/iterate.ps1" -Mode Gate -TestFilter $filter -CompileMode None
        $LASTEXITCODE | Should -Be 2
        (Get-Content "$route/calls") -join ',' | Should -Be 'start,run'

        Set-Content "$runner/owned_test_process.ps1" @'
function Assert-ProjectColdTestAvailable {}
function Invoke-ProjectOwnedTestProcess {
    param($LogPath,$StartInfo)
    Set-Content "$root/arguments" $StartInfo.Arguments
    Invoke-ProjectEditorRequest | Set-Content $LogPath
    @{ExitCode=0;ProcessDeadlineMissed=$false;InfrastructureError=''}
}
'@
        & "$runner/run_cpp_tests_safe.ps1" -Mode Gate -TestFilter $filter -LogDirectory "$route/logs"
        $LASTEXITCODE | Should -Be 2
        Test-Path "$route/logs/tests.log" | Should -BeTrue
        (Get-Content "$route/arguments").Contains("-ExecCmds=`"Automation RunTests $filter; Quit`"") | Should -BeTrue

        & "$runner/run_cpp_tests_safe.ps1" -Mode Gate -TestFilter $filter -LogDirectory "$route/local" -LocalWorker -UseTestExitOnly
        $LASTEXITCODE | Should -Be 2
        (Get-Content "$route/arguments").Contains("-ExecCmds=`"Automation Now; RunTests $filter`"") | Should -BeTrue
    }

    It 'submits one explicit rendered batch and checks its exact IDs' {
        Copy-Item "$unit/Test-FilterShape.ps1" $runner -Force
        Add-Content "$runner/Test-FilterShape.ps1" @'
function Get-TestSourceBlob { '"Project.Test.Gate.One" "Project.Test.Gate.Two"' }
'@
        Add-Content "$runner/persistent_editor_session.ps1" @'
function Invoke-ProjectEditorRequest {
    param($session,$commands)
    Add-Content "$root/calls" $commands[1]
    'ok'
}
'@
        Set-Content "$runner/test_census.ps1" @'
function Get-ProjectTestResult {
    param($LogContent,$ExpectedTestNames,[switch]$Warm)
    Add-Content "$root/calls" ($ExpectedTestNames -join ',')
    return 0
}
'@
        & "$runner/iterate.ps1" -Mode Gate -ExactTests Project.Test.Gate.One,Project.Test.Gate.Two -CompileMode None
        $LASTEXITCODE | Should -Be 0
        (Get-Content "$route/calls") -join '|' | Should -Be 'start|Automation Now; RunTests ^Project.Test.Gate.One$+^Project.Test.Gate.Two$|Project.Test.Gate.One,Project.Test.Gate.Two'
    }

    It 'refuses ambiguous batches before acquiring the session or building' {
        foreach ($request in @(
            @{ExactTests=@('Project.Exact')},
            @{ExactTests=@('Project.Exact','Project.Exact');Mode='Gate'},
            @{ExactTests=@('Project.Exact','Unknown');Mode='Gate'},
            @{ExactTests=@('Project.Exact');Mode='Gate';Tags='Fast'},
            @{ExactTests=@('Project.Exact');Mode='Gate';TestFilter='Project'},
            @{ExactTests=@();Mode='Gate'},
            @{ExactTests=@('Project.Exact');Mode='Gate';NoRHI=$true}
        )) {
            & "$runner/iterate.ps1" @request 3>$null
            $LASTEXITCODE | Should -Be 2
            Test-Path "$route/lock" | Should -BeFalse
            Test-Path "$route/calls" | Should -BeFalse
        }
    }

    It 'starts once for verified binaries and never replaces an incompatible session' {
        & "$runner/run_single.ps1" Project.Exact
        $LASTEXITCODE | Should -Be 0
        & "$runner/run_single.ps1" Project.Exact
        $LASTEXITCODE | Should -Be 0
        & "$runner/run_single.ps1" Project.Exact -NoRHI 3>$null
        $LASTEXITCODE | Should -Be 2
        (Get-Content "$route/calls") -join ',' | Should -Be 'start,run,run'
    }

    It 'builds before the first Auto request and uses Live Coding only on reuse' {
        Set-Content "$runner/owned_test_process.ps1" 'function Assert-ProjectColdTestAvailable {}'
        & "$runner/iterate.ps1" -TestFilter Project.Exact
        $LASTEXITCODE | Should -Be 0
        & "$runner/iterate.ps1" -TestFilter Project.Exact
        $LASTEXITCODE | Should -Be 0
        (Get-Content "$route/calls") -join ',' | Should -Be 'build,start,run,live,run'
    }

    It 'leaves no editor after a failed initial build' {
        Set-Content "$runner/owned_test_process.ps1" 'function Assert-ProjectColdTestAvailable {}'
        Set-Content "$route/standalone/build.ps1" 'exit 1'
        & "$runner/iterate.ps1" -TestFilter Project.Exact 3>$null
        $LASTEXITCODE | Should -Be 5
        Test-Path "$route/ready" | Should -BeFalse
    }

    It 'preserves cold evidence requirements even with a ready session' {
        Set-Content "$route/ready" False
        & "$runner/run_cpp_tests_safe.ps1" -TestFilter Project.Exact -LogDirectory "$route/logs" 3>$null
        $LASTEXITCODE | Should -Be 2
        Test-Path "$route/calls" | Should -BeFalse
    }

    It 'rejects invalid filters, explicit Live Coding without a session and forced cold work before startup' {
        & "$runner/iterate.ps1" -TestFilter Project 3>$null
        $LASTEXITCODE | Should -Be 2
        & "$runner/iterate.ps1" -TestFilter Project.Exact -CompileMode LiveCoding 3>$null
        $LASTEXITCODE | Should -Be 2
        $env:ALIS_NO_PERSISTENT_EDITOR = '1'
        & "$runner/iterate.ps1" -TestFilter Project.Exact 3>$null
        $LASTEXITCODE | Should -Be 2
        Test-Path "$route/calls" | Should -BeFalse
    }
}

Describe 'Development dispatch' {
    It 'lets inventory use the shared editor without forcing a startup map' {
        $ui = Join-Path $scratch 'inventory/scripts/ue/test/ui'
        $runner = Join-Path $ui '../unit'
        New-Item -ItemType Directory -Force $ui, $runner | Out-Null
        Copy-Item "$unit/../ui/check_inventory_layout.ps1" $ui
        Set-Content "$runner/run_single.ps1" @'
[CmdletBinding()]
param([string]$TestFilter, [int]$TimeoutSeconds)
Set-Content "$PSScriptRoot/dispatch" "$TestFilter $TimeoutSeconds"
exit 3
'@
        & "$ui/check_inventory_layout.ps1" -Scenario Hands -TimeoutSeconds 42
        $LASTEXITCODE | Should -Be 3
        Get-Content "$runner/dispatch" | Should -Be 'ProjectIntegrationTests.UI.Layout.InventoryHands.DumpTree 42'
    }

    It 'returns the first assertion failure without dispatching a second time' {
        $runner = Join-Path $scratch 'dispatch'
        New-Item -ItemType Directory $runner | Out-Null
        Copy-Item "$unit/iterate.ps1" $runner
        Set-Content "$runner/run_cpp_tests_safe.ps1" 'Add-Content "$PSScriptRoot/calls" "run"; exit 1'
        & "$runner/iterate.ps1" -TestFilter $testName -CompileMode None
        $LASTEXITCODE | Should -Be 1
        @(Get-Content "$runner/calls").Count | Should -Be 1
    }

    It 'refuses a tag or a broad gate in rendering-independent mode' {
        & "$unit/iterate.ps1" -Mode Gate -Tags Fast -NoRHI 3>$null
        $LASTEXITCODE | Should -Be 2
        & "$unit/iterate.ps1" -Mode Gate -TestFilter Project.World -NoRHI 3>$null
        $LASTEXITCODE | Should -Be 2
    }
}
