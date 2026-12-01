# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.
#
# Render one raw camera move from a shot plan into Saved/CinematicRaw/<id>/.
#
# These are disposable takes for a human to cut later. This is NOT the release
# route: it binds to no Candidate and touches nothing under Saved/CinematicRelease,
# Saved/PackageRelease or Saved/Validation. Contract: docs/cinematics/raw_capture.md

#Requires -Version 5.1

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$PlanPath,

    # Composition iteration: 480x270, one temporal sample, Dev preset. Answers
    # "is the framing and the motion right" in about a third of the time and a
    # twentieth of the disk. Streaming and camera path are untouched, so what a
    # preview shows about void walls and composition holds at production.
    # Promoted into Saved/CinematicRaw/<id>_preview/, never mistaken for a take.
    [switch]$Preview
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
$driver = Join-Path $PSScriptRoot 'shot_capture_editor.py'
$contract = Join-Path $PSScriptRoot 'shot_capture_contract.py'
$runId = [Guid]::NewGuid().ToString('N')
$workRoot = Join-Path $projectRoot "tmp\cinematic\shot_capture\$runId"
$renderRoot = Join-Path $workRoot 'render'
$statusPath = Join-Path $workRoot 'status.json'
$logPath = Join-Path $workRoot 'editor.log'

function Assert-Shot {
    param([bool]$Condition, [string]$Message)
    if (-not $Condition) { throw $Message }
}

function Assert-ShotMaster {
    param($Stream, [int]$Frames, [int]$Width, [int]$Height, [int]$Fps)

    Assert-Shot ([int]$Stream.nb_read_frames -eq $Frames) `
        "Master carries $($Stream.nb_read_frames) frames. Expected $Frames."
    Assert-Shot ([int]$Stream.width -eq $Width -and [int]$Stream.height -eq $Height) `
        "Master is $($Stream.width)x$($Stream.height). Expected ${Width}x${Height}."
    $rate = ([string]$Stream.avg_frame_rate).Split('/')
    Assert-Shot ($rate.Count -eq 2 -and $rate[0] -match '^\d+$' -and $rate[1] -match '^[1-9]\d*$' -and
        [long]$rate[0] -eq $Fps * [long]$rate[1]) `
        "Master frame rate is $($Stream.avg_frame_rate). Expected $Fps fps."
}

function Get-ShotTool {
    param([string]$Name, [string]$Fallback)
    $command = Get-Command $Name -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    if (Test-Path -LiteralPath $Fallback -PathType Leaf) { return $Fallback }
    throw "$Name is unavailable."
}

function Clear-ShotCaptureEnvironment {
    foreach ($name in @('PROJECT_CINEMATIC_SHOT_PLAN', 'PROJECT_CINEMATIC_SHOT_PLAN_SHA256', 'PROJECT_CINEMATIC_SHOT_STATUS',
            'PROJECT_CINEMATIC_SHOT_PREVIEW', 'PROJECT_CINEMATIC_SHOT_OUTPUT')) {
        [Environment]::SetEnvironmentVariable($name, $null, 'Process')
    }
}

function Remove-ShotCaptureRenderScratch {
    param([Parameter(Mandatory = $true)][string]$Path)

    $scratchRoot = [IO.Path]::GetFullPath((Join-Path $projectRoot 'tmp\cinematic\shot_capture'))
    $resolved = [IO.Path]::GetFullPath($Path)
    Assert-Shot ($resolved.StartsWith($scratchRoot + [IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase)) `
        "Refusing to remove capture scratch outside $scratchRoot"
    if (Test-Path -LiteralPath $resolved) {
        Remove-Item -LiteralPath $resolved -Recurse -Force -ErrorAction Stop
    }
}

