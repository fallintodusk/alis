# All editor clients hold the same exclusive file handle through their final observation.
$sessionDir = [IO.Path]::GetFullPath("$PSScriptRoot/../../artifacts/persistent")
$sessionPid = Join-Path $sessionDir 'editor.pid'
$sessionLog = Join-Path $sessionDir 'editor.log'
$sessionProject = [IO.Path]::GetFullPath("$PSScriptRoot/../../../../Alis.uproject")

function Enter-ProjectTestSession {
    [IO.Directory]::CreateDirectory($sessionDir) | Out-Null
    return [IO.File]::Open("$sessionDir/session.lock", 'OpenOrCreate', 'ReadWrite', 'None')
}

function Get-ProjectTestEditor {
    $configDir = "$PSScriptRoot/../../../config"
    . "$configDir/Resolve-UEConfig.ps1"
    $config = Resolve-UEConfig -ConfigDir $configDir
    return (Get-Item -LiteralPath "$($config.UE_PATH)/Engine/Binaries/Win64/UnrealEditor-Cmd.exe").FullName
}

function Initialize-ProjectEditorDesktop {
    . "$PSScriptRoot/../lib/owned_test_process.ps1"
    Initialize-ProjectOwnedTestProcess (Join-Path (Split-Path $sessionProject) 'tmp/test/editor/compile')
}

function Get-ProjectTestSession {
    param([string]$Map, [switch]$NoRHI, [switch]$ForStop, [switch]$AnyRHI)
    if (!(Test-Path -LiteralPath $sessionPid)) { return }
    # The updater reads the decimal PID on line one. Never trust a PID alone.
    $info = [IO.File]::ReadAllLines($sessionPid)
    if ($info.Count -ne 3 -or $info[0] -notmatch '^[1-9]\d*$' -or
        $info[1] -notmatch '^[a-f0-9]{32}$' -or $info[2] -notmatch '^\d+$') {
        throw 'Invalid editor session identity. Inspect editor.pid before removing stale state.'
    }
    $id = $info[1]
    $prefix = Join-Path $sessionDir $id
    $process = $null
    try { $process = [Diagnostics.Process]::GetProcessById([int]$info[0]) }
    catch [ArgumentException] {
        if (!$ForStop) { throw 'Editor exited. Run persistent_editor_stop.ps1 to clear its session.' }
        [IO.File]::Delete($sessionPid)
        return
    }
    $null = $process.Handle
    $line = (Get-CimInstance Win32_Process -Filter "ProcessId=$($process.Id)" -Property CommandLine).CommandLine
    if ($process.StartTime.Ticks -ne [long]$info[2] -or $process.Path -ne (Get-ProjectTestEditor) -or
        $line -notmatch ('(?i)"' + [regex]::Escape($sessionProject) + '"\s') -or
        $line -notmatch "(?:^|\s)-ProjectTestSession=$id(?:\s|$)") {
        throw 'Foreign or stale process. Refusing to control it.'
    }
    if (!$ForStop) {
        Initialize-ProjectEditorDesktop
        if (![Project.Testing.ProjectOwnedTestProcess+AutomationDesktop]::Contains($process, "ProjectTest$id")) {
            throw 'Cannot verify the isolated editor desktop. Stop the owned session before restarting.'
        }
        if ([IO.File]::ReadAllText("$prefix.ready") -cne $info[0]) { throw 'Wrong editor readiness marker.' }
        if ([IO.File]::Exists("$prefix.pending") -or [IO.File]::Exists("$prefix.command")) {
            throw 'Unfinished editor request. Stop and restart the session.'
        }
        if ($Map -and $line -notmatch ('\s"' + [regex]::Escape($Map) + '"\s')) { throw 'Editor map mismatch.' }
        $rhi = if ($NoRHI) { '-NullRHI' } else { '-RenderOffScreen' }
        if (!$AnyRHI -and $line -notmatch "\s$rhi(?:\s|$)") { throw 'Editor RHI mismatch.' }
    }
    return [pscustomobject]@{ Process = $process; Prefix = $prefix }
}

