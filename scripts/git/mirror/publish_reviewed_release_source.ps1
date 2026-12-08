#Requires -Version 5.1
# License terms: see repository root LICENSE.

[CmdletBinding()]
param(
    [string]$RemoteUrl,
    [string]$Branch = "main",
    [string]$ReleaseRoot,
    [string]$ReleaseTag,
    [string]$GpgPath,
    [string]$ExpectedFingerprint
)

$ErrorActionPreference = "Stop"
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $ScriptDir))
$ReleaseRoot = if ([string]::IsNullOrWhiteSpace($ReleaseRoot)) {
    Join-Path $ProjectRoot "tmp\release"
}
else {
    [IO.Path]::GetFullPath($ReleaseRoot)
}

function Get-RemoteTagCommit {
    param(
        [string]$Url,
        [string]$Tag
    )

    $DirectRef = "refs/tags/$Tag"
    $PeeledRef = "$DirectRef^{}"
    $Lines = @(& git ls-remote --exit-code $Url $DirectRef $PeeledRef)
    $ExitCode = $LASTEXITCODE
    if ($ExitCode -eq 2) {
        return $null
    }
    if ($ExitCode -ne 0) {
        throw "Unable to resolve public release tag $Tag."
    }

    $Direct = @($Lines | Where-Object { ($_ -split '\s+', 2)[1] -ceq $DirectRef })
    $Peeled = @($Lines | Where-Object { ($_ -split '\s+', 2)[1] -ceq $PeeledRef })
    if ($Direct.Count -ne 1 -or $Peeled.Count -gt 1) {
        throw "Public release tag $Tag did not resolve unambiguously."
    }
    if ($Peeled.Count -eq 1) {
        return ($Peeled[0] -split '\s+', 2)[0]
    }
    return ($Direct[0] -split '\s+', 2)[0]
}

if ([string]::IsNullOrWhiteSpace($ReleaseTag)) {
    throw "ReleaseTag is required for reviewed release publication."
}
if ($ReleaseTag -cnotmatch '^v(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$') {
    throw "ReleaseTag must be a valid vX.Y.Z tag."
}
if ([string]::IsNullOrWhiteSpace($RemoteUrl)) {
    throw "RemoteUrl is required. Use make mirror RTAG=$ReleaseTag to select the configured mirror."
}

$Tag = $ReleaseTag
$Workspace = Join-Path $ReleaseRoot $Tag
if (-not (Test-Path -LiteralPath $Workspace -PathType Container)) {
    throw "No reviewed release workspace for ${Tag}: $Workspace"
}
. (Join-Path $ProjectRoot 'scripts\ue\package\release_workspace_lock.ps1')
$WorkspaceLock = Enter-ProjectReleaseWorkspaceLock -WorkspaceRoot $Workspace
$PreviousGitSshCommand = $env:GIT_SSH_COMMAND
try {

$Candidate = Join-Path $ReleaseRoot "inputs\$Tag\public-source"
if (-not (Test-Path -LiteralPath $Candidate -PathType Container)) {
    throw "Reviewed public source candidate is missing: $Candidate"
}

$Identity = & python (Join-Path $ProjectRoot "scripts\ue\package\release_workspace.py") reviewed-source `
    --workspace-root $Workspace --release-tag $Tag --source-root $Candidate --require-signed
if ($LASTEXITCODE -ne 0) {
    throw "Reviewed release verification failed for $Tag. Finish local signing with make release $($Tag.Substring(1))."
}
$Reviewed = $Identity | ConvertFrom-Json
$VerifyArguments = @{
    ReleaseDir = $Reviewed.github_dir
    PublicKeyPath = Join-Path $Reviewed.github_dir "ALIS_PUBLIC_KEY.asc"
    RequireExactInventory = $true
}
if ($GpgPath) { $VerifyArguments.GpgPath = $GpgPath }
if ($ExpectedFingerprint) { $VerifyArguments.ExpectedFingerprint = $ExpectedFingerprint }
& (Join-Path $ProjectRoot "scripts\ue\package\verify_release.ps1") @VerifyArguments
$Revision = $Reviewed.revision

$MirrorSshCommand = if ($env:MIRROR_GIT_SSH_COMMAND) { $env:MIRROR_GIT_SSH_COMMAND } else { 'ssh' }
# Keep WSL paths in SSH arguments intact through Git for Windows.
$env:GIT_SSH_COMMAND = "MSYS2_ARG_CONV_EXCL='*' wsl.exe --exec $MirrorSshCommand"
$RemoteTagCommit = Get-RemoteTagCommit -Url $RemoteUrl -Tag $Tag
if ($null -ne $RemoteTagCommit -and $RemoteTagCommit -cne $Revision) {
    throw "Public release tag $Tag already points to a different commit; refusing to move it."
}

$RemoteRevision = @(& git ls-remote --exit-code $RemoteUrl "refs/heads/$Branch")
if ($LASTEXITCODE -eq 0) {
    $RemoteSha = ($RemoteRevision[0] -split '\s+')[0]
    & git -C $Candidate fetch --quiet $RemoteUrl "refs/heads/$Branch`:refs/remotes/release-publication/$Branch"
    if ($LASTEXITCODE -ne 0) {
        throw "Unable to fetch public branch $Branch before publication."
    }
    if ($RemoteTagCommit) {
        & git -C $Candidate merge-base --is-ancestor $Revision $RemoteSha
        if ($LASTEXITCODE -eq 0) {
            Write-Host "[OK] Reviewed public source $Revision is already published as $Tag and is in $Branch."
            return
        }
        if ($LASTEXITCODE -ne 1) {
            throw "Unable to verify that $Branch contains published release tag $Tag."
        }
    }
    & git -C $Candidate merge-base --is-ancestor $RemoteSha $Revision
    if ($LASTEXITCODE -eq 1) {
        throw "Reviewed public source is not a fast-forward of $Branch. Inspect the branch before publishing $Tag."
    }
    if ($LASTEXITCODE -ne 0) {
        throw "Unable to verify that reviewed public source can fast-forward $Branch."
    }
}
elseif ($LASTEXITCODE -ne 2) {
    throw "Unable to resolve public branch $Branch."
}

$PushArguments = @('-C', $Candidate, 'push')
if ($null -eq $RemoteTagCommit) {
    $PushArguments += '--atomic'
}
$PushArguments += $RemoteUrl
$PushArguments += "${Revision}:refs/heads/$Branch"
if ($null -eq $RemoteTagCommit) {
    $PushArguments += "$($Reviewed.tag_object):refs/tags/$Tag"
}
& git @PushArguments
if ($LASTEXITCODE -ne 0) {
    throw "Reviewed public source publication failed."
}
$Published = @(& git ls-remote --exit-code $RemoteUrl "refs/heads/$Branch")
if ($LASTEXITCODE -ne 0 -or $Published.Count -ne 1 -or ($Published[0] -split '\s+')[0] -cne $Revision) {
    throw "Published public source does not match the reviewed commit."
}
$PublishedTag = Get-RemoteTagCommit -Url $RemoteUrl -Tag $Tag
if ($null -eq $PublishedTag -or $PublishedTag -cne $Revision) {
    throw "Published release tag $Tag does not match the reviewed commit."
}
Write-Host "[OK] Published reviewed public source $Revision on $Branch and $Tag" -ForegroundColor Green
}
finally {
    $env:GIT_SSH_COMMAND = $PreviousGitSshCommand
    $WorkspaceLock.Dispose()
}
