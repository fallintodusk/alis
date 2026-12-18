#Requires -Version 5.1
# License terms: see repository root LICENSE.

$ErrorActionPreference = 'Stop'
$MirrorRoot = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$ProjectRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $MirrorRoot))
$TestRoot = Join-Path $ProjectRoot ('tmp\release\tests\mirror-linked-worktree\' + [guid]::NewGuid().ToString('N'))
$Source = Join-Path $TestRoot 'source'
$Linked = Join-Path $TestRoot 'linked'

if (-not (Get-Command wsl.exe -ErrorAction SilentlyContinue)) {
    throw 'Linked worktree mirror regression requires WSL.'
}
New-Item -ItemType Directory -Path $Source -Force | Out-Null
try {
    & git -C $Source init --quiet
    & git -C $Source config core.autocrlf false
    & git -C $Source config user.name test
    & git -C $Source config user.email test@localhost
    'fixture' | Set-Content -LiteralPath (Join-Path $Source 'file.txt') -Encoding Ascii
    & git -C $Source add file.txt
    & git -C $Source commit --quiet -m fixture
    & git -C $Source worktree add --quiet --detach $Linked HEAD
    if ($LASTEXITCODE -ne 0) { throw 'Cannot create linked worktree fixture.' }
    $scriptDir = Join-Path $Linked 'scripts\git\mirror'
    New-Item -ItemType Directory -Path $scriptDir -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $MirrorRoot 'mirror_to_github.ps1') -Destination $scriptDir
    Copy-Item -LiteralPath (Join-Path $MirrorRoot 'mirror_to_github.sh') -Destination $scriptDir

    function Invoke-LinkedMirror {
        param([string[]]$ExtraArguments = @(), [switch]$Clean)

        $priorPreference = $ErrorActionPreference
        try {
            $ErrorActionPreference = 'Continue'
            $Mode = @(if (-not $Clean) { '--force' })
            $output = @(& powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass `
                -File (Join-Path $scriptDir 'mirror_to_github.ps1') `
                --dry-run --ephemeral-preview @Mode @ExtraArguments 2>&1)
            return [pscustomobject]@{ ExitCode = $LASTEXITCODE; Text = $output -join "`n" }
        }
        finally { $ErrorActionPreference = $priorPreference }
    }

    $run = Invoke-LinkedMirror
    if ($run.ExitCode -eq 0 -or $run.Text -notmatch 'Exclude file not found' -or
        $run.Text -match 'Could not detect repository root|Linked worktree Git identity drift') {
        throw "Linked worktree mirror did not pass its Git source boundary: $($run.Text)"
    }
    Write-Host '[OK] Windows linked worktree resolves through native Git.'

    # The private patterns are gitignored, so a linked worktree never holds them.
    foreach ($carrier in 'mirror.exclude', 'forbidden_text_patterns.regex') {
        Copy-Item -LiteralPath (Join-Path $MirrorRoot $carrier) -Destination $scriptDir
    }
    $run = Invoke-LinkedMirror
    if ($run.ExitCode -eq 0 -or $run.Text -notmatch 'Private forbidden patterns file not found') {
        throw "Missing private patterns did not fail closed: $($run.Text)"
    }
    Write-Host '[OK] Mirror refuses to run without the private patterns.'

    $mainScriptDir = Join-Path $Source 'scripts\git\mirror'
    New-Item -ItemType Directory -Path $mainScriptDir -Force | Out-Null
    $mainPatterns = Join-Path $mainScriptDir 'forbidden_private_text_patterns.regex'
    '# comment only' | Set-Content -LiteralPath $mainPatterns -Encoding Ascii
    $run = Invoke-LinkedMirror
    if ($run.ExitCode -eq 0 -or $run.Text -notmatch 'has no active patterns') {
        throw "Empty private patterns did not fail closed: $($run.Text)"
    }
    Write-Host '[OK] Mirror refuses private patterns with no active pattern.'

    foreach ($module in 'mirror_snapshot.py', 'validate_mirror.py', 'sanitize_public_text.py',
            'prepare_public_source.py', 'stage_public_world_manifests.py') {
        Copy-Item -LiteralPath (Join-Path $MirrorRoot $module) -Destination $scriptDir
    }
    foreach ($relative in 'README.md', 'SECURITY.md', '.gitignore', 'Alis.uproject',
            'Config/DefaultEngine.ini', 'Config/DefaultGame.ini',
            '.github/ISSUE_TEMPLATE/config.yml', '.github/ISSUE_TEMPLATE/developer_issue.yml',
            '.github/ISSUE_TEMPLATE/player_bug.yml', '.github/workflows/source-checks.yml',
            'scripts/ue/check/governance/machine_local_paths.py',
            'scripts/ue/check/governance/validate_text_format.py') {
        $dest = Join-Path $Linked $relative
        New-Item -ItemType Directory -Path (Split-Path -Parent $dest) -Force | Out-Null
        Copy-Item -LiteralPath (Join-Path $ProjectRoot $relative) -Destination $dest
    }
    # Set-Content writes CRLF on purpose: this gitignored file has no eol normalization.
    $marker = 'fixture-forbidden-marker'
    $marker | Set-Content -LiteralPath $mainPatterns -Encoding Ascii

    $run = Invoke-LinkedMirror
    if ($run.ExitCode -ne 0 -or $run.Text -notmatch 'Ephemeral preview complete') {
        throw "Safe candidate did not pass through the main worktree patterns: $($run.Text)"
    }
    foreach ($pattern in '\[\d\d:\d\d:\d\d\] \[INFO\] Mirror started',
            'Sanitize files ([\d,]+)/\1 \(100%', 'Rewrote [\d,]+ files',
            'Binary, LFS and machine path checks ([\d,]+)/\1 \(100%',
            'Total mirror time \d+s \(exit=0\)') {
        if ($run.Text -notmatch $pattern) {
            throw "Missing mirror progress '$pattern': $($run.Text)"
        }
    }
    Write-Host '[OK] Linked worktree reads the main worktree patterns and passes a safe candidate.'

    $refusal = Invoke-LinkedMirror -Clean
    if ($refusal.ExitCode -eq 0 -or $refusal.Text -notmatch 'local changes') {
        throw "Dirty linked source was accepted in clean mode: $($refusal.Text)"
    }
    & git -C $Linked add -A
    & git -C $Linked commit --quiet -m 'public fixture'
    if ($LASTEXITCODE -ne 0) { throw 'Cannot prepare clean fixture.' }
    $candidate = Join-Path $TestRoot 'public candidate'
    $report = Join-Path $TestRoot 'preview.json'
    $run = Invoke-LinkedMirror -Clean -ExtraArguments @('--candidate-dir', $candidate, '--report', $report)
    if ($run.ExitCode -ne 0 -or !(Test-Path -LiteralPath (Join-Path $candidate 'SECURITY.md'))) {
        throw "Clean snapshot did not produce the public candidate: $($run.Text)"
    }
    $first = Get-Content -Raw -LiteralPath $report | ConvertFrom-Json
    $run = Invoke-LinkedMirror -Clean -ExtraArguments @('--remote-url', $candidate, '--report', $report)
    $repeat = Get-Content -Raw -LiteralPath $report | ConvertFrom-Json
    if ($run.ExitCode -ne 0 -or $repeat.publication_result -ne 'no-change' -or
        $repeat.source_revision -ne $first.source_revision -or $repeat.source_tree -ne $first.source_tree) {
        throw "Identical local baseline did not preserve the candidate: $($run.Text)"
    }
    Write-Host '[OK] Clean snapshot matches the local baseline.'

    $priorGlobal = $env:GIT_CONFIG_GLOBAL
    $globalConfig = Join-Path $TestRoot 'fixture.gitconfig'
    $attributes = Join-Path $TestRoot 'attributes'
    $excludes = Join-Path $TestRoot 'excludes'
    $failures = @()
    try {
        $env:GIT_CONFIG_GLOBAL = $globalConfig
        & git config --file $globalConfig core.attributesFile $attributes
        & git config --file $globalConfig core.excludesFile $excludes
        & git config --file $globalConfig filter.lfs.process 'git-lfs filter-process'
        & git config --file $globalConfig filter.lfs.required true
        if ($LASTEXITCODE -ne 0) { throw 'Cannot configure the isolated Git fixture.' }
        foreach ($case in 'ignore', 'lfs', 'crlf', 'baseline') {
            $ignore = if ($case -eq 'ignore') { 'SECURITY.md' } else { '' }
            $filter = if ($case -in 'lfs', 'baseline') { 'SECURITY.md filter=lfs' } else { '' }
            [IO.File]::WriteAllText($excludes, $ignore)
            [IO.File]::WriteAllText($attributes, $filter)
            $crlf = if ($case -in 'crlf', 'baseline') { 'true' } else { 'false' }
            & git -C $Source config core.autocrlf $crlf
            if ($LASTEXITCODE -ne 0) { throw 'Cannot set fixture line-ending policy.' }
            $outputDir = Join-Path $TestRoot $case
            $caseReport = Join-Path $TestRoot "$case.json"
            $options = @('--candidate-dir', $outputDir, '--report', $caseReport)
            if ($case -eq 'baseline') { $options += @('--remote-url', $candidate) }
            $run = Invoke-LinkedMirror -Clean -ExtraArguments $options
            if ($run.ExitCode -ne 0) { throw "$case failed: $($run.Text)" }
            $result = Get-Content -Raw -LiteralPath $caseReport | ConvertFrom-Json
            $tree = & git -C $outputDir rev-parse 'HEAD^{tree}'
            $policy = & git -C $outputDir ls-tree HEAD -- SECURITY.md
            if ($tree -ne $first.source_tree -or $result.source_tree -ne $tree -or
                $policy -ne (& git -C $candidate ls-tree HEAD -- SECURITY.md) -or
                ($case -eq 'baseline' -and $result.publication_result -ne 'no-change')) {
                $failures += "$case tree=$tree policy=$policy result=$($result.publication_result)"
            }
        }
        if ($failures.Count) { throw "Expected $($first.source_tree): $($failures -join '; ')" }
        Write-Host "[OK] Ignore, LFS, CRLF and existing baseline produced tree $($first.source_tree)."
    }
    finally {
        $env:GIT_CONFIG_GLOBAL = $priorGlobal
        & git -C $Source config core.autocrlf false
    }

    # Project-local rules remain active. Force real staging drift after validation.
    $ignoreFile = Join-Path $Linked '.gitignore'
    $originalIgnore = [IO.File]::ReadAllBytes($ignoreFile)
    $localAttributes = Join-Path $Linked '.gitattributes'
    $probe = Join-Path $Linked 'staging-probe.txt'
    try {
        [IO.File]::WriteAllText($localAttributes, "staging-probe.txt text eol=lf`n")
        [IO.File]::WriteAllText($probe, "first`r`nsecond`r`n")
        $normalizedDir = Join-Path $TestRoot 'normalized'
        $run = Invoke-LinkedMirror -ExtraArguments @('--candidate-dir', $normalizedDir)
        if ($run.ExitCode -ne 0 -or
            [IO.File]::ReadAllText((Join-Path $normalizedDir 'staging-probe.txt')) -cne "first`nsecond`n" -or
            [IO.File]::ReadAllText($probe) -cne "first`r`nsecond`r`n") {
            throw "Worktree LF projection failed or changed the source: $($run.Text)"
        }
        foreach ($kind in 'missing', 'changed') {
            if ($kind -eq 'missing') {
                [IO.File]::AppendAllText($ignoreFile, "`nSECURITY.md`n")
            }
            else {
                [IO.File]::WriteAllBytes($ignoreFile, $originalIgnore)
                [IO.File]::WriteAllText($localAttributes, 'staging-probe.txt ident')
                [IO.File]::WriteAllText($probe, '$Id: expanded $')
            }
            $rejectedDir = Join-Path $TestRoot "rejected-$kind"
            $rejectedReport = Join-Path $TestRoot "rejected-$kind.json"
            $run = Invoke-LinkedMirror -ExtraArguments @('--candidate-dir', $rejectedDir, '--report', $rejectedReport)
            if ($run.ExitCode -eq 0 -or $run.Text -notmatch "Staged tree differs.*1 $kind" -or
                (Test-Path -LiteralPath $rejectedReport)) {
                throw "Staged $kind drift did not fail before acceptance: $($run.Text)"
            }
            & git -C $rejectedDir rev-parse --verify --quiet HEAD | Out-Null
            if ($LASTEXITCODE -ne 1) { throw "Staged $kind drift did not leave an unborn HEAD." }
        }
        Write-Host '[OK] Missing and transformed files block commits and reports.'
    }
    finally {
        [IO.File]::WriteAllBytes($ignoreFile, $originalIgnore)
        foreach ($path in $localAttributes, $probe) {
            if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path }
        }
    }

    $readme = Join-Path $Linked 'README.md'
    $originalReadme = [IO.File]::ReadAllBytes($readme)
    $refused = Join-Path $TestRoot 'refused'
    try {
        [IO.File]::WriteAllText($readme, '[Security Policy](wrong.md)')
        $run = Invoke-LinkedMirror -ExtraArguments @('--candidate-dir', $refused)
        if ($run.ExitCode -eq 0 -or $run.Text -notmatch 'security policy route' -or
            $run.Text -notmatch 'Total mirror time \d+s \(exit=[1-9]\d*\)' -or
            $run.Text -match 'Export public snapshot' -or (Test-Path -LiteralPath $refused)) {
            throw "Broken route did not fail before export: $($run.Text)"
        }
    }
    finally { [IO.File]::WriteAllBytes($readme, $originalReadme) }

    [IO.File]::WriteAllText((Join-Path $Linked 'file.txt'), 'updated')
    $changed = Join-Path $TestRoot 'changed'
    $run = Invoke-LinkedMirror -ExtraArguments @('--remote-url', $candidate, '--candidate-dir', $changed)
    if ($run.ExitCode -ne 0 -or (& git -C $changed rev-parse 'HEAD^') -ne $first.source_revision -or
        (& git -C $changed show 'HEAD:file.txt') -ne 'updated') {
        throw "Changed candidate lost its baseline or validated bytes: $($run.Text)"
    }
    Write-Host '[OK] Invalid route stops before export and changed snapshot retains its parent.'

    $previousMirrorSsh = $env:MIRROR_GIT_SSH_COMMAND
    try {
        $env:MIRROR_GIT_SSH_COMMAND = "sh -c 'echo mirror-ssh-fixture >&2; exit 53' --"
        $run = Invoke-LinkedMirror -ExtraArguments @('--remote-url', 'git@mirror-probe.invalid:fixture.git')
        if ($run.ExitCode -eq 0 -or $run.Text -notmatch 'mirror-ssh-fixture') {
            throw "Generic mirror ignored the shared SSH command: $($run.Text)"
        }
    }
    finally { $env:MIRROR_GIT_SSH_COMMAND = $previousMirrorSsh }

    $failures = New-Object System.Collections.Generic.List[string]
    function Test-MarkerRejected {
        param([string]$Name, [string]$Relative)
        $path = Join-Path $Linked $Relative
        $original = if (Test-Path -LiteralPath $path) { [IO.File]::ReadAllBytes($path) } else { $null }
        New-Item -ItemType Directory -Path (Split-Path -Parent $path) -Force | Out-Null
        # LF content: a CR kept in the compiled pattern would no longer match it.
        [IO.File]::AppendAllText($path, "# $marker`n")
        try { $result = Invoke-LinkedMirror }
        finally {
            if ($null -eq $original) { Remove-Item -LiteralPath $path } else { [IO.File]::WriteAllBytes($path, $original) }
        }
        $location = [regex]::Escape($Relative.Replace('\', '/')) + ':\d+'
        if ($result.ExitCode -eq 0 -or $result.Text -notmatch "Forbidden content matched at $location") {
            $failures.Add("$Name was not rejected at its path and line.")
        }
        if ($result.Text -match $marker) {
            $failures.Add("$Name printed the matched text.")
        }
    }

    Test-MarkerRejected 'Published file' 'leak.txt'
    Test-MarkerRejected 'Mirror test folder' 'scripts\git\mirror\tests\leak.txt'
    Test-MarkerRejected 'Mirror script' 'scripts\git\mirror\mirror_to_github.sh'
    Test-MarkerRejected 'Public pattern file' 'scripts\git\mirror\forbidden_text_patterns.regex'
    '# comment only' | Set-Content -LiteralPath (Join-Path $scriptDir 'forbidden_text_patterns.regex') -Encoding Ascii
    Test-MarkerRejected 'Comment-only public list' 'leak.txt'

    if ($failures.Count -gt 0) {
        throw ($failures -join "`n")
    }
    Write-Host '[OK] Private patterns reject every published path without printing the match.'
}
finally {
    if (Test-Path -LiteralPath $Linked) {
        & git -C $Source worktree remove --force $Linked | Out-Null
    }
    $tmpRoot = [IO.Path]::GetFullPath((Join-Path $ProjectRoot 'tmp')).TrimEnd('\', '/')
    $resolvedTestRoot = [IO.Path]::GetFullPath($TestRoot)
    if (-not $resolvedTestRoot.StartsWith($tmpRoot + [IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Linked worktree fixture escaped project tmp.'
    }
    if (Test-Path -LiteralPath $resolvedTestRoot) {
        Remove-Item -LiteralPath $resolvedTestRoot -Recurse -Force
    }
}
