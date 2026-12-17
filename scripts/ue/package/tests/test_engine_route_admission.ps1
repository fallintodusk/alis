#Requires -Version 5.1
# License terms: see repository root LICENSE.

$ErrorActionPreference = "Stop"

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$PackageDir = Split-Path -Parent $ScriptDir
$ProjectRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PackageDir))
$PackageScript = Join-Path $PackageDir "package_release.ps1"
$SourceWrapper = Join-Path $PackageDir "package_release_source.bat"
$OwnerRoot = Join-Path $ProjectRoot "tmp\package\engine_route_admission"
$TestRoot = Join-Path $OwnerRoot ([Guid]::NewGuid().ToString("N"))
$FakeEngine = Join-Path $TestRoot "source_engine"
$FakeRunUat = Join-Path $FakeEngine "Engine\Build\BatchFiles\RunUAT.bat"
$OutputDir = Join-Path $TestRoot "output"

try {
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $FakeRunUat) | Out-Null
    @(
        "@echo off",
        "echo FAKE_UAT_REACHED",
        "exit /b 37"
    ) | Set-Content -LiteralPath $FakeRunUat -Encoding Ascii

    $PreviousErrorAction = $ErrorActionPreference
    try {
        $ErrorActionPreference = "Continue"
        $Output = & powershell.exe `
            -NoProfile `
            -ExecutionPolicy Bypass `
            -File $PackageScript `
            -EngineRoot $FakeEngine `
            -OutputDir $OutputDir `
            -SkipBuild 2>&1 | Out-String
        $ExitCode = $LASTEXITCODE
    }
    finally {
        $ErrorActionPreference = $PreviousErrorAction
    }

    if ($ExitCode -eq 0) {
        throw "Non-installed engine was admitted without -SourceRelease."
    }
    if ($Output -notmatch "requires explicit -SourceRelease") {
        throw "Source-engine rejection did not explain the explicit release route."
    }
    if ($Output -match "FAKE_UAT_REACHED") {
        throw "Source-engine rejection happened after UAT was launched."
    }

    $PreviousErrorAction = $ErrorActionPreference
    try {
        $ErrorActionPreference = "Continue"
        $LinuxArchiveOutput = & powershell.exe `
            -NoProfile `
            -ExecutionPolicy Bypass `
            -File $PackageScript `
            -EngineRoot $FakeEngine `
            -OutputDir $OutputDir `
            -Platform Linux `
            -CreateReleaseArchive `
            -SkipBuild 2>&1 | Out-String
        $LinuxArchiveExitCode = $LASTEXITCODE
    }
    finally {
        $ErrorActionPreference = $PreviousErrorAction
    }
    if ($LinuxArchiveExitCode -eq 0 -or
        $LinuxArchiveOutput -notmatch "POSIX executable modes") {
        throw "Linux ZIP transport was not rejected before packaging."
    }
    if ($LinuxArchiveOutput -match "FAKE_UAT_REACHED") {
        throw "Linux ZIP transport rejection happened after UAT was launched."
    }

    Import-Module (Join-Path $ProjectRoot 'scripts\ue\update\UpdateEnginePhases.psm1') -Force
    $FixturePackageDir = New-Item -ItemType Directory -Force (Join-Path $TestRoot 'scripts\ue\package')
    $Forwarder = Join-Path $FixturePackageDir.FullName 'package_release.ps1'
    $FixtureWrapper = Join-Path $FixturePackageDir.FullName 'package_release_source.bat'
    Copy-Item -LiteralPath $SourceWrapper -Destination $FixtureWrapper
    $Config = New-Item -ItemType Directory -Force (Join-Path $TestRoot 'scripts\config')
    $Governance = New-Item -ItemType Directory -Force (Join-Path $TestRoot 'scripts\ue\check\governance')
    $Launcher = Join-Path $TestRoot 'launcher engine'
    $Selectors = New-Item -ItemType Directory -Force (Join-Path $Launcher 'Engine\Source\ThirdParty\Python3')
    @("set `"UE_PATH=$Launcher`"", "set `"UE_SOURCE_PATH=$FakeEngine`"", 'exit /b 0') |
        Set-Content (Join-Path $Config.FullName 'resolve_ue_path.bat') -Encoding Ascii
    @('if not "%~1"=="Win64" exit /b 1', "set `"PYTHON_EXE=$((Get-Command python).Source)`"", 'exit /b 0') |
        Set-Content (Join-Path $Selectors.FullName 'PythonVersions.bat') -Encoding Ascii
    @('import sys', 'assert "--require-source-identity" in sys.argv', 'print("IDENTITY_CHECK_REACHED")') |
        Set-Content (Join-Path $Governance.FullName 'validate_engine_env.py') -Encoding Ascii
    @('param($EngineRoot, [switch]$SourceRelease, [switch]$CreateReleaseArchive)',
      "if (`$EngineRoot -ne '$($FakeEngine.Replace("'", "''"))' -or !`$SourceRelease -or !`$CreateReleaseArchive) { exit 1 }",
      'exit 37') | Set-Content -LiteralPath $Forwarder -Encoding Ascii
    $WrapperOutput = & $FixtureWrapper | Out-String
    if ($LASTEXITCODE -ne 37 -or $WrapperOutput -notmatch 'IDENTITY_CHECK_REACHED') {
        throw "The public wrapper must verify source identity with the launcher-selected Python before packaging."
    }

    Set-Content -LiteralPath $Forwarder -Value @(
        ("& '{0}' @args" -f $PackageScript.Replace("'", "''")),
        'exit $LASTEXITCODE'
    )
    $Plan = @{
        sourceRoot = $FakeEngine
        sourcePackageOutput = Join-Path $TestRoot 'Saved\PackageRelease\EngineUpdateSource\candidate'
    }
    $Phase = Get-UESourceCompletionPhases -RepoRoot $TestRoot -Plan $Plan |
        Where-Object Name -eq 'source-shipping-package'
    $PreviousErrorAction = $ErrorActionPreference
    try {
        $ErrorActionPreference = 'Continue'
        $SourceOutput = & $Phase.Run 2>&1 | Out-String
        $SourceExit = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $PreviousErrorAction
    }
    if ($SourceExit -ne 37 -or $SourceOutput -notmatch 'FAKE_UAT_REACHED') {
        throw "The updater must reach the selected source engine's build before exporting its inventory. Exit $SourceExit. $SourceOutput"
    }

    Write-Host "[OK] Candidate packaging rejected the source engine and the source updater reached UAT."
}
finally {
    if (Test-Path -LiteralPath $TestRoot) {
        $ResolvedOwnerRoot = (Resolve-Path -LiteralPath $OwnerRoot).Path
        $ResolvedTestRoot = (Resolve-Path -LiteralPath $TestRoot).Path
        if (-not $ResolvedTestRoot.StartsWith(
            $ResolvedOwnerRoot + [IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase)) {
            throw "Refusing to clean unexpected test path: $ResolvedTestRoot"
        }
        Remove-Item -LiteralPath $ResolvedTestRoot -Recurse -Force
    }
    if (Test-Path -LiteralPath $OwnerRoot) {
        $Remaining = @(Get-ChildItem -LiteralPath $OwnerRoot -Force)
        if ($Remaining.Count -eq 0) {
            Remove-Item -LiteralPath $OwnerRoot -Force
        }
    }
}
