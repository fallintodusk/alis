# Default to a current build. None explicitly selects caller-verified prebuilt binaries.
param(
    [string]$TestFilter = '',
    [string]$Tags = '',
    [ValidateSet('Dev','Gate')][string]$Mode = 'Dev',
    [switch]$AllowBroadFilter,
    [ValidateSet('Auto','LiveCoding','None')][string]$CompileMode = 'Auto',
    [int]$TimeoutSeconds = 180,
    [int]$LiveCodingTimeoutSeconds = 60,
    [switch]$NoRHI,
    [string[]]$ExactTests
)

$ErrorActionPreference = 'Stop'
if ($PSBoundParameters.ContainsKey('ExactTests')) {
    if ($Mode -ne 'Gate' -or $TestFilter -or $Tags -or $NoRHI -or !$ExactTests.Count -or
        @($ExactTests | Sort-Object -Unique).Count -ne $ExactTests.Count) {
        Write-Warning 'Use -ExactTests with -Mode Gate and unique test IDs only.'
        exit 2
    }
    . "$PSScriptRoot/Test-FilterShape.ps1"
    foreach ($name in $ExactTests) {
        if ([string]::IsNullOrWhiteSpace($name) -or !(Test-ExactFilter -Filter $name).IsExact) {
            Write-Warning "Invalid exact gate test ID: $name"
            exit 2
        }
    }
    $TestFilter = ($ExactTests | ForEach-Object { '^' + $_ + '$' }) -join '+'
}
if (!$Tags -and !$TestFilter) { Write-Warning 'Supply -TestFilter or -Tags.'; exit 2 }
if ($Tags -and !$TestFilter) { $TestFilter = 'ProjectIntegrationTests' }
if ($NoRHI -and ($Tags -or $Mode -ne 'Dev' -or $AllowBroadFilter)) {
    Write-Warning 'Use -NoRHI only with one render-independent development test.'
    exit 2
}
& "$PSScriptRoot/run_cpp_tests_safe.ps1" -TestFilter $TestFilter -Tags $Tags -Mode $Mode `
    -AllowBroadFilter:$AllowBroadFilter -CompileMode $CompileMode -TimeoutSeconds $TimeoutSeconds `
    -LiveCodingTimeoutSeconds $LiveCodingTimeoutSeconds -NoRHI:$NoRHI
exit $LASTEXITCODE
