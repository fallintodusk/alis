param(
    [ValidatePattern('^/[\w./-]+$')][string]$Map,
    [int]$TimeoutSeconds = 180,
    [switch]$NoRHI,
    [switch]$Mcp,
    [switch]$Force
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/persistent_editor_session.ps1"

function Test-ProjectEditorListener {
    param([int]$Port, $Session)
    $listeners = @(Get-CimInstance -Namespace root/StandardCimv2 -ClassName MSFT_NetTCPConnection -Filter "State=2 AND LocalPort=$Port")
    if (!$listeners.Count) { return $false }
    if (!$Session -or $listeners.Count -ne 1 -or $listeners[0].LocalAddress -ne '127.0.0.1' -or
        $listeners[0].OwningProcess -ne $Session.Process.Id) {
        throw "MCP port $Port is not exclusive to the automation editor on loopback. Leaving the listener untouched."
    }
    return $true
}

$lock = Enter-ProjectTestSession
try {
    if ($Mcp -and $Force) { throw 'Request MCP on a verified session without -Force.' }
    if ($Force) { Stop-ProjectTestSession }
    $session = Get-ProjectTestSession -Map $Map -NoRHI:$NoRHI
    if ($Mcp) {
        $configDir = "$PSScriptRoot/../../../config"
        . "$configDir/Resolve-UEConfig.ps1"
        $launcher = (Resolve-UEConfig -ConfigDir $configDir).UE_PATH
        $probe = @("$PSScriptRoot/../../update/probe_unreal_mcp.py",
            (Join-Path (Split-Path $sessionProject) '.mcp.json'), $sessionProject, $launcher)
        $port = & python @probe --config-only
        if ($LASTEXITCODE -ne 0 -or !$port) { throw 'Invalid Unreal MCP endpoint.' }
        $listening = Test-ProjectEditorListener $port $session
    }
    if (!$session) {
        $session = Start-ProjectTestSession -Map $Map -NoRHI:$NoRHI -TimeoutSeconds $TimeoutSeconds
    } else {
        Write-Host "Editor ready (PID $($session.Process.Id))."
    }
    if ($Mcp) {
        $terminal = 'LogModelContextProtocol: MCP server(?: has no active instance|: running=\d+, port=\d+)\r?\n'
        $running = $false
        if ($listening) {
            # Epic can keep its HTTP listener after the MCP routes have stopped.
            $slice = Invoke-ProjectEditorRequest $session 'ModelContextProtocol.DumpState' $terminal 30
            Complete-ProjectEditorRequest $session
            $running = $slice -match "MCP server: running=1, port=$port\r?\n"
            if (!$running -and $slice -notmatch 'MCP server has no active instance') {
                throw 'MCP state differs from the configured listener. Refusing to replace it.'
            }
        }
        if (!$running) {
            $commands = @("ModelContextProtocol.StartServer $port", 'ModelContextProtocol.DumpState')
            $slice = Invoke-ProjectEditorRequest $session $commands $terminal 30
            Complete-ProjectEditorRequest $session
            if ($slice -notmatch "MCP server: running=1, port=$port\r?\n" -or !(Test-ProjectEditorListener $port $session)) {
                throw 'Unconfirmed Unreal MCP listener.'
            }
        }
        & python @probe --expected-pid $session.Process.Id
        if ($LASTEXITCODE -ne 0) { throw 'Unreal MCP identity or tool discovery failed.' }
    }
    exit 0
} catch { Write-Warning $_.Exception.Message; exit 2 }
finally { $lock.Dispose() }
