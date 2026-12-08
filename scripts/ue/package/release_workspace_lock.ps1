# License terms: see repository root LICENSE.

function Enter-ProjectReleaseWorkspaceLock {
    param([Parameter(Mandatory = $true)][string]$WorkspaceRoot)

    $workspace = [IO.Path]::GetFullPath($WorkspaceRoot).TrimEnd('\', '/')
    $lockPath = "$workspace.lock"
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $workspace))
    try {
        return [IO.File]::Open($lockPath, [IO.FileMode]::OpenOrCreate,
            [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
    }
    catch {
        $failure = $_.Exception.GetBaseException()
        if ($failure -is [IO.IOException] -and ($failure.HResult -band 0xffff) -in 32, 33) {
            throw "Release workspace is busy: $workspace. Retry after the other operation finishes."
        }
        throw
    }
}
