#Requires -Version 5.1
# License terms: see repository root LICENSE.

$ErrorActionPreference = 'Stop'
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$MirrorRoot = Split-Path -Parent $ScriptDir
$ProjectRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $MirrorRoot))
$TestParent = Join-Path $ProjectRoot 'tmp\release\tests\publish-reviewed-source'
$TestRoot = Join-Path $TestParent ([Guid]::NewGuid().ToString('N'))
$ReleaseRoot = Join-Path $TestRoot 'release'
$Remote = Join-Path $TestRoot 'remote.git'

function Assert-PublisherFails {
    param(
        [string]$ReleaseTag,
        [string]$ExpectedMessage,
        [string]$PublisherReleaseRoot = $ReleaseRoot
    )

    $Failed = $false
    try {
        & (Join-Path $MirrorRoot 'publish_reviewed_release_source.ps1') `
            -RemoteUrl $Remote -Branch main -ReleaseRoot $PublisherReleaseRoot -ReleaseTag $ReleaseTag
    }
    catch {
        $Failed = $true
        if ($_.Exception.Message -notlike "*$ExpectedMessage*") {
            throw "Expected failure containing '$ExpectedMessage', got: $($_.Exception.Message)"
        }
    }

    if (-not $Failed) {
        throw "Expected reviewed publication to reject release tag '$ReleaseTag'."
    }
}

try {
    $BareMake = @(& make -n -C $ProjectRoot mirror FORCE_WSL=0 2>&1)
    $BareMakeText = $BareMake -join "`n"
    if ($LASTEXITCODE -ne 0 -or
        $BareMakeText -notmatch 'mirror mode: generic' -or
        $BareMakeText -notmatch 'mirror_to_github\.ps1' -or
        $BareMakeText -match 'publish_reviewed_release_source\.ps1') {
        throw 'Bare make mirror must invoke the generic mirror publisher.'
    }
    $TaggedMake = @(& make -n -C $ProjectRoot mirror FORCE_WSL=0 RTAG=v9.8.5 2>&1)
    $TaggedMakeText = $TaggedMake -join "`n"
    if ($LASTEXITCODE -ne 0 -or
        $TaggedMakeText -notmatch 'mirror mode: reviewed release publication' -or
        $TaggedMakeText -notmatch 'publish_reviewed_release_source\.ps1' -or
        $TaggedMakeText -notmatch '-ReleaseTag\s+"v9\.8\.5"') {
        throw 'Make mirror did not pass the explicit RTAG to the reviewed publisher.'
    }
    $FixtureRemote = 'git@mirror-probe.invalid:fixture.git'
    $RemoteSetting = "DEFAULT_MIRROR_REMOTE_URL=$FixtureRemote"
    $GenericRemote = (& make -n -C $ProjectRoot mirror FORCE_WSL=0 $RemoteSetting) -join "`n"
    $ReviewedRemote = (& make -n -C $ProjectRoot mirror FORCE_WSL=0 RTAG=v9.8.5 $RemoteSetting) -join "`n"
    $WslRemote = (& make -n -C $ProjectRoot mirror FORCE_WSL=1 $RemoteSetting) -join "`n"
    if (!$GenericRemote.Contains("--remote-url `"$FixtureRemote`"") -or
        !$ReviewedRemote.Contains("-RemoteUrl `"$FixtureRemote`"") -or
        !$WslRemote.Contains("--remote-url `"$FixtureRemote`"")) {
        throw 'Every mirror route must use the same configured remote.'
    }
    if ($BareMakeText -match '--force') {
        throw 'Bare make mirror must not publish the worktree.'
    }
    $ForcedMake = @(& make -n -C $ProjectRoot mirror force FORCE_WSL=0 2>&1)
    $ForcedMakeText = $ForcedMake -join "`n"
    if ($LASTEXITCODE -ne 0 -or
        $ForcedMakeText -notmatch 'mirror mode: generic' -or
        $ForcedMakeText -notmatch 'mirror_to_github\.ps1.* --force') {
        throw 'make mirror force must pass --force to the generic mirror publisher.'
    }
    $ForcedTaggedMake = @(& make -n -C $ProjectRoot mirror force FORCE_WSL=0 RTAG=v9.8.5 2>&1)
    $ForcedTaggedMakeText = $ForcedTaggedMake -join "`n"
    if ($ForcedTaggedMakeText -notmatch 'RTAG cannot be combined' -or
        $ForcedTaggedMakeText -match 'publish_reviewed_release_source\.ps1') {
        throw 'make mirror force must not reach the reviewed release publisher.'
    }
    $MisspelledFailed = $false
    try {
        & make -n -C $ProjectRoot mirror forse FORCE_WSL=0 2>&1 | Out-Null
        $MisspelledFailed = $LASTEXITCODE -ne 0
    }
    catch {
        $MisspelledFailed = $true
    }
    if (-not $MisspelledFailed) {
        throw 'An unknown mirror modifier must fail instead of publishing.'
    }

    Assert-PublisherFails -ReleaseTag '' -ExpectedMessage 'ReleaseTag is required'
    Assert-PublisherFails -ReleaseTag '9.8.5' -ExpectedMessage 'valid vX.Y.Z'
    Assert-PublisherFails -ReleaseTag 'v9.8.5' -ExpectedMessage 'No reviewed release workspace for v9.8.5'
    Write-Host '[OK] Generic mirror dispatch and reviewed tag admission passed.'
}
finally {
    if (Test-Path -LiteralPath $TestRoot) {
        $resolvedParent = [IO.Path]::GetFullPath($TestParent).TrimEnd('\', '/')
        $resolvedRoot = [IO.Path]::GetFullPath($TestRoot)
        if (-not $resolvedRoot.StartsWith(
                $resolvedParent + [IO.Path]::DirectorySeparatorChar,
                [StringComparison]::OrdinalIgnoreCase)) {
            throw "Refusing to remove unexpected test root: $resolvedRoot"
        }
        Remove-Item -LiteralPath $resolvedRoot -Recurse -Force
    }
}
