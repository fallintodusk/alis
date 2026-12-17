param([switch]$KeepLog)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/persistent_editor_session.ps1"
$lock = Enter-ProjectTestSession
try { Stop-ProjectTestSession -KeepLog:$KeepLog }
catch { Write-Warning $_.Exception.Message; exit 2 }
finally { $lock.Dispose() }
exit 0
