# Exact test against caller-verified binaries.
param(
    [Parameter(Mandatory, Position = 0)][string]$TestFilter,
    [int]$TimeoutSeconds = 180,
    [switch]$NoRHI
)

& "$PSScriptRoot/iterate.ps1" -TestFilter $TestFilter -TimeoutSeconds $TimeoutSeconds -CompileMode None -NoRHI:$NoRHI
exit $LASTEXITCODE
