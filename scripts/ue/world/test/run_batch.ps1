# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.

#Requires -Version 5.1
#Requires -Modules @{ModuleName='Pester';ModuleVersion='5.0'}

param([Parameter(Mandatory)][string]$Batch)

$files = @(Get-Content -LiteralPath "$Batch.files" -ErrorAction Stop)
# Refusal tests intentionally capture native stderr before checking exit status.
$ErrorActionPreference = 'Continue'
$result = Invoke-Pester -Path $files -Output Normal -PassThru
$ErrorActionPreference = 'Stop'
$executed = foreach ($container in $result.Containers) {
    if ($container.Result -ne 'Passed' -or $container.TotalCount -le 0 -or
        $container.PassedCount -ne $container.TotalCount) {
        throw "Incomplete lifecycle tests in $($container.Item.FullName)"
    }
    $container.Item.FullName
}
if ($result.Result -ne 'Passed' -or $result.FailedBlocksCount -or $result.FailedContainersCount -or
    $result.PassedCount -le 0 -or $result.PassedCount -ne $result.TotalCount -or
    (Compare-Object $files @($executed))) {
    throw 'Lifecycle tests failed or file coverage differs from discovery.'
}
Set-Content -LiteralPath "$Batch.passed" -Value $result.PassedCount
