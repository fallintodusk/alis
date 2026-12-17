# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.
#
# Executable durable-authority audit for ProjectWorld generated content.
# One command, one receipt: active-set integrity, per-scope manifest and
# artifact verification, global ownership, unowned-file scan across the
# generated roots, and consumer-reference resolution. This is the
# post-enrollment gate of the frozen acceptance sequence (contract:
# Plugins/World/ProjectWorld/docs/territory_generation.md).
#
# Exit codes: 0 = accepted, 1 = rejected (receipt still written).

[CmdletBinding()]
param(
    [string]$ProjectRoot = '',
    [Parameter(Mandatory = $true)]
    [string]$WorldDataPlugin,
    [string]$ManifestRoot,
    [string[]]$GeneratedRoots,
    [string]$EvidencePath,
    [string]$PresentationProfile
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
# $PSScriptRoot is not populated while param defaults are evaluated under
# -File, so resolve script-relative paths here (same pattern as the realize
# wrapper).
$scriptDirectory = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $scriptDirectory 'generated_content_transaction.ps1')
. (Join-Path $scriptDirectory 'generated_manifest.ps1')
. (Join-Path $scriptDirectory 'actor_placement_operation.ps1')

if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = (Resolve-Path (Join-Path $scriptDirectory '..\..\..')).Path
}
$ProjectRoot = [System.IO.Path]::GetFullPath($ProjectRoot)
$worldDataRoots = Resolve-ProjectWorldDataRoots -ProjectRoot $ProjectRoot -PluginName $WorldDataPlugin
if (-not $ManifestRoot) { $ManifestRoot = $worldDataRoots.ManifestRoot }
if (-not $GeneratedRoots -or $GeneratedRoots.Count -eq 0) {
    # The transaction helper owns the generated roots; a root missing here
    # would let the unowned scan skip a whole external-package family.
    $GeneratedRoots = Get-ProjectWorldGeneratedRoots -ContentRoot $worldDataRoots.ContentRoot
}
if (-not $EvidencePath) {
    $stamp = [DateTime]::UtcNow.ToString('yyyyMMddTHHmmssZ')
    $EvidencePath = Join-Path $ProjectRoot "Saved\Validation\WorldAuthority\audit_$stamp.json"
}

