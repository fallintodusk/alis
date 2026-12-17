# Capture the current viewport. The caller owns checkpoint state and visual review.
param(
    [ValidateRange(1,3600)][int]$CaptureTimeoutSeconds = 15,
    [ValidateRange(1,16)][int]$HighResMultiplier = 1,
    [ValidatePattern('^[\w-]+$')][string[]]$Checkpoints = @('inventory_open','drag_midway','drop_complete'),
    [string]$OutputDir = ''
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/../unit/persistent_editor_session.ps1"
$lock = Enter-ProjectTestSession
try {
    $session = Get-ProjectTestSession
    if (!$session) {
        Write-Warning 'No rendered persistent editor.'
        exit 2
    }
    if (!$OutputDir) {
        $OutputDir = Join-Path (Split-Path $sessionProject) ('Saved/Screenshots/Phase5/' + (Get-Date -Format 'yyyyMMdd_HHmmss'))
    }
    $folder = (New-Item -ItemType Directory -Force -Path $OutputDir).FullName
    $index = 0
    foreach ($checkpoint in $Checkpoints) {
        $index++
        $output = Join-Path $folder ('{0:D3}_{1}.png' -f $index, $checkpoint)
        $shot = (Join-Path $folder ([guid]::NewGuid().ToString('N') + '.png')).Replace('\','/')
        $command = 'HighResShot {0} filename="{1}"' -f $HighResMultiplier, $shot
        # UE acknowledges the saved file after writing it. A new directory entry can still be partial.
        $saved = 'LogClient: [^\r\n]*' + [regex]::Escape([IO.Path]::GetFileName($shot)) + '\r?\n'
        $null = Invoke-ProjectEditorRequest $session $command $saved $CaptureTimeoutSeconds
        $bytes = [IO.File]::ReadAllBytes($shot)
        if ($bytes.Length -lt 20 -or [Text.Encoding]::ASCII.GetString($bytes, $bytes.Length - 8, 4) -cne 'IEND') {
            throw "Incomplete screenshot for $checkpoint."
        }
        Move-Item -LiteralPath $shot -Destination $output -Force
        Write-Host "Captured $output"
        Complete-ProjectEditorRequest $session
    }
} catch [TimeoutException] { Write-Warning $_.Exception.Message; exit 3 }
catch { Write-Warning $_.Exception.Message; exit 1 }
finally { $lock.Dispose() }
exit 0
