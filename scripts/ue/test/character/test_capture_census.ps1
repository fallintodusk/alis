# Exercise the exact cold runner arguments without launching an editor.
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/../unit/test_census.ps1"
$tree = [scriptblock]::Create((Get-Content "$PSScriptRoot/capture_parity.ps1" -Raw)).Ast
$argsNode = $tree.Find({param($n) $n -is [Management.Automation.Language.AssignmentStatementAst] -and $n.Left.Extent.Text -eq '$testArgs'}, $true)
$captureRunId = '20261222_074359_841'
$TestFilter = 'ProjectIntegrationTests.Character.FirstPerson.ClipMatrix.Baseline'
$markers = (& ([scriptblock]::Create($argsNode.Right.Extent.Text))).RequiredLogPatterns
$ready = "LogProjectIntegrationTestsPersistent: Display: Character capture ready $captureRunId"
$log = @"
LogAutomationCommandLine: Display: Ready to start automation
Found 1 automation tests based on '$TestFilter'
Test Started. Name={Baseline} Path={$TestFilter}
Test Completed. Result={Success} Name={Baseline} Path={$TestFilter}
"@
function Assert-CaptureResult([string]$Content, [int]$Expected) {
    $result = Get-ProjectTestResult $Content 0 @($TestFilter) $markers 6>$null
    if ($result -ne $Expected) { throw "Expected $Expected, got $result for $Content" }
}
$cold = $ready + [Environment]::NewLine + $log
Assert-CaptureResult $cold 0
Assert-CaptureResult ($cold.Replace('Success','Fail')) 1
Assert-CaptureResult $log 2
Assert-CaptureResult ($cold.Replace($captureRunId,'old')) 2
Assert-CaptureResult ($cold.Replace('Baseline','Default')) 2
Assert-CaptureResult ($cold + $log) 2
Write-Host 'Character capture census controls passed'