$repoPrefix = $ProjectRoot.TrimEnd('\', '/') + [System.IO.Path]::DirectorySeparatorChar

function ConvertTo-AuditRelativePath {
    param([Parameter(Mandatory = $true)][string]$Path)
    $full = [System.IO.Path]::GetFullPath($Path)
    if (-not $full.StartsWith($script:repoPrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
        return $full.Replace('\', '/')
    }
    return $full.Substring($script:repoPrefix.Length).Replace('\', '/')
}

$checks = [System.Collections.Generic.List[object]]::new()
$failures = [System.Collections.Generic.List[string]]::new()

function Add-AuditCheck {
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        [Parameter(Mandatory = $true)][bool]$Passed,
        [Parameter(Mandatory = $true)][string]$Detail
    )
    $script:checks.Add([ordered]@{ name = $Name; passed = $Passed; detail = $Detail })
    if (-not $Passed) { $script:failures.Add("${Name}: $Detail") }
}

function Format-AuditProblems {
    param([Parameter(Mandatory = $true)][AllowEmptyCollection()][string[]]$Problems)
    $shown = @($Problems | Select-Object -First 5)
    $suffix = if ($Problems.Count -gt 5) { " (+$($Problems.Count - 5) more)" } else { '' }
    return ($shown -join '; ') + $suffix
}

function Get-AuditObjectSha256 {
    param([Parameter(Mandatory = $true)][AllowEmptyCollection()][object[]]$Value)
    $json = if (@($Value).Count -eq 0) {
        '[]'
    }
    else {
        @($Value) | ConvertTo-Json -Depth 8 -Compress
    }
    $bytes = [System.Text.Encoding]::UTF8.GetBytes($json)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        return ([System.BitConverter]::ToString($sha.ComputeHash($bytes))).Replace(
            '-', '').ToLowerInvariant()
    }
    finally { $sha.Dispose() }
}

$activeSummary = $null
$scopeSummaries = @()
$currentFingerprints = [ordered]@{}
$contentLock = $null
$authorityLock = $null
try {
    # Serialize against every mutating operation; a read taken mid-transaction
    # would audit a tree no contract ever accepted.
    $contentLock = Enter-ProjectWorldContentLock -ProjectRoot $ProjectRoot
    $authorityLock = Enter-ProjectWorldAuthorityLock -ManifestRoot $ManifestRoot

    $journalPath = Join-Path $ManifestRoot 'journal.json'
    $settled = -not (Test-Path -LiteralPath $journalPath)
    Add-AuditCheck 'transaction_settled' $settled $(
        if ($settled) { 'No transaction journal is pending.' }
        else { 'A transaction journal is pending; run recover_generated_transaction.ps1 first.' })

    $active = $null
    if ($settled) {
        $active = Read-ProjectWorldActiveSet -ManifestRoot $ManifestRoot -ProjectRoot $ProjectRoot
        if ($null -eq $active) {
            Add-AuditCheck 'active_set_present' $false 'No durable active-manifest-set record is enrolled.'
        }
        else {
            Add-AuditCheck 'active_set_present' $true "Active set $($active.Sha256) with $(@($active.Manifests.Keys).Count) scopes."
            $activeSummary = [ordered]@{
                path = ConvertTo-AuditRelativePath -Path $active.Path
                sha256 = $active.Sha256
                transaction_id = [string]$active.Record.transaction_id
                scope_count = @($active.Manifests.Keys).Count
            }
        }
    }

    if ($null -ne $active) {
        # Read-ProjectWorldActiveSet already verified record grammar, manifest
        # hashes, and per-document structure; surface that as an explicit check.
        Add-AuditCheck 'manifests_valid' $true 'Every referenced scope manifest matches its recorded SHA-256 and the frozen document rules.'

        try {
            Test-ProjectWorldGlobalOwnership -Manifests $active.Manifests
            Add-AuditCheck 'global_ownership' $true 'No artifact path has two owners.'
        }
        catch {
            Add-AuditCheck 'global_ownership' $false $_.Exception.Message
        }

        $activeScopeIds = @($active.Manifests.Keys | Sort-Object)
        $compatibility = @{}
        if ($PresentationProfile) {
            $profilePath = [IO.Path]::GetFullPath($PresentationProfile)
            $dataPrefix = [IO.Path]::GetFullPath($worldDataRoots.DataRoot).TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
            if (-not $profilePath.StartsWith($dataPrefix, [StringComparison]::OrdinalIgnoreCase)) {
                throw 'Presentation compatibility input must belong to the audited world-data owner.'
            }
            foreach ($scopeId in $activeScopeIds) {
                $map = $active.Manifests[$scopeId]
                if ([string]$map.owning_layer -cne 'map') { continue }
                $bridge = Get-ProjectWorldPresentationCompatibility -ActiveSet $active -MapScopeId $scopeId `
                    -CandidatePath $profilePath -MaterialManifestPath (Join-Path $ProjectRoot `
                        'Plugins/Resources/ProjectMaterial/Data/Manifests/Surfaces/accepted.surface-manifest.json')
                if ($null -ne $bridge) { $compatibility[[string]$map.input_identity.map_package] = $bridge }
            }
            Add-AuditCheck 'presentation_compatibility' $true 'Current presentation retains authenticated geometry inputs and accepted material destinations.'
        }
        $consumerProblems = [System.Collections.Generic.List[string]]::new()
        foreach ($scopeId in $activeScopeIds) {
            foreach ($consumer in @($active.Manifests[$scopeId].consumer_references)) {
                if ($activeScopeIds -notcontains [string]$consumer) {
                    $consumerProblems.Add("scope $scopeId references inactive consumer $consumer")
                }
            }
        }
        Add-AuditCheck 'consumer_references' ($consumerProblems.Count -eq 0) $(
            if ($consumerProblems.Count -eq 0) { 'Every consumer reference resolves to an active scope.' }
            else { Format-AuditProblems -Problems @($consumerProblems) })

        $producerCatalog = Get-ProjectWorldProducerCatalog -ProjectRoot $ProjectRoot
        $engineIdentity = Get-ProjectWorldEngineBuildIdentity -ProjectRoot $ProjectRoot
        $staleFingerprints = [System.Collections.Generic.List[string]]::new()
        foreach ($scopeId in $activeScopeIds) {
            $manifest = $active.Manifests[$scopeId]
            $producerId = Get-ProjectWorldManifestProducerId -Manifest $manifest
            if (-not $producerCatalog.Producers.Contains($producerId)) {
                $currentFingerprints[$producerId] = $null
                $staleFingerprints.Add("scope $scopeId names $producerId, which no current producer descriptor declares")
                continue
            }
            if (-not $currentFingerprints.Contains($producerId)) {
                $currentFingerprints[$producerId] = Get-ProjectWorldGeneratorFingerprint `
                    -ProjectRoot $ProjectRoot -ProducerId $producerId `
                    -Catalog $producerCatalog -EngineIdentity $engineIdentity
            }
            if ([string]$manifest.generator_fingerprint -ne [string]$currentFingerprints[$producerId]) {
                $staleFingerprints.Add("scope $scopeId was accepted by a different $producerId producer")
            }
        }
        # This is the final pre-package authority proof: an accepted tree must
        # be reproducible by the CURRENT generator, so a stale fingerprint
        # fails closed rather than being reported as informational.
        Add-AuditCheck 'generator_fingerprint_current' ($staleFingerprints.Count -eq 0) $(
            if ($staleFingerprints.Count -eq 0) { 'Every active manifest carries its current producer-local generator fingerprint.' }
            else { Format-AuditProblems -Problems @($staleFingerprints) })
        $ownedPaths = @{}
        $artifactProblems = [System.Collections.Generic.List[string]]::new()
        $placementProblems = [System.Collections.Generic.List[string]]::new()
        $durable = [IO.Path]::GetFullPath($ManifestRoot).TrimEnd('\', '/') -ieq $worldDataRoots.ManifestRoot.TrimEnd('\', '/')
        $totalArtifacts = 0
        $totalBytes = [long]0
        foreach ($scopeId in $activeScopeIds) {
            $manifest = $active.Manifests[$scopeId]
            $scopeArtifacts = 0
            $scopeBytes = [long]0
            foreach ($artifact in @($manifest.artifacts)) {
                $relative = [string]$artifact.path
                $fullPath = [IO.Path]::Combine($ProjectRoot, $relative.Replace('/', [IO.Path]::DirectorySeparatorChar))
                $ownedPaths[$fullPath] = $true
                $actual = Read-ProjectWorldArtifact $fullPath
                if ($null -eq $actual) {
                    $artifactProblems.Add("missing artifact ($scopeId): $relative")
                    continue
                }
                if ($actual.Digest -ne [string]$artifact.digest) {
                    $artifactProblems.Add("drifted artifact ($scopeId): $relative")
                    continue
                }
                if ([IO.File]::GetAttributes($fullPath) -band [IO.FileAttributes]::Hidden) {
                    $artifactProblems.Add("hidden artifact ($scopeId): $relative")
                    continue
                }
                ++$scopeArtifacts
                $scopeBytes += $actual.Length
            }
            $totalArtifacts += $scopeArtifacts
            $totalBytes += $scopeBytes
            # input_identity travels in the receipt so an acceptance step can
            # bind these manifests to the exact E2E evidence that produced
            # them, instead of trusting a run ID typed on the command line.
            $inputIdentity = [ordered]@{}
            foreach ($property in $manifest.input_identity.PSObject.Properties) {
                $inputIdentity[$property.Name] = [string]$property.Value
            }
            $manifestEntry = $active.Record.scopes | Where-Object { $_.scope_id -eq $scopeId }
            $producerId = Get-ProjectWorldManifestProducerId -Manifest $manifest
            $expectedFingerprint = $currentFingerprints[$producerId]
            $summary = [ordered]@{
                scope_id = $scopeId
                manifest_path = [string]$manifestEntry.manifest_path
                manifest_sha256 = [string]$manifestEntry.manifest_sha256
                input_identity = $inputIdentity
                consumer_references = @($manifest.consumer_references | ForEach-Object { [string]$_ })
                generation = [int]$manifest.generation
                owning_layer = [string]$manifest.owning_layer
                accepted_operation_id = [string]$manifest.accepted_operation_id
                artifact_count = @($manifest.artifacts).Count
                artifact_set_sha256 = Get-AuditObjectSha256 `
                    -Value @($manifest.artifacts | Sort-Object path)
                verified_artifact_count = $scopeArtifacts
                verified_artifact_bytes = $scopeBytes
                producer_id = $producerId
                generator_fingerprint = [string]$manifest.generator_fingerprint
                generator_fingerprint_expected = $expectedFingerprint
                generator_fingerprint_is_current = ($null -ne $expectedFingerprint -and
                    [string]$manifest.generator_fingerprint -eq [string]$expectedFingerprint)
            }
            $mapPackage = [string]$manifest.input_identity.map_package
            if ($durable -and $manifest.owning_layer -ceq 'actor_placement') {
                $profile = Resolve-ProjectWorldActorPlacementProfile -ProjectRoot $ProjectRoot -Roots $worldDataRoots -MapPackage $mapPackage
                $currentHash = if ($profile) { Get-ProjectWorldFileSha256 -Path $profile }
                $summary['current_actor_placement_profile_sha256'] = $currentHash
                if (-not $currentHash -or $currentHash -cne $inputIdentity.actor_placement_profile_sha256) {
                    $placementProblems.Add("missing or changed placement profile for $mapPackage")
                }
            }
            if ($compatibility.ContainsKey($mapPackage)) {
                $summary['presentation_compatibility'] = $compatibility[$mapPackage]
            }
            $scopeSummaries += $summary
        }
        if ($durable) {
            Add-AuditCheck 'actor_placement_profiles' ($placementProblems.Count -eq 0) $(
                if ($placementProblems.Count -eq 0) { 'Enrolled placements match their map-keyed source profiles.' }
                else { Format-AuditProblems -Problems @($placementProblems) })
        }
        Add-AuditCheck 'artifacts_intact' ($artifactProblems.Count -eq 0) $(
            if ($artifactProblems.Count -eq 0) { "$totalArtifacts artifacts verified byte-identical ($totalBytes bytes)." }
            else { Format-AuditProblems -Problems @($artifactProblems) })

        $unowned = [System.Collections.Generic.List[string]]::new()
        foreach ($root in $GeneratedRoots) {
            if (-not (Test-Path -LiteralPath $root -PathType Container)) { continue }
            foreach ($file in Get-ChildItem -LiteralPath $root -Recurse -File -Force) {
                if (-not $ownedPaths.ContainsKey($file.FullName)) {
                    $unowned.Add((ConvertTo-AuditRelativePath -Path $file.FullName))
                }
            }
        }
        Add-AuditCheck 'unowned_scan' ($unowned.Count -eq 0) $(
            if ($unowned.Count -eq 0) { 'Every file under the generated roots is owned by exactly one active scope.' }
            else { Format-AuditProblems -Problems @($unowned) })
    }
}
catch {
    Add-AuditCheck 'authority_audit_execution' $false $_.Exception.Message
}
finally {
    if ($null -ne $authorityLock) { $authorityLock.Dispose() }
    if ($null -ne $contentLock) { $contentLock.Dispose() }
}

$status = if ($failures.Count -eq 0) { 'accepted' } else { 'rejected' }
$receipt = [ordered]@{
    schema_version = 1
    audit = 'project_world_generated_authority'
    generated_utc = [DateTime]::UtcNow.ToString('o')
    status = $status
    manifest_root = ConvertTo-AuditRelativePath -Path $ManifestRoot
    generated_roots = @($GeneratedRoots | ForEach-Object { ConvertTo-AuditRelativePath -Path $_ })
    generator_fingerprints_current = $currentFingerprints
    active_set = $activeSummary
    scopes = @($scopeSummaries)
    checks = @($checks)
    failures = @($failures)
}
Write-ProjectWorldJson -Document $receipt -Path $EvidencePath

Write-Host "Authority audit: $status"
foreach ($check in $checks) {
    $marker = if ($check.passed) { '[OK]' } else { '[X] ' }
    Write-Host "  $marker $($check.name): $($check.detail)"
}
Write-Host "Receipt: $EvidencePath"
if ($status -ne 'accepted') { exit 1 }
exit 0
