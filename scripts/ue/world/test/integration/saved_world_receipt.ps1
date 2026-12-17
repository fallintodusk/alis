# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.

function Assert-ProjectSavedWorldReceipt {
    param([Parameter(Mandatory)][string]$Result, [Parameter(Mandatory)][string]$Map)

    $receipt = Get-Content -LiteralPath $result -Raw | ConvertFrom-Json
    if ([string]$receipt.status -cne 'accepted' -or
        [string]$receipt.schema -cne 'project-world-saved-projection:v1' -or
        [string]$receipt.map_package -cne $Map) {
        throw "Saved World projection receipt is incomplete: $result"
    }
    foreach ($name in @('map', 'buildings')) {
        $part = $receipt.$name
        if ($null -eq $part -or [int]$part.record_count -lt 1 -or
            [string]$part.sha256 -notmatch '^[a-f0-9]{64}$') {
            throw "Saved World $name projection is incomplete: $result"
        }
        $bytes = [System.Text.Encoding]::UTF8.GetBytes([string]$part.projection_json)
        $sha = [System.Security.Cryptography.SHA256]::Create()
        try { $digest = ([BitConverter]::ToString($sha.ComputeHash($bytes))).Replace('-', '').ToLowerInvariant() }
        finally { $sha.Dispose() }
        if ($digest -cne [string]$part.sha256 -or
            ($part.projection_json | ConvertFrom-Json).Count -ne [int]$part.record_count) {
            throw "Saved World $name projection digest or count disagrees: $result"
        }
    }
    Write-Host "[SavedWorldProjection] accepted map=$Map receipt=$result"
}
