# UE C++ Unit Tests - Safe Wrapper (No Editor UI Required)
# Usage: .\run_cpp_tests_safe.ps1 -TestFilter "Project.World.Realization.Verify.BaselineRules"
# For integration tests needing a world: -Map "/MainMenuWorld/Maps/MainMenu_Persistent"

param(
    [string]$TestFilter = "Project.*",  # Test name pattern
    [string]$Map = "",  # Optional map to load (required for integration tests needing a world)
    [switch]$NoRHI = $false,  # Use -NullRHI (headless, no GPU). Disable for tests needing a world.
    [switch]$Game = $false,  # Run in standalone game mode (creates real game world)
    [int]$TimeoutSeconds = 120,  # 2 minutes
    [string]$ExtraArgs = "",  # Additional command-line args (e.g. -ProjectSkipFrontEnd)
    [string]$LogDirectory = "",  # Caller-owned scratch for cold-run evidence.
    [string]$PreExecCmds = "",  # Console commands to run before Automation RunTests
    [string[]]$RequiredLogPatterns = @(),  # Regex markers that must appear in the cold-run log
    [string[]]$ExpectedTestNames = @(),  # Exact test paths expected to start and complete
    [switch]$UseTestExitOnly = $false,  # Omit Quit from ExecCmds; rely on -testexit sentinel only
    [ValidateSet("Dev", "Gate")]
    [string]$Mode = "Dev",  # Dev (default) rejects broad filters; Gate accepts them (CI/end-of-slice).
    [switch]$AllowBroadFilter,
    [ValidateSet('None','Auto','LiveCoding')][string]$CompileMode = 'None',
    [int]$LiveCodingTimeoutSeconds = 60,
    [string]$Tags = '',
    [switch]$LocalWorker
)

$ErrorActionPreference = "Stop"

. "$PSScriptRoot/persistent_editor_session.ps1"
$requiresCold = $env:ALIS_NO_PERSISTENT_EDITOR -eq '1' -or $Game -or $ExtraArgs -or $LogDirectory -or
    $PreExecCmds -or $UseTestExitOnly -or $RequiredLogPatterns.Count -or $ExpectedTestNames.Count
if (!$requiresCold) {
    $warm = @{
        TestFilter = $TestFilter; TagExpression = $Tags; Mode = $Mode; AllowBroadFilter = $AllowBroadFilter
        Map = $Map; NoRHI = $NoRHI; TimeoutSeconds = $TimeoutSeconds; CompileMode = $CompileMode
        LiveCodingTimeoutSeconds = $LiveCodingTimeoutSeconds
    }
    & "$PSScriptRoot/persistent_editor_run.ps1" @warm
    exit $LASTEXITCODE
}
if ($Tags -or $CompileMode -eq 'LiveCoding') {
    Write-Warning 'Tag runs and explicit Live Coding require a compatible persistent editor.'
    exit 2
}
. "$PSScriptRoot/Test-FilterShape.ps1"
$exact = $Mode -eq 'Dev' -and !$AllowBroadFilter
if ($exact) {
    $shape = Test-ExactFilter -Filter $TestFilter
    if (!$shape.IsExact) {
        Write-BroadFilterRejection -Filter $TestFilter -Reason $shape.Reason -Example $shape.Example -ScriptName 'run_cpp_tests_safe.ps1'
        exit 2
    }
    if (!$ExpectedTestNames.Count) { $ExpectedTestNames = @($TestFilter) }
} elseif (!$ExpectedTestNames.Count) {
    $ExpectedTestNames = @(Get-ProjectAnchoredTestNames -Filter $TestFilter)
}
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$stepN = $env:OVERNIGHT_STEP
if (-not $stepN) { $stepN = "manual" }
$logDir = Join-Path $root "artifacts\overnight\step-$stepN"
if ($LogDirectory) { $logDir = [IO.Path]::GetFullPath($LogDirectory) }
New-Item -Force -ItemType Directory -Path $logDir | Out-Null

$startTime = Get-Date
$warnThresholdSeconds = 60  # Warn if test takes longer than this

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "UE C++ Unit Tests (Safe)" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "TestFilter: $TestFilter"
if ($Map) { Write-Host "Map:        $Map" -ForegroundColor Gray }
Write-Host "NullRHI:    $NoRHI" -ForegroundColor $(if ($NoRHI) { "Gray" } else { "Yellow" })
if ($Game) { Write-Host "Mode:       GAME (standalone)" -ForegroundColor Green }
Write-Host "Timeout:    $TimeoutSeconds seconds"
Write-Host "WarnAfter:  $warnThresholdSeconds seconds"
if ($ExpectedTestNames.Count -gt 0) {
    Write-Host "Expected:   $($ExpectedTestNames.Count) exact test(s)" -ForegroundColor Gray
}
if ($RequiredLogPatterns.Count -gt 0) {
    Write-Host "Markers:    $($RequiredLogPatterns.Count) required log pattern(s)" -ForegroundColor Gray
}
Write-Host "LogDir:     $logDir"
Write-Host "Started:    $($startTime.ToString('HH:mm:ss'))"
Write-Host ""

