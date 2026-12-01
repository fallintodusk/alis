#Requires -Version 5.1
# License terms: see repository root LICENSE.

. (Join-Path $PSScriptRoot '../../../package/release_progress.ps1')

function Write-ProjectWorldPackagedStage {
    param(
        [Parameter(Mandatory)][string]$Name,
        [string]$LogPath
    )

    Write-ProjectReleaseProgress -Status INFO -Stage $Name -LogPath $LogPath
}

function Invoke-ProjectWorldPackagedGame {
    param(
        [Parameter(Mandatory)][string]$Executable,
        [Parameter(Mandatory)][string[]]$Arguments,
        [Parameter(Mandatory)][string]$Stage,
        [string]$LogPath,
        [Parameter(Mandatory)][ValidateRange(0, 2147483647)][int]$TimeoutSeconds,
        [Parameter(Mandatory)][string]$TimeoutMessage
    )

    Write-ProjectReleaseProgress -Status RUN -Stage $Stage -LogPath $LogPath
    $clock = [Diagnostics.Stopwatch]::StartNew()
    try {
        $process = Start-Process -FilePath $Executable -ArgumentList $Arguments `
            -WorkingDirectory (Split-Path -Parent $Executable) -WindowStyle Hidden -PassThru
        $clock.Restart()
        if (-not (Wait-ProjectReleaseProcess -Process $process -Stage $Stage -Clock $clock `
                -TimeoutSeconds $TimeoutSeconds -LogPath $LogPath)) {
            Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
            throw $TimeoutMessage
        }
        $code = $process.ExitCode
        $status = if ($code -eq 0) { 'PASS' } else { 'FAIL' }
        $reason = if ($code -ne 0) { "Packaged game exited with code $code." }
        Write-ProjectReleaseProgress -Status $status -Stage $Stage -Clock $clock -LogPath $LogPath `
            -ExitCode $code -ErrorMessage $reason
        return $code
    }
    catch {
        Write-ProjectReleaseProgress -Status FAIL -Stage $Stage -Clock $clock -LogPath $LogPath `
            -ErrorMessage $_.Exception.Message
        throw
    }
}
