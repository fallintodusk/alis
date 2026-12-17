param(
    [Parameter(Mandatory)][string]$Report,
    [Parameter(Mandatory)][string]$Filters,
    [Parameter(Mandatory)][long]$StartTicks
)

$ErrorActionPreference = 'Stop'
$file = Get-Item -LiteralPath $Report
if ($StartTicks -le 0 -or $file.LastWriteTimeUtc.Ticks -lt $StartTicks) {
    throw "No fresh Unreal automation report at $Report"
}
$result = Get-Content -LiteralPath $file.FullName -Raw | ConvertFrom-Json
foreach ($selector in ($Filters -split '\+')) {
    if ($selector -notmatch '^StartsWith:([A-Za-z0-9_]+)$') {
        throw "Expected a native test-root selector, got $selector"
    }
    $prefix = $Matches[1] + '.'
    $cases = @($result.tests | Where-Object { $_.fullTestPath.StartsWith($prefix) })
    if (!$cases.Count -or @($cases | Where-Object { $_.state -ne 'Success' }).Count) {
        throw "Missing or unsuccessful Unreal tests under $prefix"
    }
    Write-Host "$prefix $($cases.Count) passed"
}
