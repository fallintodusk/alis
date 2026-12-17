param(
    [Parameter(Mandatory)][string]$TestFilter,
    [string]$TagExpression = '',
    [int]$TimeoutSeconds = 300,
    [int]$IdleTimeoutSeconds = 120,
    [int]$PollMs = 100,
    [ValidateSet('Dev','Gate')][string]$Mode = 'Dev',
    [switch]$AllowBroadFilter,
    [string]$Map = '',
    [switch]$NoRHI,
    [ValidateSet('Auto','LiveCoding','None')][string]$CompileMode = 'None',
    [int]$LiveCodingTimeoutSeconds = 60
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/persistent_editor_session.ps1"
. "$PSScriptRoot/test_census.ps1"
. "$PSScriptRoot/Test-FilterShape.ps1"

$exact = $Mode -eq 'Dev' -and !$AllowBroadFilter
if (($TagExpression -and ($exact -or $TagExpression -notmatch '^[\w.-]+$')) -or
    ($NoRHI -and !$exact) -or $TestFilter -match '[\r\n;"]') {
    Write-Warning 'Use one exact development test or an explicit rendered gate with a single tag or selector.'
    exit 2
}
$expected = @()
$command = "Automation RunTests $TestFilter"
if ($exact) {
    $shape = Test-ExactFilter -Filter $TestFilter
    if (!$shape.IsExact) {
        Write-BroadFilterRejection -Filter $TestFilter -Reason $shape.Reason -Example $shape.Example -ScriptName 'persistent_editor_run.ps1'
        exit 2
    }
    $expected = @($TestFilter)
    $command = 'Automation Now; RunTests ^' + $TestFilter + '$'
} elseif (!$TagExpression) {
    $expected = @(Get-ProjectAnchoredTestNames -Filter $TestFilter)
    if ($expected.Count) { $command = "Automation Now; RunTests $TestFilter" }
}

$lock = Enter-ProjectTestSession
try {
    $session = Get-ProjectTestSession -Map $Map -NoRHI:$NoRHI
    if (!$session) {
        if ($CompileMode -eq 'LiveCoding') {
            Write-Warning 'Explicit Live Coding requires an existing session.'
            exit 2
        }
        if ($CompileMode -eq 'Auto') {
            . "$PSScriptRoot/owned_test_process.ps1"
            Assert-ProjectColdTestAvailable
            & "$PSScriptRoot/../../standalone/build.ps1"
            if ($LASTEXITCODE -ne 0) { Write-Warning 'Build failed. Refusing stale binaries.'; exit 5 }
        }
        $session = Start-ProjectTestSession -Map $Map -NoRHI:$NoRHI
    } elseif ($CompileMode -ne 'None') {
        try { Invoke-ProjectLiveCoding $session $LiveCodingTimeoutSeconds }
        catch {
            Write-Warning $_.Exception.Message
            if ([IO.File]::Exists("$($session.Prefix).pending")) {
                Write-Warning 'Unconfirmed compile. Stop the automation editor, rebuild and rerun the test.'
            }
            exit 5
        }
    }
    Write-Host "Editor $($session.Process.Id) - $command"
    $commands = @("Automation SetTagFilter $TagExpression", $command)
    $slice = Invoke-ProjectEditorRequest $session $commands $script:ProjectTestQueuePattern $TimeoutSeconds $IdleTimeoutSeconds $PollMs
    $tagMarker = "Applying Automation Test tag filter "
    if (($TagExpression -and !$slice.Contains("$tagMarker'$TagExpression'")) -or
        (!$TagExpression -and $slice.Contains($tagMarker))) {
        throw 'Editor tag filter does not match the request.'
    }
    $code = Get-ProjectTestResult -LogContent $slice -ExpectedTestNames $expected -Warm
    if ($code -in 0,1) { Complete-ProjectEditorRequest $session }
    exit $code
} catch [TimeoutException] { Write-Warning $_.Exception.Message; exit 124 }
catch [InvalidOperationException] { Write-Warning $_.Exception.Message; exit 3 }
catch { Write-Warning $_.Exception.Message; exit 2 }
finally { $lock.Dispose() }
