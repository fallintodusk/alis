param([Parameter(Mandatory)][string]$Map, [Parameter(Mandatory)][string]$Evidence)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../../../..')).Path
$territory = $Map -cmatch '^/ProjectWorldTestData/Generated/BuildingProfile/[A-Za-z0-9_]+/L_Kazan$'
if (!$territory -and $Map -notmatch '^/ProjectWorldTestData/Generated/BuildingAssemblyD36/[A-Za-z0-9_]+/L_Neighborhood$') {
    throw 'Expected a saved disposable building neighborhood.'
}
$root = Join-Path (Resolve-Path -LiteralPath $Evidence).Path 'packaged'
if (-not $root.StartsWith((Join-Path $repo 'tmp\world\'), [StringComparison]::OrdinalIgnoreCase) -or (Test-Path -LiteralPath $root)) {
    throw 'Packaged evidence requires a fresh directory inside tmp/world.'
}
New-Item -ItemType Directory -Path $root | Out-Null
. (Join-Path $repo 'scripts/config/Resolve-UEConfig.ps1')
$engine = (Resolve-UEConfig -ConfigDir (Join-Path $repo 'scripts/config')).UE_PATH
$stage = Join-Path $root 'stage'
$uatArgs = @('BuildCookRun', "-project=$repo/Alis.uproject", '-platform=Win64', '-clientconfig=Development',
    '-build', '-cook', '-stage', '-pak', '-iostore', '-package', '-nodebuginfo', '-skipencryption',
    '-nop4', '-unattended', "-MapsToCook=$Map", "-stagingdirectory=$stage", "-CookOutputDir=$root/cook/Windows",
    '-ubtargs=-EnablePlugin=ProjectWorldTestData+ProjectBuildingAssembly',
    '-AdditionalCookerOptions="-NoAssetRegistryCache -DisablePlugins=ModelContextProtocol -EnablePlugins=ProjectWorldTestData,ProjectBuildingAssembly"')
$oldLifetime = [Environment]::GetEnvironmentVariable('UE-ZenLimitProcessLifetime','Process')
$oldProxy = $env:NO_PROXY
try {
    [Environment]::SetEnvironmentVariable('UE-ZenLimitProcessLifetime','false','Process')
    $env:NO_PROXY = (@($oldProxy,'[::1]') | Where-Object { $_ }) -join ','
    & (Join-Path $engine 'Engine/Build/BatchFiles/RunUAT.bat') @uatArgs *> (Join-Path $root 'package.log')
    if ($LASTEXITCODE -ne 0) { throw 'Development fixture packaging failed.' }
} finally {
    [Environment]::SetEnvironmentVariable('UE-ZenLimitProcessLifetime',$oldLifetime,'Process')
    $env:NO_PROXY = $oldProxy
}
$exe = Join-Path $stage 'Windows/Alis/Binaries/Win64/Alis.exe'
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw "Missing packaged game $exe" }
$name = if ($territory) { 'Project.World.BuildingAssembly.KazanPerformance' } else { 'Project.World.BuildingAssembly.PackagedHandoff' }
$size = if ($territory) { '-ResX=2560 -ResY=1440 -ForceRes -windowed' } else { '-ResX=1280 -ResY=720' }
foreach ($mode in @('absent','enabled')) {
    $out = Join-Path $root $mode
    New-Item -ItemType Directory -Path $out | Out-Null
    $pluginArgs = if ($mode -eq 'absent') { '-EnablePlugins=ProjectWorldTestData -DisablePlugins=ProjectBuildingAssembly' }
        else { '-EnablePlugins=ProjectWorldTestData,ProjectBuildingAssembly -ProjectExpectBuildingAssembly' }
    $arguments = @(($Map + '?game=/Script/ProjectSinglePlay.SinglePlayerGameMode'), $pluginArgs,
        "-unattended -RenderOffScreen -nosound -NoVSync -ProjectSkipFrontEnd $size",
        ('-abslog="' + (Join-Path $out 'game.log') + '"'), ('-ReportExportPath="' + $out + '"'),
        ('-ExecCmds="Automation RunTests ' + $name + '"'), '-TestExit="Automation Test Queue Empty"')
    if ($territory) { $arguments += ('-UserDir="' + (Join-Path $out 'user') + '"') }
    $process = Start-Process -FilePath $exe -ArgumentList $arguments -WindowStyle Hidden -PassThru
    if (-not $process.WaitForExit(300000)) { $process.Kill(); throw "Packaged $mode timed out." }
    if ($process.ExitCode -ne 0) { throw "Packaged $mode exited with $($process.ExitCode)." }
    $report = Get-Content -Raw -LiteralPath (Join-Path $out 'index.json') | ConvertFrom-Json
    $tests = @($report.tests)
    if ($tests.Count -ne 1 -or $tests[0].fullTestPath -cne $name -or $tests[0].state -cne 'Success') {
        throw "Packaged $mode failed. See $out"
    }
    if ($tests[0].entries | Where-Object { $_.event.type -eq 'Warning' -and $_.event.message -match '^LogScript:' }) {
        throw "Packaged $mode reported a Blueprint warning. See $out"
    }
}