$editorPid = $null
try {
$resolvedPlan = if ([IO.Path]::IsPathRooted($PlanPath)) { [IO.Path]::GetFullPath($PlanPath) }
    else { [IO.Path]::GetFullPath((Join-Path $projectRoot $PlanPath)) }
Assert-Shot (Test-Path -LiteralPath $resolvedPlan -PathType Leaf) "Shot plan does not exist: $resolvedPlan"
$python = (Get-Command python -CommandType Application -ErrorAction Stop |
    Select-Object -First 1).Source
$frozenPlan = Join-Path $workRoot 'plan.json'
$preparedJson = & $python -B $contract freeze $resolvedPlan $frozenPlan
Assert-Shot ($LASTEXITCODE -eq 0) 'Shot plan validation failed before editor launch.'
$prepared = $preparedJson | ConvertFrom-Json
$plan = $prepared.plan
$planHash = [string]$prepared.sha256
$expectedFrames = [int][Math]::Round([double]$plan.duration * [int]$plan.fps)

if ($plan.map -like '/ProjectWorldData/*') {
    $mapFile = Join-Path $projectRoot ('Plugins\World\ProjectWorldData\Content' +
        (($plan.map -replace '^/ProjectWorldData', '') -replace '/', '\') + '.umap')
    Assert-Shot (Test-Path -LiteralPath $mapFile -PathType Leaf) "Shot map does not exist on disk: $mapFile"
}

$existingEditors = @(Get-CimInstance Win32_Process -Filter "Name = 'UnrealEditor.exe'" |
    Where-Object { $_.CommandLine -match [regex]::Escape($projectRoot) })
Assert-Shot ($existingEditors.Count -eq 0) `
    'Capture waits until the editor is closed: a project editor is already running.'

. (Join-Path $projectRoot 'scripts\config\Resolve-UEConfig.ps1')
$config = Resolve-UEConfig -ConfigDir (Join-Path $projectRoot 'scripts\config')
$editor = Join-Path $config.UE_PATH 'Engine\Binaries\Win64\UnrealEditor.exe'
Assert-Shot (Test-Path -LiteralPath $editor -PathType Leaf) 'Launcher UnrealEditor.exe is unavailable.'
$ffprobe = Get-ShotTool -Name 'ffprobe' -Fallback 'C:\Program Files\Kdenlive\bin\ffprobe.exe'
$ffmpeg = Get-ShotTool -Name 'ffmpeg' -Fallback 'C:\Program Files\Kdenlive\bin\ffmpeg.exe'
New-Item -ItemType Directory -Path $renderRoot -Force | Out-Null

if ($Preview) {
    $env:PROJECT_CINEMATIC_SHOT_PREVIEW = '1'
    Write-Host '[ShotCapture] PREVIEW: 480x270, one sample, composition only'
}
$env:PROJECT_CINEMATIC_SHOT_PLAN = $frozenPlan
$env:PROJECT_CINEMATIC_SHOT_PLAN_SHA256 = $planHash
$env:PROJECT_CINEMATIC_SHOT_STATUS = $statusPath
$env:PROJECT_CINEMATIC_SHOT_OUTPUT = $renderRoot
$launchUtc = [DateTime]::UtcNow
Write-Host "[ShotCapture] $($plan.id): $expectedFrames frames at $($plan.fps) fps on $($plan.map)"
Start-Process -FilePath 'cmd.exe' -WindowStyle Hidden -WorkingDirectory $projectRoot -ArgumentList @(
    '/c', 'scripts\ue\run\run_editor.bat', $plan.map,
    ('-ExecCmds="py {0}"' -f $driver),
    '-unattended', '-RenderOffscreen', '-NoSplash', '-NoSound',
    ('-abslog={0}' -f $logPath)) | Out-Null
Clear-ShotCaptureEnvironment

$timeout = if ($plan.timeout_seconds) { [int]$plan.timeout_seconds } else { 5400 }
$deadline = [DateTime]::UtcNow.AddSeconds($timeout)
$editorProcess = $null
do {
    Start-Sleep -Milliseconds 500
    $editorProcess = Get-CimInstance Win32_Process -Filter "Name = 'UnrealEditor.exe'" |
        Where-Object {
            $_.CreationDate.ToUniversalTime() -ge $launchUtc.AddSeconds(-2) -and
            $_.CommandLine -match [regex]::Escape($logPath)
        } | Select-Object -First 1
} while (-not $editorProcess -and [DateTime]::UtcNow -lt $deadline)
Assert-Shot ($null -ne $editorProcess) 'Capture editor did not start.'
$editorPid = [int]$editorProcess.ProcessId

$lastState = ''
while ([DateTime]::UtcNow -lt $deadline) {
    $process = Get-Process -Id $editorPid -ErrorAction SilentlyContinue
    if ($process -and $process.MainWindowTitle -eq 'Restore Packages') {
        throw 'Unreal recovery dialog blocked the unattended capture.'
    }
    if (Test-Path -LiteralPath $statusPath -PathType Leaf) {
        try {
            $status = Get-Content -LiteralPath $statusPath -Raw | ConvertFrom-Json
            if ($status.state -ne $lastState) {
                Write-Host "[ShotCapture] state=$($status.state)"
                $lastState = $status.state
            }
            if ($status.state -in @('finished', 'error')) { break }
        }
        catch [System.ArgumentException] { }
    }
    # The editor can die during MRQ finalize, after the master is written but
    # before the driver records a result. Without this the loop would poll a
    # status stuck on 'rendering' until the timeout.
    if (-not $process) {
        throw "Capture editor exited while state was '$lastState'. Log: $logPath"
    }
    Start-Sleep -Seconds 2
}
Assert-Shot (Test-Path -LiteralPath $statusPath -PathType Leaf) 'Capture published no status.'
$status = Get-Content -LiteralPath $statusPath -Raw | ConvertFrom-Json
Assert-Shot ($status.state -ceq 'finished' -and $status.success) `
    "Shot capture failed: $($status.reason)"
# The editor opens a fallback world when the requested map fails to load and then
# renders a valid capture of the wrong place. That has happened here.
Assert-Shot ($status.map -ceq [string]$plan.map) `
    "Requested map '$($plan.map)' but the capture recorded '$($status.map)'."
Assert-Shot ($status.id -ceq [string]$plan.id) 'The capture status belongs to another shot.'
Assert-Shot ($status.plan_sha256 -ceq $planHash) 'The editor did not consume the validated plan.'

$rendered = @(Get-ChildItem -LiteralPath $renderRoot -Recurse -File |
    Where-Object { $_.Extension -in @('.mov', '.mp4', '.avi') })
Assert-Shot ($rendered.Count -eq 1) "Expected one video master; got $($rendered.Count)."
$master = $rendered[0]

$probeJson = & $ffprobe -v error -select_streams v:0 -count_frames `
    -show_entries 'stream=width,height,nb_read_frames,avg_frame_rate:format=duration' -of json $master.FullName
Assert-Shot ($LASTEXITCODE -eq 0) 'ffprobe could not read the video master.'
$probe = ($probeJson -join "`n") | ConvertFrom-Json
Assert-Shot (@($probe.streams).Count -eq 1) 'ffprobe found no video stream to verify.'
$stream = $probe.streams[0]
$width, $height = if ($Preview) { 480, 270 }
    elseif ($plan.resolution) { $plan.resolution }
    else { $status.width, $status.height }
Assert-ShotMaster $stream $expectedFrames $width $height ([int]$plan.fps)
$measuredFrames = [int]$stream.nb_read_frames
$measuredSeconds = [double]$probe.format.duration

$finalName = if ($Preview) { "$($plan.id)_preview" } else { [string]$plan.id }
$finalRoot = Join-Path $projectRoot "Saved\CinematicRaw\$finalName"
$bundleRoot = Join-Path $workRoot 'bundle'
New-Item -ItemType Directory -Path $bundleRoot -Force | Out-Null
$promoted = Join-Path $bundleRoot ("{0}{1}" -f $finalName, $master.Extension)
Move-Item -LiteralPath $master.FullName -Destination $promoted -Force
$bundlePlan = Join-Path $bundleRoot 'plan.json'
$bundleLog = Join-Path $bundleRoot 'editor.log'
Copy-Item -LiteralPath $frozenPlan -Destination $bundlePlan
Copy-Item -LiteralPath $logPath -Destination $bundleLog
$daylightJson = & $python -B $contract verify $bundlePlan $planHash $bundleLog ([int]$status.temporal_samples)
Assert-Shot ($LASTEXITCODE -eq 0) 'Shot evidence verification failed.'
$daylightEvidence = $daylightJson | ConvertFrom-Json

# MRQ producing bytes is not evidence that the bytes show anything, so pull three
# frames out for a look.
$framesRoot = Join-Path $bundleRoot 'frames'
New-Item -ItemType Directory -Path $framesRoot -Force | Out-Null
$frameMarks = [ordered]@{
    first  = 0.0
    middle = [Math]::Round($measuredSeconds / 2, 3)
    last   = [Math]::Round([Math]::Max($measuredSeconds - 0.2, 0), 3)
}
foreach ($mark in $frameMarks.GetEnumerator()) {
    & $ffmpeg -loglevel error -y -ss $mark.Value -i $promoted -frames:v 1 `
        (Join-Path $framesRoot "$($mark.Key).png") | Out-Null
    Assert-Shot ($LASTEXITCODE -eq 0) "Could not extract the $($mark.Key) verification frame."
}

$relativeMaster = (Join-Path $finalRoot (Split-Path -Leaf $promoted)).Substring(
    $projectRoot.Length).TrimStart('\', '/').Replace('\', '/')
$frameSha256 = [ordered]@{}
foreach ($name in @('first', 'middle', 'last')) {
    $frameSha256[$name] = (Get-FileHash -LiteralPath (Join-Path $framesRoot "$name.png") `
        -Algorithm SHA256).Hash.ToLowerInvariant()
}
[IO.File]::WriteAllText(
    (Join-Path $bundleRoot 'receipt.json'),
    (([ordered]@{
        schema_version = 1
        status         = 'accepted'
        id             = $finalName
        map            = [string]$status.map
        sequence       = [string]$status.sequence
        camera_binding = [string]$status.camera_binding
        preset         = [string]$status.preset
        scalability    = [int]$status.scalability
        engine_version = [string]$status.engine_version
        daylight       = $plan.daylight
        daylight_evidence = $daylightEvidence
        include_ui     = $status.include_ui
        widget_renderer_enabled = $status.widget_renderer_enabled
        seconds        = $measuredSeconds
        frames         = $measuredFrames
        width          = [int]$stream.width
        height         = [int]$stream.height
        fps            = [int]$plan.fps
        captured       = [DateTime]::UtcNow.ToString('o')
        plan_sha256    = $planHash
        editor_log_sha256 = (Get-FileHash -LiteralPath $bundleLog `
            -Algorithm SHA256).Hash.ToLowerInvariant()
        master_path    = $relativeMaster
        master_sha256  = (Get-FileHash -LiteralPath $promoted `
            -Algorithm SHA256).Hash.ToLowerInvariant()
        frame_sha256   = $frameSha256
    }) | ConvertTo-Json -Depth 4),
    (New-Object Text.UTF8Encoding($false)))

if (Test-Path -LiteralPath $finalRoot) { Remove-Item -LiteralPath $finalRoot -Recurse -Force }
Move-Item -LiteralPath $bundleRoot -Destination $finalRoot

# The driver quits the editor after writing its result, so the process can still
# be shutting down here. Wait it out, or the next capture in a sequence refuses
# because it sees a project editor still holding the project.
for ($i = 0; $i -lt 60 -and (Get-Process -Id $editorPid -ErrorAction SilentlyContinue); $i++) {
    Start-Sleep -Seconds 1
}
if (Test-Path -LiteralPath $workRoot) { Remove-ShotCaptureRenderScratch -Path $workRoot }
Write-Host "[ShotCapture] ACCEPTED $($plan.id): $([Math]::Round($measuredSeconds,2))s, $measuredFrames frames, $($probe.streams[0].width)x$($probe.streams[0].height)"
Write-Host "[ShotCapture] $finalRoot"
exit 0
}
catch {
    Clear-ShotCaptureEnvironment
    if ($editorPid -and (Get-Process -Id $editorPid -ErrorAction SilentlyContinue)) {
        Stop-Process -Id $editorPid -Force -ErrorAction SilentlyContinue
        Wait-Process -Id $editorPid -Timeout 30 -ErrorAction SilentlyContinue
    }
    foreach ($largePath in @($renderRoot, (Join-Path $workRoot 'bundle'))) {
        if (Test-Path -LiteralPath $largePath) {
            Remove-ShotCaptureRenderScratch -Path $largePath
        }
    }
    throw
}
