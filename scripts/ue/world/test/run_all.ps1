# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.

#Requires -Version 5.1

$ErrorActionPreference = 'Stop'
$ueScripts = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$world = @(Get-ChildItem -LiteralPath $PSScriptRoot -Filter '*.Tests.ps1' -Recurse -File)
$shared = @(Get-ChildItem -LiteralPath (Join-Path $ueScripts 'generated_content\test') -Filter '*.Tests.ps1' -Recurse -File)
$material = Get-Item -LiteralPath (Join-Path $ueScripts 'material\test\material_host_recovery.Tests.ps1')
if (!$world.Count -or !$shared.Count) { throw 'Empty lifecycle test root.' }

# Separate processes isolate environment tokens, Pester mocks and fixture lifetimes.
$groups = [ordered]@{
    Recovery = @()
    Canonical = @()
    Inputs = @($material.FullName)
    Manifests = @()
    Operations = @()
}
foreach ($file in $world + $shared) {
    if ($file.Name -match '^canonical_') { $groups.Canonical += $file.FullName }
    elseif ($file -in $shared) { $groups.Recovery += $file.FullName }
    elseif ($file.Name -match '^audit_') { $groups.Inputs += $file.FullName }
    elseif ($file.Name -match '^(generated_|generator_|source_state_)') { $groups.Manifests += $file.FullName }
    else { $groups.Operations += $file.FullName }
}

$worker = Join-Path $PSScriptRoot 'run_batch.ps1'
$repo = Split-Path -Parent (Split-Path -Parent $ueScripts)
$runRoot = Join-Path $repo ("tmp\world\lifecycle\" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $runRoot -Force | Out-Null
$children = @{}
try {
    foreach ($group in $groups.GetEnumerator()) {
        if (!$group.Value.Count) { continue }
        $batch = Join-Path $runRoot $group.Key
        Set-Content -LiteralPath "$batch.files" -Value $group.Value -Encoding UTF8
        $children[$batch] = Start-Process -FilePath powershell.exe -WindowStyle Hidden -PassThru `
            -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$worker`" `"$batch`"" `
            -RedirectStandardOutput "$batch.log" -RedirectStandardError "$batch.err"
        # Windows PowerShell needs an open process handle to retain the exit code.
        $null = $children[$batch].Handle
    }
}
finally {
    foreach ($child in $children.Values) { $child.WaitForExit() }
}

$total = 0
$failed = $false
foreach ($batch in $children.Keys | Sort-Object) {
    Get-Content -LiteralPath "$batch.log", "$batch.err"
    $child = $children[$batch]
    $count = 0
    if ($child.ExitCode -ne 0 -or !(Test-Path -LiteralPath "$batch.passed" -PathType Leaf) -or
        ![int]::TryParse((Get-Content -LiteralPath "$batch.passed" -Raw), [ref]$count) -or
        $count -lt $groups[(Split-Path -Leaf $batch)].Count) {
        Write-Host "Lifecycle batch failed: $batch (exit $($child.ExitCode))"
        $failed = $true
        continue
    }
    $total += $count
}
if ($failed) { exit 1 }
Write-Host "Lifecycle tests passed: $total across $($world.Count + $shared.Count + 1) files."
