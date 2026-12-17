# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Profile,
    [Parameter(Mandatory)][ValidatePattern('^run-[0-9]{8}T[0-9]{6}Z$')][string]$RunId
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '../generated_content/generated_content_outer_recovery.ps1')
$root = (Resolve-Path "$PSScriptRoot/../../..").Path
$project = Join-Path $root 'Alis.uproject'
$profilePath = (Resolve-Path -LiteralPath $Profile).Path
$matrix = Get-Content -LiteralPath $profilePath -Raw | ConvertFrom-Json
$required = @($matrix.profiles.PSObject.Properties.Value | Where-Object { $_.map_package -ceq $matrix.package.required_map })
if ($required.Count -ne 1) { throw 'The profile must identify one required map.' }
$owner = $required[0].world_data_plugin
$lock = Enter-ProjectGeneratedContentMutationLock -ProjectRoot $root -RequireOwnership
try {
    $prior = Enable-ProjectGeneratedContentLockDelegation -Lock $lock
    Assert-ProjectGeneratedContentNoProjectUnrealProcess -ProjectFile $project -Purpose 'World requalification'
    $operation = @{ Lock = $lock; ProjectRoot = $root }
    $marker = New-ProjectGeneratedContentOuterOperation @operation -WorldOnly -Label world_requalification -WorldDataPlugin $owner
    $evidence = Get-ProjectGeneratedContentOuterEvidenceRoot -ProjectRoot $root -OperationId $marker.operation_id
    try {
        $output = & python -S (Join-Path $root 'tools/World/EndToEndValidation/bootstrap.py') requalify `
            --profile $profilePath --run $RunId --operation-id $marker.operation_id
        if ($LASTEXITCODE -ne 0) { throw "World requalification failed. Inspect $evidence" }
        $result = $output | ConvertFrom-Json
        $roots = Resolve-ProjectWorldDataRoots -ProjectRoot $root -PluginName $owner
        if ($result.status -cne 'accepted' -or $result.operation_id -cne $marker.operation_id -or
            $result.active_set_sha256 -cne (Get-ProjectWorldFileSha256 (Join-Path $roots.ManifestRoot 'active_set.json'))) {
            throw 'World requalification did not return the audited active set.'
        }
    }
    catch {
        Assert-ProjectGeneratedContentNoProjectUnrealProcess -ProjectFile $project -Purpose 'World requalification recovery'
        $null = Invoke-ProjectGeneratedContentOuterRestore -ProjectRoot $root -Marker $marker -EvidenceRoot (Join-Path $evidence 'restore')
        Complete-ProjectGeneratedContentOuterOperation @operation -Marker $marker -Result restored
        throw
    }
    Complete-ProjectGeneratedContentOuterOperation @operation -Marker $marker -Result succeeded
    $output
}
finally {
    Disable-ProjectGeneratedContentLockDelegation -Prior $prior
    $lock.Dispose()
}
