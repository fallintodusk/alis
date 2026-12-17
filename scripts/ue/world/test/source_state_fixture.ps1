# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.

# Exercise the release digest against a real worktree independent of other suites.
function Initialize-WorldSourceFixture {
    param([Parameter(Mandatory)][string]$Root)

    if ($env:GIT_DIR -or $env:GIT_WORK_TREE -or $env:GIT_INDEX_FILE -or
        $env:GIT_COMMON_DIR -or $env:GIT_OBJECT_DIRECTORY) {
        throw 'Source fixtures require a private Git directory, worktree and index.'
    }
    New-Item -ItemType Directory -Path $Root -ErrorAction Stop | Out-Null
    & git -C $Root init --quiet
    if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath (Join-Path $Root '.git') -PathType Container)) {
        throw 'Unable to initialize the source fixture.'
    }
    $top = & git -C $Root rev-parse --show-toplevel
    if ($LASTEXITCODE -ne 0 -or [IO.Path]::GetFullPath($top) -ne [IO.Path]::GetFullPath($Root)) {
        throw 'Refusing to write outside the source fixture.'
    }
    $settings = @{
        'user.name' = 'ALIS Test'
        'user.email' = 'test@invalid.local'
        'commit.gpgSign' = 'false'
        'core.hooksPath' = 'NUL'
    }
    foreach ($key in $settings.Keys) {
        & git -C $Root config --local $key $settings[$key]
        if ($LASTEXITCODE -ne 0) { throw "Unable to configure fixture setting $key." }
    }
    [IO.File]::WriteAllText((Join-Path $Root 'tracked.txt'), 'revision one')
    & git -C $Root add -- tracked.txt
    if ($LASTEXITCODE -ne 0) { throw 'Unable to index the source fixture.' }
    & git -C $Root commit --quiet -m 'revision one'
    if ($LASTEXITCODE -ne 0) { throw 'Unable to seed the source fixture.' }
}