# The caller holds the session lock from identity check through startup and dispatch.
function Start-ProjectTestSession {
    param([string]$Map, [switch]$NoRHI, [int]$TimeoutSeconds = 180)
    if (!$Map) { $Map = '/MainMenuWorld/Maps/MainMenu_Persistent' }
    if ($Map -notmatch '^/[\w./-]+$') { throw 'Invalid editor startup map.' }
    . "$PSScriptRoot/owned_test_process.ps1"
    Assert-ProjectColdTestAvailable
    $id = [guid]::NewGuid().ToString('N')
    $rhi = if ($NoRHI) { '-NullRHI' } else { "-RenderOffScreen" }
    $arguments = @(
        ('"{0}"' -f $sessionProject), ('"{0}"' -f $Map), $rhi, "-ProjectTestSession=$id",
        '-unattended', '-nopause', '-nosplash', '-nosound', '-NoMessaging', '-FORCELOGFLUSH',
        # Reserve the listener only on explicit MCP requests after verifying port ownership.
        '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False',
        ('-abslog="{0}"' -f $sessionLog)
    )
    Initialize-ProjectEditorDesktop
    $desktop = [Project.Testing.ProjectOwnedTestProcess+AutomationDesktop]::new("ProjectTest$id")
    $proc = $null
    try {
        $proc = $desktop.Start((Get-ProjectTestEditor), ($arguments -join ' '))
        [IO.File]::WriteAllLines("$sessionDir/$id.pid", [string[]]@($proc.Id, $id, $proc.StartTime.Ticks))
        [IO.File]::Move("$sessionDir/$id.pid", $sessionPid)
        $clock = [Diagnostics.Stopwatch]::StartNew()
        while ($clock.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
            if ($proc.HasExited) { throw "Editor exited during startup ($($proc.ExitCode))." }
            if ([IO.File]::Exists("$sessionDir/$id.ready") -and [IO.File]::Exists($sessionLog) -and
                (Read-ProjectEditorLog 0) -match 'LogInit: Display: Engine is initialized\.') {
                $session = Get-ProjectTestSession -Map $Map -NoRHI:$NoRHI
                Write-Host "Editor ready (PID $($proc.Id), $Map, $rhi)."
                return $session
            }
            Start-Sleep -Milliseconds 200
        }
        throw "Editor startup timed out. Inspect $sessionLog."
    } catch {
        if (!$proc) { throw }
        if (!$proc.HasExited) { $proc.Kill(); $proc.WaitForExit(10000) | Out-Null }
        if ($proc.HasExited -and [IO.File]::Exists($sessionPid) -and [IO.File]::ReadAllLines($sessionPid)[1] -eq $id) {
            [IO.File]::Delete($sessionPid)
        }
        throw
    } finally { $desktop.Dispose() }
}

function Send-ProjectEditorCommand {
    param($Session, [string[]]$Commands)
    $prefix = $Session.Prefix
    $request = [guid]::NewGuid().ToString('N')
    $temp = "$prefix.$request.tmp"
    [IO.File]::WriteAllLines($temp, [string[]](@($request) + $Commands))
    [IO.File]::Move($temp, "$prefix.command")
    return $request
}

function Stop-ProjectTestSession {
    param([switch]$KeepLog)
    $session = Get-ProjectTestSession -ForStop
    if (!$session) { return }
    $proc = $session.Process
    $prefix = $session.Prefix
    if (![IO.File]::Exists("$prefix.command") -and [IO.File]::Exists("$prefix.ready")) {
        $null = Send-ProjectEditorCommand $session 'Automation Now; SoftQuit'
    }
    if (!$proc.WaitForExit(30000)) {
        Write-Warning 'Editor did not quit cleanly. Stopping the owned process.'
        $proc.Kill()
        if (!$proc.WaitForExit(10000)) { throw 'Editor failed to stop.' }
    }
    Write-Host "Editor $($proc.Id) exited ($($proc.ExitCode))."
    foreach ($path in @("$prefix.command", "$prefix.ready", "$prefix.pending", $sessionPid)) {
        [IO.File]::Delete($path)
    }
    if (!$KeepLog -and [IO.File]::Exists($sessionLog)) {
        [IO.File]::Move($sessionLog, "$prefix.log")
    }
}

