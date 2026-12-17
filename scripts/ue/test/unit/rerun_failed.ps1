# Explicitly rerun failures from a completed automation batch.
param(
    # Explicit log path override; if not provided, auto-detection is used.
    [string]$LogPath = "",

    # How many RunTests sentinels to walk back. Default 1 = the most recent
    # run. Increase to rerun failures from a suite of runs.
    [int]$NSentinelsBack = 1,

    [int]$TimeoutSeconds = 300
)

$ErrorActionPreference = "Stop"
$root = (Resolve-Path "$PSScriptRoot\..\..").Path

# ---- Pick source log ----
if (-not $LogPath) {
    $candidates = @(
        (Join-Path $root "artifacts\persistent\editor.log"),
        (Get-ChildItem (Join-Path $root "artifacts\overnight") -Recurse -Filter "tests.log" -ErrorAction SilentlyContinue |
            Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName)
    )
    foreach ($c in $candidates) {
        if ($c -and (Test-Path $c)) { $LogPath = $c; break }
    }
}
if (-not $LogPath -or -not (Test-Path $LogPath)) {
    Write-Host "ERROR: no test log found." -ForegroundColor Red
    Write-Host "  Checked:" -ForegroundColor Gray
    Write-Host "    artifacts/persistent/editor.log" -ForegroundColor Gray
    Write-Host "    artifacts/overnight/**/tests.log" -ForegroundColor Gray
    Write-Host "  Pass -LogPath to override." -ForegroundColor Gray
    exit 2
}

Write-Host ""
Write-Host "--- rerun_failed ---" -ForegroundColor Cyan
Write-Host " SourceLog: $LogPath" -ForegroundColor Gray

# ---- Locate the N-th most recent RunTests sentinel ----
# UE's AutomationController emits "Session Started" and later "Automation
# Test Queue Empty" markers around each run. We scan backwards.
$logLines = Get-Content -Path $LogPath -ErrorAction Stop
$queueEmpties = @()
for ($i = 0; $i -lt $logLines.Count; $i++) {
    if ($logLines[$i] -match 'Automation Test Queue Empty [1-9]\d* tests performed\.') {
        $queueEmpties += $i
    }
}
if ($queueEmpties.Count -eq 0) {
    Write-Host "ERROR: no 'Automation Test Queue Empty' marker in log. No run to rerun from." -ForegroundColor Red
    exit 2
}

# Pick the target run's end-index. For NSentinelsBack=1 this is the last
# marker. For larger N we walk backwards.
$targetIdx = [Math]::Max(0, $queueEmpties.Count - $NSentinelsBack)
$runEndLine = $queueEmpties[$targetIdx]

# Run start: the line immediately after the previous "Queue Empty" (or the
# start of the log). That gives us a slice containing exactly one run.
$runStartLine = 0
if ($targetIdx -gt 0) {
    $runStartLine = $queueEmpties[$targetIdx - 1] + 1
}

$slice = $logLines[$runStartLine..$runEndLine] -join "`n"

# ---- Extract failed test paths ----
# UE format: `Test Completed. Result={Fail} Name={Class} Path={FullDotted}`
$failedPaths = [System.Collections.Generic.HashSet[string]]::new()
foreach ($m in [regex]::Matches($slice, 'Test Completed\. Result=\{Fail\} Name=\{[^}]+\} Path=\{([^}]+)\}')) {
    [void]$failedPaths.Add($m.Groups[1].Value.Trim())
}

$count = $failedPaths.Count
Write-Host " Failed tests found: $count" -ForegroundColor $(if ($count -gt 0) { "Yellow" } else { "Green" })

if ($count -eq 0) {
    Write-Host " Nothing to rerun." -ForegroundColor Green
    exit 0
}

# Print the reconstructed list so the operator sees what is being rerun.
foreach ($p in $failedPaths) { Write-Host "   - $p" -ForegroundColor Gray }

# ---- Compose filter and delegate to iterate.ps1 ----
if (@($failedPaths | Where-Object { $_ -match '[;,+^$*"\r\n]' }).Count) {
    Write-Warning 'Cannot safely rerun an automation path containing selectors.'
    exit 2
}
$filter = ($failedPaths | ForEach-Object { '^' + $_ + '$' }) -join '+'

Write-Host ""
Write-Host " Dispatching via iterate.ps1 -Mode Gate ..." -ForegroundColor Cyan
$iterate = Join-Path $PSScriptRoot "iterate.ps1"
& $iterate -TestFilter $filter -Mode Gate -TimeoutSeconds $TimeoutSeconds -CompileMode None
exit $LASTEXITCODE
