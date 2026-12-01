#Requires -Version 5.1
# License terms: see repository root LICENSE.

function New-ProjectReleaseJournal {
    param([string]$ProjectRoot, [string]$ReleaseTag)

    $attempt = Join-Path $ProjectRoot ("tmp/release/logs/$ReleaseTag/" + [Guid]::NewGuid().ToString('N'))
    try {
        New-Item -ItemType Directory -Path $attempt -Force -ErrorAction Stop | Out-Null
        $journal = Join-Path $attempt 'progress.jsonl'
        Write-Host "[Release] Progress log $journal"
        return $journal
    }
    catch {
        Write-Warning "Release diagnostics could not create $attempt" -WarningAction Continue
    }
}

function Protect-ProjectReleaseDiagnosticText {
    param([string]$Text)

    $Text = $Text -replace '(?im)\b((?:proxy-)?authorization|(?:access[_-]?)?token|password|passphrase|(?:client[_-]?)?secret|api[_-]?key)["'']?\s*[:=]\s*[^\r\n]*', '$1=[redacted]'
    $Text = $Text -replace '(?i)(https?://)[^/\s@]+@', '$1[redacted]@'
    if ($Text -match '(?i)-----\s*(BEGIN|END) [^-]*PRIVATE KEY') { return '[private key material omitted]' }
    return $Text
}

function Save-ProjectReleaseDiagnostics {
    param([string[]]$Paths)

    $journal = Get-Variable ProjectReleaseProgressPath -ValueOnly -ErrorAction SilentlyContinue
    if (!$journal) { return }
    $relative = 'diagnostics/' + [Guid]::NewGuid().ToString('N')
    $destination = Join-Path (Split-Path -Parent $journal) $relative
    $ordinal = 0
    foreach ($path in ($Paths | Where-Object { $_ } | Select-Object -Unique)) {
        try {
            if (!(Test-Path -LiteralPath $path -PathType Leaf -ErrorAction Stop)) { continue }
            $item = Get-Item -LiteralPath $path -ErrorAction Stop
            if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { continue }
            $text = (Get-Content -LiteralPath $item.FullName -Tail 80 -ErrorAction Stop) -join "`n"
            $text = Protect-ProjectReleaseDiagnosticText -Text $text
            if ($text.Length -gt 16384) { $text = $text.Substring($text.Length - 16384) }
            New-Item -ItemType Directory -Path $destination -Force -ErrorAction Stop | Out-Null
            $name = '{0:D2}-{1}.excerpt.txt' -f (++$ordinal), $item.Name
            [IO.File]::WriteAllText((Join-Path $destination $name), $text)
            "$relative/$name"
        }
        catch {
            Write-Warning "Release diagnostics could not retain $path" -WarningAction Continue
        }
    }
}

function Write-ProjectReleaseProgress {
    param(
        [Parameter(Mandatory)][ValidateSet('RUN', 'WAIT', 'PASS', 'FAIL', 'SKIP', 'INFO', 'WARN')][string]$Status,
        [Parameter(Mandatory)][string]$Stage,
        [Diagnostics.Stopwatch]$Clock,
        [string]$LogPath,
        [Nullable[int]]$ExitCode,
        [string]$Outcome,
        [string]$Message,
        [string]$ErrorMessage,
        [string[]]$Diagnostics
    )

    $elapsed = if ($Clock) { [Math]::Round($Clock.Elapsed.TotalSeconds, 1) }
    $duration = if ($Clock) { " (${elapsed}s)" } else { '' }
    $exitDetail = if ($null -ne $ExitCode) { " (exit $ExitCode)" } else { '' }
    $outcomeDetail = if ($Outcome) { " [$Outcome]" } else { '' }
    Write-Host "[$Status] $Stage$duration$exitDetail$outcomeDetail"
    if ($LogPath -and $Status -eq 'RUN') { Write-Host "      Log $LogPath" }
    if ($Message) {
        $safeMessage = Protect-ProjectReleaseDiagnosticText -Text $Message
        $detail = $safeMessage.Substring(0, [Math]::Min(2048, $safeMessage.Length))
        Write-Host "      $detail"
    }

    $journal = Get-Variable ProjectReleaseProgressPath -ValueOnly -ErrorAction SilentlyContinue
    if ($journal) {
        try {
            $failure = if ($ErrorMessage) {
                $safeMessage = Protect-ProjectReleaseDiagnosticText -Text $ErrorMessage
                $safeMessage.Substring(0, [Math]::Min(2048, $safeMessage.Length))
            }
            $event = [ordered]@{
                utc = [DateTime]::UtcNow.ToString('o')
                stage = $Stage
                status = $Status
                elapsed_seconds = $elapsed
                log = $LogPath
                exit_code = $ExitCode
                outcome = $Outcome
                error = $failure
                diagnostics = @($Diagnostics | Where-Object { $_ })
            }
            if ($Message) { $event['message'] = $detail }
            [IO.File]::AppendAllText($journal, ($event | ConvertTo-Json -Compress) + "`n")
        }
        catch {
            Write-Warning "Release diagnostics could not write to $journal" -WarningAction Continue
        }
    }
}

function Wait-ProjectReleaseProcess {
    param(
        [Parameter(Mandatory)]$Process,
        [Parameter(Mandatory)][string]$Stage,
        [Parameter(Mandatory)][Diagnostics.Stopwatch]$Clock,
        [int]$TimeoutSeconds,
        [string]$LogPath
    )

    $bounded = $PSBoundParameters.ContainsKey('TimeoutSeconds')
    if ($TimeoutSeconds -lt 0) { throw 'The process timeout must be nonnegative.' }
    if ($bounded -and $TimeoutSeconds -eq 0) { return $Process.WaitForExit(0) }
    $remaining = if ($bounded) { ($TimeoutSeconds * 1000L) - $Clock.ElapsedMilliseconds }
    while (-not $bounded -or $remaining -gt 0) {
        $wait = if ($bounded) { [Math]::Min(30000, $remaining) } else { 30000 }
        if ($Process.WaitForExit([int]$wait)) { return $true }
        if ($bounded -and $wait -eq $remaining) { return $false }
        Write-ProjectReleaseProgress -Status WAIT -Stage $Stage -Clock $Clock -LogPath $LogPath
        if ($bounded) { $remaining = ($TimeoutSeconds * 1000L) - $Clock.ElapsedMilliseconds }
    }
    return $false
}

function Invoke-ProjectReleaseStage {
    param([string]$Stage, [scriptblock]$Operation, [string]$LogPath)

    Write-ProjectReleaseProgress -Status RUN -Stage $Stage -LogPath $LogPath
    $clock = [Diagnostics.Stopwatch]::StartNew()
    try {
        & $Operation
        Write-ProjectReleaseProgress -Status PASS -Stage $Stage -Clock $clock -LogPath $LogPath
    }
    catch {
        Write-ProjectReleaseProgress -Status FAIL -Stage $Stage -Clock $clock -LogPath $LogPath `
            -ErrorMessage $_.Exception.Message
        throw
    }
}