function Read-ProjectEditorLog {
    param([long]$Offset)
    $file = [IO.File]::Open($sessionLog, 'Open', 'Read', 'ReadWrite')
    try {
        if ($file.Length -lt $Offset) { throw 'Editor log truncated.' }
        $file.Position = $Offset
        $reader = [IO.StreamReader]::new($file)
        try { return $reader.ReadToEnd() } finally { $reader.Dispose() }
    } finally { $file.Dispose() }
}

function Invoke-ProjectEditorRequest {
    param($Session, [string[]]$Commands, [string]$Terminal, [int]$TimeoutSeconds,
          [int]$IdleTimeoutSeconds = 0, [int]$PollMs = 100)
    # A timeout, interruption or ambiguous result leaves the session quarantined.
    [IO.File]::Open("$($Session.Prefix).pending", 'CreateNew', 'Write', 'None').Dispose()
    $offset = (Get-Item -LiteralPath $sessionLog).Length
    $request = Send-ProjectEditorCommand $Session $Commands
    $ack = "LogProjectIntegrationTestsPersistent: Display: Request $request\r?\n"
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $lastActivity = 0
    $length = 0
    do {
        if ($Session.Process.HasExited) { throw [InvalidOperationException]::new('Editor exited during request.') }
        $text = Read-ProjectEditorLog $offset
        if ($text.Length -lt $length) { throw 'Request log truncated.' }
        if ($text.Length -gt $length) {
            $length = $text.Length
            $lastActivity = $clock.Elapsed.TotalSeconds
            $match = [regex]::Match($text, $ack)
            if ($match.Success) {
                $slice = $text.Substring($match.Index + $match.Length)
                if ($slice -match 'LogProjectIntegrationTestsPersistent: Display: Request ') { throw 'Overlapping editor commands.' }
                if ($slice -match $Terminal) { return $slice }
            }
        }
        if ($IdleTimeoutSeconds -and $clock.Elapsed.TotalSeconds - $lastActivity -ge $IdleTimeoutSeconds) { break }
        Start-Sleep -Milliseconds $PollMs
    } while ($clock.Elapsed.TotalSeconds -lt $TimeoutSeconds)
    throw [TimeoutException]::new('No confirmed editor response before timeout. Restart the session.')
}

function Complete-ProjectEditorRequest {
    param($Session)
    [IO.File]::Delete("$($Session.Prefix).pending")
}

function Invoke-ProjectLiveCoding {
    param($Session, [int]$TimeoutSeconds, [int]$PollMs = 100)
    if (Get-Process -ErrorAction Stop | Where-Object {
        $_.Id -ne $Session.Process.Id -and $_.ProcessName -like 'UnrealEditor*'
    }) {
        throw 'Live Coding refused while another editor is open. Use -CompileMode None only for verified unchanged binaries.'
    }
    $terminal = 'LogLiveCoding: (?:Display|Warning|Error): Live coding (?:succeeded|failed|cancelled|canceled)[^\r\n]*\r?\n'
    $slice = Invoke-ProjectEditorRequest $Session 'LiveCoding.CompileSync' $terminal $TimeoutSeconds -PollMs $PollMs
    $status = [regex]::Matches($slice, $terminal)
    if ($status.Count -ne 1 -or $status[0].Value.Trim() -notmatch '^LogLiveCoding: Display: Live coding succeeded(, no code changes detected)?$') {
        throw "Live Coding refused. Rebuild and restart. $($status.Value)"
    }
    Write-Host $status[0].Value.Trim()
    Complete-ProjectEditorRequest $Session
}
