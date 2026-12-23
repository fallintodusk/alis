# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.
#Requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Archive,
    [ValidateRange(30, 600)][int]$TimeoutSeconds = 180
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
. (Join-Path $PSScriptRoot '../lib/owned_test_process.ps1')
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../../../..')).Path
$binary = (Resolve-Path -LiteralPath (Join-Path $Archive 'Windows/Alis/Binaries/Win64/Alis.exe')).Path
if (!(Test-Path -LiteralPath (Join-Path $Archive 'Windows/Alis/Content/Paks/global.utoc') -PathType Leaf)) {
    throw 'Expected a staged Development game and IoStore containers.'
}
$root = Join-Path $repo ('tmp/character/packaged_loopback/' + [guid]::NewGuid().ToString('N'))
Initialize-ProjectOwnedTestProcess -ScratchRoot (Join-Path $root 'compile')
New-Item -ItemType Directory -Force -Path $root | Out-Null
Write-Host "Packaged loopback evidence $root"
$games = @{}
$deadline = [Diagnostics.Stopwatch]::StartNew()
$socket = [Net.Sockets.UdpClient]::new([Net.IPEndPoint]::new([Net.IPAddress]::Loopback, 0))
try { $port = $socket.Client.LocalEndPoint.Port } finally { $socket.Dispose() }

function Start-ProjectLoopbackGame([string]$Side, [string]$Travel) {
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $binary
    $info.WorkingDirectory = Split-Path -Parent $binary
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $info.Arguments = @(
        $Travel, '-ProjectSkipFrontEnd', '-MULTIHOME=127.0.0.1', '-NoMessaging', '-NoAnalytics', '-ini:Engine:[HTTP]:bEnableHttp=false',
        '-unattended', '-nosplash', '-NoSound', '-RenderOffScreen', '-windowed', '-ResX=960', '-ResY=540', '-ForceRes',
        '-ExecCmds=Project.Character.PackagedLoopback', '-FORCELOGFLUSH',
        ('-ProjectLoopbackDir="{0}"' -f $root), ('-UserDir="{0}/{1}"' -f $root, $Side),
        ('-abslog="{0}/{1}.log"' -f $root, $Side)
    ) -join ' '
    $job = [Project.Testing.ProjectOwnedTestProcess]::Start($info)
    $games[$Side] = @{ Job = $job }
    $games[$Side].Out = $job.StandardOutput.ReadToEndAsync()
    $games[$Side].Err = $job.StandardError.ReadToEndAsync()
    Write-Host "Started $Side PID $($job.Id)"
}

function Wait-ProjectLoopback([string]$Stage, [scriptblock]$Ready) {
    while ($deadline.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
        foreach ($side in $games.Keys) {
            if ($games[$side].Job.WaitForExit(0)) { throw "$side exited before $Stage. See $root/$side.log" }
        }
        if (& $Ready) { return }
        Start-Sleep -Milliseconds 250
    }
    throw "Deadline exceeded waiting for $Stage. See $root"
}

function Test-ProjectLoopbackHost {
    $bound = @(Get-CimInstance -Namespace root/StandardCimv2 -ClassName MSFT_NetUDPEndpoint -Filter "LocalPort=$port")
    if (!$bound.Count) { return $false }
    if ($bound.Count -ne 1 -or $bound[0].OwningProcess -ne $games.host.Job.Id -or $bound[0].LocalAddress -ne '127.0.0.1') {
        throw "Expected an exclusive host loopback socket on port $port."
    }
    return $true
}

function Assert-ProjectLoopbackImage([string]$Path) {
    $frame = [Drawing.Bitmap]::new($Path)
    try {
        if ($frame.Width -lt 480 -or $frame.Height -lt 270 -or $frame.RawFormat.Guid -ne [Drawing.Imaging.ImageFormat]::Png.Guid) {
            throw "Expected a player viewport PNG at $Path."
        }
        # Sample the interior so a HUD over a blank scene does not qualify.
        $min = 1.0
        $max = 0.0
        for ($y = 3; $y -le 13; $y++) {
            for ($x = 3; $x -le 13; $x++) {
                $light = [double]$frame.GetPixel($x * $frame.Width / 16, $y * $frame.Height / 16).GetBrightness()
                $min = [Math]::Min($min, $light)
                $max = [Math]::Max($max, $light)
            }
        }
        if ($max - $min -lt 0.03) { throw "Blank player view at $Path." }
    } finally { $frame.Dispose() }
}

