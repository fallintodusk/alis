# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.

#Requires -Version 5.1

[CmdletBinding(DefaultParameterSetName='Single')]
param(
    [Parameter(ParameterSetName='Batch',Mandatory)][ValidateNotNullOrEmpty()][hashtable[]]$Batch,
    [Parameter(ParameterSetName='Single')][string]$Map = "/ProjectWorldData/Generated/Territory/L_ProjectWorldKazanTerritory",

    [Parameter(ParameterSetName='Single',Mandatory)]
    [ValidateNotNullOrEmpty()]
    [string[]]$RuntimeProfiles,

    [Parameter(ParameterSetName='Single',Mandatory)]
    [ValidateNotNullOrEmpty()]
    [string]$SelectedProfile,

    [Parameter(ParameterSetName='Single',Mandatory)]
    [ValidateNotNullOrEmpty()]
    [string]$EvidencePath
)

$ErrorActionPreference = "Stop"
$scriptDirectory = Split-Path -Parent $MyInvocation.MyCommand.Path
$projectRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $scriptDirectory))
$configDirectory = Join-Path $projectRoot "scripts\config"
. (Join-Path $configDirectory "Resolve-UEConfig.ps1")
$config = Resolve-UEConfig -ConfigDir $configDirectory

$editorCommand = Join-Path $config.UE_PATH "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$projectFile = Join-Path $projectRoot "Alis.uproject"
if (-not (Test-Path -LiteralPath $editorCommand -PathType Leaf)) {
    throw "Launcher UnrealEditor-Cmd does not exist: $editorCommand"
}

. (Join-Path $scriptDirectory 'execution_envelope.ps1')
if ($PSCmdlet.ParameterSetName -eq 'Single') {
    $Batch = @(@{ Map=$Map; RuntimeProfiles=$RuntimeProfiles; SelectedProfile=$SelectedProfile; EvidencePath=$EvidencePath })
}
$root = [IO.Path]::GetFullPath((Join-Path $projectRoot 'Saved/Validation/WorldRealization')) + '\'
$arguments = @($projectFile, '-run=ProjectWorldStaticPartitionAudit', "-Count=$($Batch.Count)",
    '-unattended', '-nop4', '-nosplash') + $script:ProjectWorldNativeCommandletFlags
$arguments += Get-ProjectWorldExecutionEnvelopeArguments -Rendering Disabled
Assert-ProjectWorldExecutionEnvelope -Rendering Disabled -Arguments $arguments

$maps = @{}
$results = @{}
$inputs = @{}
$jobs = foreach ($job in $Batch) {
    $target = [IO.Path]::GetFullPath($job.EvidencePath)
    if (!$target.StartsWith($root, [StringComparison]::OrdinalIgnoreCase)) { throw "Evidence must stay under $root" }
    if ($target.EndsWith('\') -or [IO.Directory]::Exists($target)) { throw "Expected a receipt file path: $target" }
    foreach ($other in $results.Keys) {
        if ($target.StartsWith("$other\", [StringComparison]::OrdinalIgnoreCase) -or
            $other.StartsWith("$target\", [StringComparison]::OrdinalIgnoreCase)) {
            throw "Overlapping partition results: $target and $other"
        }
    }
    if ($maps.ContainsKey($job.Map)) { throw "Duplicate partition map: $($job.Map)" }
    if ($results.ContainsKey($target)) { throw "Duplicate partition result: $target" }
    $paths = foreach ($file in $job.RuntimeProfiles) {
        $path = [IO.Path]::GetFullPath($file)
        if (![IO.File]::Exists($path)) { throw "Runtime profile does not exist: $path" }
        $inputs[$path] = $true
        $path
    }
    if (!$paths -or !$job.SelectedProfile) { throw 'A runtime profile and selection are required for every map.' }
    $suffix = if ($maps.Count) { [string]$maps.Count } else { '' }
    $maps[$job.Map] = $true
    $results[$target] = $true
    $fresh = Join-Path (Split-Path -Parent $target) ([guid]::NewGuid().ToString('N')+'.json')
    $arguments += @("-Map$suffix=$($job.Map)", "-RuntimeProfiles$suffix=$($paths -join '|')",
        "-SelectedProfile$suffix=$($job.SelectedProfile)", "-Result$suffix=$fresh")
    @{ Map=$job.Map; Selected=$job.SelectedProfile; Target=$target; Fresh=$fresh }
}
foreach ($target in $results.Keys) {
    if ($inputs.ContainsKey($target)) { throw "Partition receipt overlaps a runtime input: $target" }
}
& $editorCommand @arguments
if ($LASTEXITCODE -ne 0) { throw "Static partition audit failed (exit=$LASTEXITCODE). See $($jobs.Fresh -join ', ')" }
foreach ($job in $jobs) {
    $receipt = Get-Content -LiteralPath $job.Fresh -Raw | ConvertFrom-Json
    $selected = @($receipt.profiles | Where-Object profile_id -CEQ $job.Selected)
    if ($receipt.schema_version -ne 3 -or $receipt.status -cne 'accepted' -or
        $receipt.map_package -cne $job.Map -or $receipt.selected_profile_id -cne $job.Selected -or
        $selected.Count -ne 1 -or $selected[0].status -cne 'accepted') {
        throw "Static partition audit rejected: $($job.Fresh)"
    }
}
foreach ($job in $jobs) {
    if ([IO.File]::Exists($job.Target)) { [IO.File]::Replace($job.Fresh, $job.Target, [NullString]::Value) }
    else { [IO.File]::Move($job.Fresh, $job.Target) }
    Write-Host "[OK] $($job.Map) partition audit: $($job.Target)"
}