$lock = Enter-ProjectTestSession
try {
    # Step 1: Refuse incompatible pre-existing processes without changing them.
    Write-Host "[1/4] Checking cold-run availability..." -ForegroundColor Yellow
    . (Join-Path $PSScriptRoot 'owned_test_process.ps1')
    try { Assert-ProjectColdTestAvailable }
    catch { Write-Warning $_.Exception.Message; exit 2 }
    Write-Host "  Done" -ForegroundColor Green

    if ($CompileMode -eq 'Auto') {
        & "$PSScriptRoot/../../standalone/build.ps1"
        if ($LASTEXITCODE -ne 0) { Write-Warning 'Build failed. Refusing stale binaries.'; exit 5 }
    }

    # Step 2: Run tests via UnrealEditor-Cmd (headless, no UI)
    Write-Host "[2/4] Running C++ unit tests (headless)..." -ForegroundColor Yellow

    $editorCmdPath = Get-ProjectTestEditor
    $projectRoot = Split-Path $sessionProject
    $projectPath = $sessionProject
    $testLog = Join-Path $logDir "tests.log"

    # UnrealEditor-Cmd runs tests without UI
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $editorCmdPath
    $mapArg = if ($Map) { " `"$Map`"" } else { "" }
    $rhiArg = if ($NoRHI) { " -NullRHI" } else { "" }
    $offscreenArg = if ($NoRHI) { "" } else { " -RenderOffScreen" }
    $gameArg = if ($Game) { " -game" } else { "" }
    $extraArg = if ($ExtraArgs) { " $ExtraArgs" } else { "" }
    $selector = if ($exact) { '^' + $TestFilter + '$' } else { $TestFilter }
    # Now skips the discovery delay for an in-process worker. UE still gates on editor readiness.
    $automationCmds = if ($LocalWorker) { "Automation Now; RunTests $selector" } else { "Automation RunTests $selector" }
    if (!$UseTestExitOnly) { $automationCmds += '; Quit' }
    $execCmds = if ($PreExecCmds) { "$PreExecCmds, $automationCmds" } else { $automationCmds }
    $psi.Arguments = "`"$projectPath`"$mapArg$gameArg -ExecCmds=`"$execCmds`" -unattended -nopause$rhiArg$offscreenArg -nosplash -nosound -log -stdout -FullStdOutLogOutput -testexit=`"Automation Test Queue Empty`"$extraArg"
    $psi.UseShellExecute = $false
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.CreateNoWindow = $true

    $processScratch = Join-Path $projectRoot ('tmp/test/native_process_owner/' + [guid]::NewGuid().ToString('N'))
    $execution = Invoke-ProjectOwnedTestProcess -StartInfo $psi -TimeoutSeconds $TimeoutSeconds -LogPath $testLog -ScratchRoot $processScratch -RetireDescendantsOnRootExit
    if ($execution.ProcessDeadlineMissed -or $execution.InfrastructureError) {
        Write-Warning "Native test execution refused: $($execution.InfrastructureError)"
        exit $execution.ExitCode
    }
    $exitCode = $execution.ExitCode
    Write-Host "  Tests completed (exit code: $exitCode)" -ForegroundColor $(if ($exitCode -eq 0) { "Green" } else { "Red" })

    # Step 3: Parse test results
    Write-Host "[3/4] Parsing test results..." -ForegroundColor Yellow
    $logContent = Get-Content $testLog -Raw

    . "$PSScriptRoot/test_census.ps1"
    $exitCode = Get-ProjectTestResult $logContent $exitCode $ExpectedTestNames $RequiredLogPatterns

    # Step 4: Cleanup and truncate logs
    Write-Host "[4/4] Cleaning up..." -ForegroundColor Yellow

    # Truncate log for chat (keep last 200 lines)
    $logLines = Get-Content $testLog
    if ($logLines.Count -gt 200) {
        $truncated = $logLines | Select-Object -Last 200
        Set-Content -Path "$testLog.truncated" -Value $truncated
        Write-Host "  Truncated log: $testLog.truncated (last 200 lines)" -ForegroundColor Gray
    }

    Write-Host "  Done" -ForegroundColor Green

    # Calculate and display timing
    $endTime = Get-Date
    $elapsed = $endTime - $startTime
    $elapsedSeconds = [math]::Round($elapsed.TotalSeconds, 1)

    Write-Host ""
    Write-Host "========================================" -ForegroundColor Cyan
    Write-Host "Elapsed:  $elapsedSeconds seconds" -ForegroundColor $(if ($elapsedSeconds -le $warnThresholdSeconds) { "Green" } else { "Yellow" })
    if ($elapsedSeconds -gt $warnThresholdSeconds) {
        Write-Host "WARNING:  Test exceeded $warnThresholdSeconds sec threshold!" -ForegroundColor Yellow
        Write-Host "          Expected: 30-60 sec. Investigate if this persists." -ForegroundColor Yellow
    }
    Write-Host "Full log: $testLog" -ForegroundColor Gray
    Write-Host "========================================" -ForegroundColor Cyan

    exit $exitCode
} finally { $lock.Dispose() }