try {
    Start-ProjectLoopbackGame host "/Game/Project/Maps/Test/ClipMatrix_CleanMap?listen?game=/Script/ProjectSinglePlay.SinglePlayerGameMode -ProjectLoopbackHost -port=$port"
    Wait-ProjectLoopback 'owned host socket' { Test-ProjectLoopbackHost }
    Start-ProjectLoopbackGame client "127.0.0.1:$port"
    foreach ($phase in 0, 1) {
        Wait-ProjectLoopback "phase $phase" {
            (Test-Path -LiteralPath "$root/host-$phase.png") -and (Test-Path -LiteralPath "$root/client-$phase.png")
        }
        if (!(Test-ProjectLoopbackHost)) { throw 'Listen socket disappeared.' }
        $signal = @('crouch', 'finish')[$phase]
        New-Item -ItemType File -Path "$root/$signal" | Out-Null
    }
    $records = @{}
    $seen = @{}
    foreach ($side in $games.Keys) {
        $job = $games[$side].Job
        if (!$job.WaitForExit(20000) -or $job.ExitCode -ne 0 -or !$job.WaitForEmpty(5000)) { throw "$side failed clean shutdown." }
        $log = Get-Content -LiteralPath "$root/$side.log" -Raw
        $samples = [regex]::Matches($log, "LogProjectLoopback: Display: Captured $side phase=(\d) own=(\d+) remote=(\d+) headZ=(-?\d+\.\d+)")
        if ($samples.Count -ne 2 -or $log -match 'Client assembly failed|Fatal error|Assertion failed|Ensure condition failed') {
            throw "$side has incomplete evidence or runtime failure."
        }
        $own = $samples[0].Groups[2].Value
        $remote = $samples[0].Groups[3].Value
        foreach ($phase in 0, 1) {
            $sample = $samples[$phase]
            if ($sample.Groups[1].Value -ne "$phase" -or $sample.Groups[2].Value -ne $own -or
                $sample.Groups[3].Value -ne $remote -or $own -eq $remote) {
                throw "$side phase $phase has invalid player identity."
            }
            $path = "$root/$side-$phase.png"
            Assert-ProjectLoopbackImage $path
            $hash = (Get-FileHash -LiteralPath $path).Hash
            if ($seen[$hash]) { throw "Repeated player view $path." }
            $seen[$hash] = $true
        }
        $standing = [double]$samples[0].Groups[4].Value
        $crouched = [double]$samples[1].Groups[4].Value
        if ($standing - $crouched -le 15.0) { throw "$side remote head failed to follow crouch." }
        $records[$side] = @{ pid = $job.Id; own = $own; remote = $remote; standingZ = $standing; crouchedZ = $crouched }
    }
    if ($records.host.own -ne $records.client.remote -or $records.host.remote -ne $records.client.own) {
        throw 'Player identities disagree between processes.'
    }
} finally {
    $failed = @()
    foreach ($side in $games.Keys) {
        $game = $games[$side]
        try {
            if (!$game.Job.WaitForEmpty(0) -and !(Stop-ProjectOwnedTestProcess $game.Job)) { $failed += $side }
            if (![Threading.Tasks.Task]::WaitAll([Threading.Tasks.Task[]]@($game.Out, $game.Err), 5000)) { $failed += $side }
            else { Set-Content -LiteralPath "$root/$side-streams.log" -Value ($game.Out.Result + $game.Err.Result) }
        } catch { $failed += $side; Write-Warning $_ } finally { $game.Job.Dispose() }
    }
    if ($failed) { throw "Could not verify process cleanup or output for $failed." }
}

@{ configuration = 'Development'; executable_sha256 = (Get-FileHash $binary).Hash; port = $port; players = $records } |
    ConvertTo-Json -Depth 4 | Set-Content -Encoding Ascii -LiteralPath "$root/result.json"
Write-Host "Review the four player views under $root."
