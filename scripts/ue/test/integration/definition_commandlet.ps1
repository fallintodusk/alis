#Requires -Version 5.1
# Exercise real commandlet startup without selecting any packages for generation.
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/../unit/persistent_editor_session.ps1"
. "$PSScriptRoot/../unit/owned_test_process.ps1"

$lock = Enter-ProjectTestSession
try {
    Assert-ProjectColdTestAvailable
    if ([Environment]::GetEnvironmentVariable('UE-CmdLineArgs')) {
        throw 'Run this refusal test without extra Unreal command-line arguments.'
    }
    $root = Split-Path $sessionProject -Parent
    $scratch = Join-Path $root "tmp/definitions/commandlet/$([guid]::NewGuid().ToString('N'))"
    $log = Join-Path $scratch 'editor.log'
    $missing = "Missing$([guid]::NewGuid().ToString('N'))"
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = Get-ProjectTestEditor
    $info.WorkingDirectory = $root
    $info.Arguments = "`"$sessionProject`" -run=GenerateDefinitions -type=$missing -unattended -nop4 -NullRHI -NoSound -stdout -FullStdOutLogOutput -abslog=`"$log`""
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $result = Invoke-ProjectOwnedTestProcess -StartInfo $info -TimeoutSeconds 180 -RetireDescendantsOnRootExit `
        -ScratchRoot "$scratch/build" -LogPath "$scratch/console.log"
    $text = Get-Content -LiteralPath $log -Raw
    if ($result.InfrastructureError -or $result.ExitCode -ne 1 -or
        $text -notmatch 'LogGenerateDefinitions: Registered types: \S' -or
        !$text.Contains("Unknown type: $missing") -or
        $text -notmatch 'Commandlet GenerateDefinitionsCommandlet_\d+ finished execution \(result 1\)') {
        throw "Expected discovery followed by rejection of the unknown type. See $log"
    }
    if ($text -match 'LogDefinitionGeneratorEditor:') {
        throw "Interactive definition subsystem ran in a commandlet. See $log"
    }
    Write-Output "Explicit discovery and rejection passed without editor startup. See $log"
} finally {
    $lock.Dispose()
}
