param([int]$TimeoutSeconds = 60, [int]$PollMs = 100)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/persistent_editor_session.ps1"
$lock = Enter-ProjectTestSession
try {
    $session = Get-ProjectTestSession -AnyRHI
    if (!$session) { Write-Warning 'No persistent editor.'; exit 2 }
    Invoke-ProjectLiveCoding $session $TimeoutSeconds $PollMs
} catch [TimeoutException] { Write-Warning $_.Exception.Message; exit 124 }
catch { Write-Warning $_.Exception.Message; exit 1 }
finally { $lock.Dispose() }
exit 0
