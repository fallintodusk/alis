[CmdletBinding()]
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$MirrorArgs
)

$ErrorActionPreference = "Stop"

$GitExec = (& git --exec-path | Out-String).Trim()
if ($LASTEXITCODE -ne 0 -or -not $GitExec) { throw 'Cannot locate Git for Windows.' }
$Bash = Join-Path $GitExec '..\..\..\bin\bash.exe'
if (-not (Test-Path -LiteralPath $Bash)) { throw 'Git for Windows with Bash is required.' }

$PriorSsh = $env:GIT_SSH_COMMAND
try {
    $Ssh = if ($env:MIRROR_GIT_SSH_COMMAND) { $env:MIRROR_GIT_SSH_COMMAND } else { 'ssh' }
    $env:GIT_SSH_COMMAND = "MSYS2_ARG_CONV_EXCL='*' wsl.exe --exec $Ssh"
    & $Bash --noprofile --norc (Join-Path $PSScriptRoot 'mirror_to_github.sh') @MirrorArgs
    $Result = $LASTEXITCODE
}
finally {
    $env:GIT_SSH_COMMAND = $PriorSsh
}
exit $Result
