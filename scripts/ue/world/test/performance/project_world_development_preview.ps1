#Requires -Version 5.1
# License terms: see repository root LICENSE.

function Save-ProjectWorldDevelopmentPreview {
    param(
        [Parameter(Mandatory = $true)][string]$ProjectRoot,
        [Parameter(Mandatory = $true)][string]$PreviewRoot,
        [Parameter(Mandatory = $true)][string]$PackageRoot,
        [Parameter(Mandatory = $true)][psobject]$Performance,
        [Parameter(Mandatory = $true)][ValidateSet('Kazan', 'Manhattan')][string]$City
    )

    $Output = [IO.Path]::GetFullPath($PreviewRoot)
    $ExpectedOutput = Join-Path $ProjectRoot 'tmp\release\development-preview'
    if ($Output -cne $ExpectedOutput -or (Test-Path -LiteralPath $Output)) {
        throw 'Development preview requires a fresh release-owned directory.'
    }
    foreach ($Parent in @('tmp', 'tmp\release')) {
        $Item = Get-Item -LiteralPath (Join-Path $ProjectRoot $Parent) -Force -ErrorAction SilentlyContinue
        if ($Item -and ($Item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw 'Development preview output refuses a reparse point.'
        }
    }
    if ($Performance.status -cne 'rejected' -or $Performance.streaming_failures -ne 0 -or
        $Performance.frame_p95_budget_ms -le 0 -or
        $Performance.frame_p95_ms -le $Performance.frame_p95_budget_ms -or
        $Performance.development_package -cne $PackageRoot -or
        -not (Test-Path -LiteralPath (Join-Path $PackageRoot 'Windows\Alis.exe') -PathType Leaf) -or
        (Get-ProjectWorldPackagePayloadDigest -Path $PackageRoot) -cne $Performance.development_package_sha256) {
        throw 'Development preview requires the exact payload from a measured frame-budget miss.'
    }

    $Performance | Add-Member -NotePropertyName playtest_city -NotePropertyValue $City
    New-Item -ItemType Directory -Path $Output | Out-Null
    Move-Item -LiteralPath $PackageRoot -Destination (Join-Path $Output 'package')
    [IO.File]::WriteAllText((Join-Path $Output 'performance-aggregate.json'),
        ($Performance | ConvertTo-Json -Depth 12) + "`n", [Text.UTF8Encoding]::new($false))
}
