#Requires -Version 5.1
# License terms: see repository root LICENSE.

$ErrorActionPreference = "Stop"

function Resolve-TestGpg {
    $Command = Get-Command "gpg.exe" -ErrorAction SilentlyContinue
    if (-not $Command) {
        $Command = Get-Command "gpg" -ErrorAction SilentlyContinue
    }
    if ($Command) {
        return $Command.Source
    }

    $Candidates = @(
        "C:\Program Files\GnuPG\bin\gpg.exe",
        "C:\Program Files (x86)\GnuPG\bin\gpg.exe",
        "C:\Program Files\Git\usr\bin\gpg.exe",
        "C:\Program Files\Git\mingw64\bin\gpg.exe"
    )
    foreach ($Candidate in $Candidates) {
        if (Test-Path -LiteralPath $Candidate) {
            return $Candidate
        }
    }
    throw "gpg was not found"
}

function ConvertTo-GpgHomeArgument {
    param(
        [string]$GpgPath,
        [string]$GpgHome
    )

    if ($GpgPath -match '(?i)[\\/]Git[\\/]usr[\\/]bin[\\/]gpg(?:\.exe)?$' -and $GpgHome -match '^[A-Za-z]:[\\/]') {
        $Drive = $GpgHome.Substring(0, 1).ToLowerInvariant()
        $Remainder = $GpgHome.Substring(2).Replace('\', '/')
        return "/$Drive$Remainder"
    }
    return $GpgHome
}

function Assert-CommandSucceeded {
    param(
        [string]$Action
    )

    if ($LASTEXITCODE -ne 0) {
        throw "$Action failed with exit code $LASTEXITCODE"
    }
}

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$PackageDir = Split-Path -Parent $ScriptDir
$ProjectRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PackageDir))
$SignScript = Join-Path $PackageDir "sign_release.ps1"
$VerifyScript = Join-Path $PackageDir "verify_release.ps1"
$ReleaseScript = Join-Path $PackageDir "release.ps1"
$WorkspaceTool = Join-Path $PackageDir "release_workspace.py"
$GpgPath = Resolve-TestGpg
$GpgDir = Split-Path -Parent $GpgPath
$GpgConfPath = Join-Path $GpgDir "gpgconf.exe"
$GpgAgentPath = Join-Path $GpgDir "gpg-agent.exe"
$env:PATH = "$GpgDir;$env:PATH"
$ProjectTmpRoot = Join-Path $ProjectRoot "tmp\sg"
$TestRoot = Join-Path $ProjectTmpRoot ([Guid]::NewGuid().ToString("N").Substring(0, 8))
$ReleaseDir = Join-Path $TestRoot "r"
$GameDir = Join-Path $TestRoot "game"
$GpgHome = Join-Path $TestRoot "g"

New-Item -ItemType Directory -Path $ReleaseDir, $GameDir, $GpgHome -Force | Out-Null
$GpgHomeArgument = ConvertTo-GpgHomeArgument -GpgPath $GpgPath -GpgHome $GpgHome

try {
    if (Test-Path -LiteralPath $GpgAgentPath) {
        & $GpgAgentPath --homedir $GpgHomeArgument --daemon
        Assert-CommandSucceeded -Action "Test gpg-agent startup"
    }
    if (Test-Path -LiteralPath $GpgConfPath) {
        & $GpgConfPath --homedir $GpgHomeArgument --launch gpg-agent
        Assert-CommandSucceeded -Action "Test gpg-agent launch"
    }

    & $GpgPath `
        --homedir $GpgHomeArgument `
        --batch `
        --pinentry-mode loopback `
        --passphrase "" `
        --quick-generate-key `
        "ALIS Release Test <test@localhost>" `
        ed25519 `
        cert `
        0
    Assert-CommandSucceeded -Action "Test-key generation"

    $KeyListing = & $GpgPath `
        --homedir $GpgHomeArgument `
        --batch `
        --with-colons `
        --list-secret-keys
    Assert-CommandSucceeded -Action "Test-key inspection"
    $FingerprintLine = $KeyListing |
        Where-Object { $_ -like "fpr:*" } |
        Select-Object -First 1
    if (-not $FingerprintLine) {
        throw "Generated test key has no fingerprint"
    }
    $Fingerprint = ($FingerprintLine -split ":")[9]
    & $GpgPath --homedir $GpgHomeArgument --batch --pinentry-mode loopback --passphrase "" `
        --quick-add-key $Fingerprint ed25519 sign 0
    Assert-CommandSucceeded -Action "Add legitimate signing subkey"

    $UnrelatedUser = "Unrelated fixture <unrelated@localhost>"
    & $GpgPath --homedir $GpgHomeArgument --batch --pinentry-mode loopback --passphrase "" `
        --quick-generate-key $UnrelatedUser ed25519 sign 0
    Assert-CommandSucceeded -Action "Generate unrelated test key"
    $UnrelatedListing = & $GpgPath --homedir $GpgHomeArgument --batch --with-colons --list-secret-keys $UnrelatedUser
    Assert-CommandSucceeded -Action "Inspect unrelated test key"
    $UnrelatedFingerprint = (($UnrelatedListing | Where-Object { $_ -clike "fpr:*" } | Select-Object -First 1) -split ":")[9]
    $BundleRoot = Join-Path $TestRoot "unrelated-signer"
    New-Item -ItemType Directory -Path $BundleRoot | Out-Null
    $Bundle = Join-Path $BundleRoot "ALIS_PUBLIC_KEY.asc"
    & $GpgPath --homedir $GpgHomeArgument --armor --output $Bundle --export $Fingerprint $UnrelatedFingerprint
    Assert-CommandSucceeded -Action "Export trusted and unrelated keys together"
    $BundleChecksum = (Get-FileHash -LiteralPath $Bundle -Algorithm SHA256).Hash.ToLowerInvariant()
    $BundleManifest = Join-Path $BundleRoot "SHA256SUMS.txt"
    [IO.File]::WriteAllText($BundleManifest, "$BundleChecksum *ALIS_PUBLIC_KEY.asc`n", [Text.Encoding]::ASCII)
    & $GpgPath --homedir $GpgHomeArgument --batch --armor --detach-sign --local-user $UnrelatedFingerprint $BundleManifest
    Assert-CommandSucceeded -Action "Sign the fixture with the unrelated key"
    $BundleAccepted = @()
    try {
        & $VerifyScript -ReleaseDir $BundleRoot -GpgPath $GpgPath -ExpectedFingerprint $Fingerprint -RequireExactInventory
        $BundleAccepted += "PowerShell"
    }
    catch {
        if ($_.Exception.Message -notlike "*exactly one primary key*") { throw }
    }

    $ComponentManifestPath = Join-Path $ReleaseDir "effective-component-manifest.json"
    '{"schema":"alis-effective-component-manifest-v1"}' |
        Set-Content -LiteralPath $ComponentManifestPath -Encoding Ascii
    "source archive fixture" |
        Set-Content -LiteralPath (Join-Path $ReleaseDir "ALIS_Source.zip") -Encoding Ascii
    "game archive fixture" |
        Set-Content -LiteralPath (Join-Path $ReleaseDir "ALIS_Win64_fixture.zip") -Encoding Ascii
    '{"schema_version":2,"archive":{"parts":[{"name":"ALIS_Source.zip"}]}}' |
        Set-Content -LiteralPath (Join-Path $ReleaseDir "ALIS_DeveloperProject_fixture.developer-payload.json") -Encoding Ascii
    '{"schema":"fixture-notices"}' |
        Set-Content -LiteralPath (Join-Path $ReleaseDir "ALIS_DeveloperProject_fixture.notices.json") -Encoding Ascii
    "fixture terms" |
        Set-Content -LiteralPath (Join-Path $ReleaseDir "PRODUCT_TERMS.txt") -Encoding Ascii
    "fixture rights" |
        Set-Content -LiteralPath (Join-Path $ReleaseDir "release-rights-review.json") -Encoding Ascii
    @(
        "ALIS fixture",
        "",
        "PLAY ON WINDOWS",
        "3. Run Alis.exe from the extracted folder.",
        "DEVELOP OR CONTRIBUTE",
        "Product terms: PRODUCT_TERMS.txt"
    ) | Set-Content -LiteralPath (Join-Path $ReleaseDir "README.txt") -Encoding Ascii

    $ArtifactNames = @(
        "README.txt",
        "ALIS_Win64_fixture.zip",
        "PRODUCT_TERMS.txt",
        "effective-component-manifest.json",
        "ALIS_Source.zip",
        "ALIS_DeveloperProject_fixture.developer-payload.json",
        "ALIS_DeveloperProject_fixture.notices.json",
        "release-rights-review.json"
    )
    $Artifacts = @($ArtifactNames | ForEach-Object {
        $Path = Join-Path $ReleaseDir $_
        @{
            name = $_
            byte_size = (Get-Item -LiteralPath $Path).Length
            sha256 = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
        }
    })
    $ReleaseManifestPath = Join-Path $ReleaseDir "release_manifest.json"
    $ReleaseManifest = @{
        schema = "alis-release-manifest-v3"
        status = "pending_owner_approval"
        release_version = "2.0.0"
        release_tag = "v2.0.0"
        unresolved_count = 0
        product_review = @{ status = "pending_owner_approval" }
        rights_review = @{ status = "pending_owner_approval" }
        artifacts = $Artifacts
    }
    $ReleaseManifest | ConvertTo-Json -Depth 8 |
        Set-Content -LiteralPath $ReleaseManifestPath -Encoding Ascii

    $RejectedPending = $false
    try {
        & $SignScript `
            -ReleaseDir $ReleaseDir `
            -GpgPath $GpgPath `
            -GpgHome $GpgHome `
            -SigningKeyFingerprint $Fingerprint
    }
    catch {
        $RejectedPending = $_.Exception.Message -like "*not ready for signature*"
    }
    if (-not $RejectedPending) {
        throw "sign_release.ps1 did not reject a pending release manifest"
    }
    if (Test-Path -LiteralPath (Join-Path $ReleaseDir "SHA256SUMS.txt")) {
        throw "Pending release rejection mutated signature outputs"
    }

    $ReleaseManifest.status = "ready_for_signature"
    $ReleaseManifest.product_review = @{ status = "accepted" }
    $ReleaseManifest.rights_review = @{ status = "accepted" }
    $ReleaseManifest.approval_scope = "game"
    $ReleaseManifest | ConvertTo-Json -Depth 8 |
        Set-Content -LiteralPath $ReleaseManifestPath -Encoding Ascii

    $RejectedGameScopeForGitHub = $false
    try {
        & $SignScript `
            -ReleaseDir $ReleaseDir `
            -Projection GitHub `
            -GpgPath (Join-Path $TestRoot "must-not-be-read-gpg.exe") `
            -GpgHome $GpgHome `
            -SigningKeyFingerprint $Fingerprint
    }
    catch {
        $RejectedGameScopeForGitHub = $_.Exception.Message -like "*requires full release approval*"
    }
    if (-not $RejectedGameScopeForGitHub -or
        (Test-Path -LiteralPath (Join-Path $ReleaseDir "SHA256SUMS.txt"))) {
        throw "GitHub signing did not reject game-only approval before GPG access"
    }
    $ReleaseManifest.approval_scope = "full"
    $ReleaseManifest | ConvertTo-Json -Depth 8 |
        Set-Content -LiteralPath $ReleaseManifestPath -Encoding Ascii

    $CoordinatedWorkspace = Join-Path $TestRoot "workspace"
    $CoordinatedGame = Join-Path $CoordinatedWorkspace "game"
    $CoordinatedGitHub = Join-Path $CoordinatedWorkspace "github"
    New-Item -ItemType Directory -Path `
        (Join-Path $CoordinatedGame "Alis\Binaries\Win64"), `
        (Join-Path $CoordinatedGame "Alis\Content"), `
        (Join-Path $CoordinatedGame "Engine\Content"), `
        $CoordinatedGitHub -Force | Out-Null
    "launcher" | Set-Content -LiteralPath (Join-Path $CoordinatedGame "Alis.exe") -Encoding Ascii
    "shipping" | Set-Content -LiteralPath (Join-Path $CoordinatedGame "Alis\Binaries\Win64\Alis-Win64-Shipping.exe") -Encoding Ascii
    "alis data" | Set-Content -LiteralPath (Join-Path $CoordinatedGame "Alis\Content\fixture.bin") -Encoding Ascii
    "engine data" | Set-Content -LiteralPath (Join-Path $CoordinatedGame "Engine\Content\fixture.bin") -Encoding Ascii
    "accepted" | Set-Content -LiteralPath (Join-Path $CoordinatedWorkspace "package_summary.txt") -Encoding Ascii
    Get-ChildItem -LiteralPath $ReleaseDir -File | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $CoordinatedGitHub
    }
    Remove-Item -LiteralPath (Join-Path $CoordinatedGitHub "ALIS_Win64_fixture.zip")
    "unsigned player archive" | Set-Content -LiteralPath (Join-Path $CoordinatedGitHub "ALIS_Win64_v2.0.89.zip.001") -Encoding Ascii
    $CoordinatedManifestPath = Join-Path $CoordinatedGitHub "release_manifest.json"
    $CoordinatedManifest = Get-Content -LiteralPath $CoordinatedManifestPath -Raw | ConvertFrom-Json
    $CoordinatedManifest.release_version = "2.0.89"
    $CoordinatedManifest.release_tag = "v2.0.89"
    $CoordinatedManifest.artifacts = @(Get-ChildItem -LiteralPath $CoordinatedGitHub -File |
        Where-Object Name -ne "release_manifest.json" |
        ForEach-Object {
            @{
                name = $_.Name
                byte_size = $_.Length
                sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
            }
        })
    $CoordinatedShipping = Join-Path $CoordinatedGame "Alis\Binaries\Win64\Alis-Win64-Shipping.exe"
    $CoordinatedPackageTree = & python $WorkspaceTool package-tree --workspace-root $CoordinatedWorkspace
    Assert-CommandSucceeded -Action "Coordinated package identity"
    $CoordinatedManifest | Add-Member -NotePropertyName player_source -NotePropertyValue @{
        package_tree_sha256 = [string]$CoordinatedPackageTree
        shipping_executable_sha256 = (Get-FileHash -LiteralPath $CoordinatedShipping -Algorithm SHA256).Hash.ToLowerInvariant()
    } -Force
    $CoordinatedManifest | ConvertTo-Json -Depth 10 |
        Set-Content -LiteralPath $CoordinatedManifestPath -Encoding Ascii
    @{
        schema = "alis-release-workspace-v1"
        status = "complete"
        release_version = "2.0.89"
        release_tag = "v2.0.89"
    } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $CoordinatedWorkspace "release-workspace.json") -Encoding Ascii

    $PublicationRoot = Join-Path $TestRoot "publication"
    $PendingFullWorkspace = Join-Path $PublicationRoot "v2.0.90"
    New-Item -ItemType Directory -Path $PublicationRoot | Out-Null
    Copy-Item -LiteralPath $CoordinatedWorkspace -Destination $PendingFullWorkspace -Recurse
    $PendingFullGame = Join-Path $PendingFullWorkspace "game"
    $PendingFullGitHub = Join-Path $PendingFullWorkspace "github"
    $PendingFullManifestPath = Join-Path $PendingFullGitHub "release_manifest.json"
    $PendingFullManifest = Get-Content -LiteralPath $PendingFullManifestPath -Raw | ConvertFrom-Json
    $PendingFullManifest.status = "pending_owner_approval"
    $PendingFullManifest.release_version = "2.0.90"
    $PendingFullManifest.release_tag = "v2.0.90"
    $PendingFullManifest.product_review = @{ status = "pending_owner_approval" }
    $PendingFullManifest.rights_review = @{ status = "pending_owner_approval" }
    $PendingFullManifest.PSObject.Properties.Remove("approval_scope")
    $PendingFullManifest.artifacts = @($PendingFullManifest.artifacts | Where-Object {
            $_.name -ne "release-rights-review.json"
        })
    Remove-Item -LiteralPath (Join-Path $PendingFullGitHub "release-rights-review.json")

    $PendingFullInput = Join-Path $PublicationRoot "inputs\v2.0.90"
    $PendingFullSource = Join-Path $PendingFullInput "public-source"
    New-Item -ItemType Directory -Path $PendingFullSource -Force | Out-Null
    & git -c init.defaultBranch=main init -q $PendingFullSource
    & git -C $PendingFullSource config user.name "release-test"
    & git -C $PendingFullSource config user.email "release-test@localhost"
    "source" | Set-Content -LiteralPath (Join-Path $PendingFullSource "README.md") -Encoding Ascii
    & git -C $PendingFullSource add README.md
    & git -C $PendingFullSource commit -q -m "fixture"
    Assert-CommandSucceeded -Action "Pending full-release source fixture"
    & git -C $PendingFullSource tag v2.0.90
    Assert-CommandSucceeded -Action "Pending full-release tag"
    $PendingFullRevision = [string](& git -C $PendingFullSource rev-parse HEAD)
    $PendingFullTree = [string](& git -C $PendingFullSource rev-parse 'HEAD^{tree}')
    Assert-CommandSucceeded -Action "Pending full-release source identity"
    & git -C $PendingFullSource tag v2.0.89 $PendingFullRevision
    Assert-CommandSucceeded -Action "Approved full-release tag"
    "later branch content" | Set-Content -LiteralPath (Join-Path $PendingFullSource "README.md") -Encoding Ascii
    & git -C $PendingFullSource commit -qam "Advance main after tagging"
    Assert-CommandSucceeded -Action "Pending full-release branch advanced beyond tag"
    $PublicSource = @{
        revision = $PendingFullRevision
        tree = $PendingFullTree
        branch = "main"
    }
    $CoordinatedManifest | Add-Member -NotePropertyName public_source -NotePropertyValue $PublicSource -Force
    $CoordinatedManifest | ConvertTo-Json -Depth 10 |
        Set-Content -LiteralPath $CoordinatedManifestPath -Encoding Ascii
    $PendingFullManifest | Add-Member -NotePropertyName public_source -NotePropertyValue $PublicSource -Force
    $PendingFullManifest | ConvertTo-Json -Depth 10 |
        Set-Content -LiteralPath $PendingFullManifestPath -Encoding Ascii
    $PendingFullWorkspaceManifest = Get-Content `
        -LiteralPath (Join-Path $PendingFullWorkspace "release-workspace.json") -Raw |
        ConvertFrom-Json
    $PendingFullWorkspaceManifest.release_version = "2.0.90"
    $PendingFullWorkspaceManifest.release_tag = "v2.0.90"
    $PendingFullWorkspaceManifest | ConvertTo-Json -Depth 4 |
        Set-Content -LiteralPath (Join-Path $PendingFullWorkspace "release-workspace.json") -Encoding Ascii

    & python (Join-Path $PackageDir "prepare_release.py") approve --release-dir $PendingFullGitHub --approve-product-terms-and-rights
    Assert-CommandSucceeded -Action "Approve the interrupted signing fixture"
    $GameVerification = Join-Path $PendingFullGame "Verification"
    New-Item -ItemType Directory -Path $GameVerification | Out-Null
    "interrupted checksum" | Set-Content -LiteralPath (Join-Path $GameVerification "SHA256SUMS.txt") -Encoding Ascii

    $SignedOutput = @(& $ReleaseScript `
        -ReleaseVersion "2.0.90" `
        -ReleaseDir $PendingFullWorkspace `
        -InputRoot $PendingFullInput `
        -GpgPath $GpgPath `
        -GpgHome $GpgHome `
        -SigningKeyFingerprint $Fingerprint 6>&1)
    if (-not $?) {
        throw "Pending full-release finalization failed"
    }
    $SignedJournal = ($SignedOutput | ForEach-Object { [string]$_ } |
        Where-Object { $_ -match '^\[Release\] Progress log ' }) -replace '^\[Release\] Progress log ', ''
    $SignedEvents = @(Get-Content -LiteralPath $SignedJournal | ForEach-Object { $_ | ConvertFrom-Json })
    if ($SignedEvents[-1].outcome -ne 'release_signed' -or $SignedEvents[-1].status -ne 'PASS' -or
        -not ($SignedEvents | Where-Object { $_.stage -eq 'Game signing recovery' -and $_.status -eq 'INFO' }) -or
        -not ($SignedEvents | Where-Object {
            $_.stage -eq 'Local signing and verification' -and $_.status -eq 'PASS'
        })) {
        throw 'Signed release did not record terminal signing and attempt events.'
    }
    $PendingFullApproved = Get-Content -LiteralPath $PendingFullManifestPath -Raw | ConvertFrom-Json
    if ($PendingFullApproved.approval_scope -ne "full" -or
        -not (Test-Path -LiteralPath (Join-Path $PendingFullGame "Verification\SHA256SUMS.txt.asc")) -or
        -not (Test-Path -LiteralPath (Join-Path $PendingFullGitHub "SHA256SUMS.txt.asc"))) {
        throw "Pending full release did not record full approval and sign both projections"
    }

    $Publisher = Join-Path $ProjectRoot "scripts\git\mirror\publish_reviewed_release_source.ps1"
    $Remote = Join-Path $TestRoot "remote.git"
    & git init --bare -q $Remote
    Assert-CommandSucceeded -Action "Local publication remote"
    $Publication = @{
        ReleaseRoot = $PublicationRoot; ReleaseTag = "v2.0.90"; RemoteUrl = $Remote
        GpgPath = $GpgPath; ExpectedFingerprint = $Fingerprint
    }
    if (Get-Command wsl.exe -ErrorAction SilentlyContinue) {
        $SshProbe = Join-Path $TestRoot "fixture ssh.sh"
        $ProbeBody = @'
case "$1" in -G) exit 0;; esac
printf '%s\n' "$@" > "$0.used"
exit 53
'@
        [IO.File]::WriteAllText($SshProbe, $ProbeBody.Replace("`r`n", "`n") + "`n", [Text.Encoding]::ASCII)
        $ProbeForWsl = "/mnt/" + $SshProbe.Substring(0, 1).ToLowerInvariant() +
            $SshProbe.Substring(2).Replace('\', '/')
        $PreviousMirrorSsh = $env:MIRROR_GIT_SSH_COMMAND
        $PreviousGitSsh = $env:GIT_SSH_COMMAND
        $RemoteRejected = $false
        try {
            $env:MIRROR_GIT_SSH_COMMAND = "sh '$ProbeForWsl'"
            $env:GIT_SSH_COMMAND = "false"
            $ProbePublication = $Publication.Clone()
            $ProbePublication.RemoteUrl = "ssh://git@127.0.0.1:1/fixture.git"
            try { & $Publisher @ProbePublication }
            catch { $RemoteRejected = $_.Exception.Message -like "*Unable to resolve public release tag*" }
            if (!$RemoteRejected -or !(Test-Path -LiteralPath "$SshProbe.used") -or
                (Get-Content -LiteralPath "$SshProbe.used" -Raw) -notmatch 'fixture\.git' -or
                $env:GIT_SSH_COMMAND -cne "false") {
                throw "Reviewed mirror did not use the shared WSL SSH command for the exact remote."
            }
        }
        finally {
            $env:MIRROR_GIT_SSH_COMMAND = $PreviousMirrorSsh
            $env:GIT_SSH_COMMAND = $PreviousGitSsh
        }
    }
    $Signature = Join-Path $PendingFullGitHub "SHA256SUMS.txt.asc"
    $SignatureBytes = [IO.File]::ReadAllBytes($Signature)
    & $ReleaseScript -ReleaseVersion "2.0.90" -ReleaseDir $PendingFullWorkspace -InputRoot $PendingFullInput `
        -GpgPath $GpgPath -GpgHome $GpgHome -SigningKeyFingerprint $Fingerprint
    Assert-CommandSucceeded -Action "Verify an existing signed release"
    if (!(Test-Path -LiteralPath $PendingFullSource) -or
        [Convert]::ToBase64String([IO.File]::ReadAllBytes($Signature)) -cne [Convert]::ToBase64String($SignatureBytes)) {
        throw "Rechecking a signed release changed the signature or removed its public source."
    }
    [IO.File]::WriteAllText($Signature, "invalid detached signature")
    $SignatureRejected = $false
    try { & $Publisher @Publication }
    catch { $SignatureRejected = $_.Exception.Message -like "*verifying SHA256SUMS.txt.asc*" }
    finally { [IO.File]::WriteAllBytes($Signature, $SignatureBytes) }
    if (!$SignatureRejected -or @(& git -C $Remote for-each-ref).Count -ne 0) {
        throw "An invalid release signature did not prevent publication."
    }
    & $Publisher @Publication
    Assert-CommandSucceeded -Action "Publish signed release source"
    if ((& git -C $Remote rev-parse 'refs/tags/v2.0.90^{commit}') -cne $PendingFullRevision) {
        throw "Publication did not tag the exact signed release source."
    }
    & git -C $PendingFullSource push $Remote 'HEAD:refs/heads/main'
    Assert-CommandSucceeded -Action "Advance the disposable public branch"
    $AdvancedRevision = & git -C $Remote rev-parse refs/heads/main
    & $Publisher @Publication
    Assert-CommandSucceeded -Action "Retry reviewed publication"
    if ((& git -C $Remote rev-parse refs/heads/main) -cne $AdvancedRevision) {
        throw "A publication retry changed the advanced branch."
    }
    & git -C $Remote update-ref refs/tags/v2.0.90 $AdvancedRevision
    Assert-CommandSucceeded -Action "Seed conflicting local fixture tag"
    $ConflictRejected = $false
    try { & $Publisher @Publication }
    catch { $ConflictRejected = $_.Exception.Message -like "*already points to a different commit*" }
    if (!$ConflictRejected -or (& git -C $Remote rev-parse refs/tags/v2.0.90) -cne $AdvancedRevision) {
        throw "Reviewed publication did not preserve the conflicting tag."
    }

    $UnexpectedVerification = Join-Path $CoordinatedGame "Verification\unexpected.bin"
    New-Item -ItemType Directory -Path (Split-Path -Parent $UnexpectedVerification) -Force | Out-Null
    "unexpected" | Set-Content -LiteralPath $UnexpectedVerification -Encoding Ascii
    $RejectedUnknownVerificationFile = $false
    try {
        & $SignScript `
            -ReleaseDir $CoordinatedGame `
            -ApprovalDir $CoordinatedGitHub `
            -Projection Game `
            -GpgPath (Join-Path $TestRoot "must-not-be-read-gpg.exe") `
            -GpgHome $GpgHome `
            -SigningKeyFingerprint $Fingerprint
    }
    catch {
        $RejectedUnknownVerificationFile = $_.Exception.Message -like "*workspace verification failed*"
    }
    if (-not $RejectedUnknownVerificationFile) {
        throw "Game signing did not reject an unknown Verification file before GPG access"
    }
    Remove-Item -LiteralPath $UnexpectedVerification

    & $ReleaseScript `
        -ReleaseVersion "2.0.89" `
        -ReleaseDir $CoordinatedWorkspace `
        -Target Game `
        -GpgPath $GpgPath `
        -GpgHome $GpgHome `
        -SigningKeyFingerprint $Fingerprint
    if (-not $?) {
        throw "Game-only finalization failed"
    }
    if (-not (Test-Path -LiteralPath (Join-Path $CoordinatedGame "Verification\SHA256SUMS.txt.asc")) -or
        (Test-Path -LiteralPath (Join-Path $CoordinatedGitHub "SHA256SUMS.txt.asc")) -or
        @(Get-ChildItem -LiteralPath $CoordinatedGitHub -Filter "ALIS_Win64_v2.0.89.zip*").Count -ne 1) {
        throw "Game-only finalization did not remain isolated from GitHub signing and archive refresh"
    }

    & $ReleaseScript `
        -ReleaseVersion "2.0.89" `
        -ReleaseDir $CoordinatedWorkspace `
        -FinalPublicSourceRoot $PendingFullSource `
        -GpgPath $GpgPath `
        -GpgHome $GpgHome `
        -SigningKeyFingerprint $Fingerprint
    if (-not $?) {
        throw "Coordinated game/GitHub finalization failed"
    }
    if (-not (Test-Path -LiteralPath (Join-Path $CoordinatedGame "Verification\SHA256SUMS.txt.asc")) -or
        -not (Test-Path -LiteralPath (Join-Path $CoordinatedGitHub "SHA256SUMS.txt.asc")) -or
        @(Get-ChildItem -LiteralPath $CoordinatedGitHub -Filter "ALIS_Win64_v2.0.89.zip*").Count -lt 1) {
        throw "Coordinated finalization did not produce both signatures and the refreshed Player archive"
    }

    $MultiWorkspace = Join-Path $TestRoot "multi-workspace"
    $MultiWindows = Join-Path $MultiWorkspace "game\windows-x86_64"
    $MultiLinux = Join-Path $MultiWorkspace "game\linux-x86_64"
    $MultiGitHub = Join-Path $MultiWorkspace "github"
    New-Item -ItemType Directory -Path `
        (Join-Path $MultiWindows "Alis\Binaries\Win64"), `
        (Join-Path $MultiLinux "Alis\Binaries\Linux"), `
        $MultiGitHub -Force | Out-Null
    "launcher" | Set-Content -LiteralPath (Join-Path $MultiWindows "Alis.exe") -Encoding Ascii
    "windows" | Set-Content -LiteralPath (Join-Path $MultiWindows "Alis\Binaries\Win64\Alis-Win64-Shipping.exe") -Encoding Ascii
    "#!/bin/sh" | Set-Content -LiteralPath (Join-Path $MultiLinux "Alis.sh") -Encoding Ascii
    [IO.File]::WriteAllBytes(
        (Join-Path $MultiLinux "Alis\Binaries\Linux\Alis-Linux-Shipping"),
        [byte[]](0x7f, 0x45, 0x4c, 0x46, 0x01)
    )
    Get-ChildItem -LiteralPath $ReleaseDir -File | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $MultiGitHub
    }
    $MultiManifestPath = Join-Path $MultiGitHub "release_manifest.json"
    $MultiManifest = Get-Content -LiteralPath $MultiManifestPath -Raw | ConvertFrom-Json
    $MultiManifest.schema = "alis-release-manifest-v4"
    $MultiManifest.release_version = "9.9.1"
    $MultiManifest.release_tag = "v9.9.1"
    $MultiManifest.status = "pending_owner_approval"
    $MultiManifest.product_review = @{ status = "pending_owner_approval" }
    $MultiManifest.rights_review = @{ status = "pending_owner_approval" }
    $MultiManifest | Add-Member -NotePropertyName public_source -NotePropertyValue $PublicSource -Force
    $MultiManifest.PSObject.Properties.Remove("approval_scope")
    $MultiManifest.artifacts = @($MultiManifest.artifacts | Where-Object {
            $_.name -ne "release-rights-review.json"
        })
    Remove-Item -LiteralPath (Join-Path $MultiGitHub "release-rights-review.json")
    $MultiManifest.PSObject.Properties.Remove("player_source")
    $env:ALIS_TEST_PACKAGE_DIR = $PackageDir
    $env:ALIS_TEST_WINDOWS_GAME = $MultiWindows
    $env:ALIS_TEST_LINUX_GAME = $MultiLinux
    try {
        $MultiDigests = & python -c "import os,sys; from pathlib import Path; sys.path.insert(0,os.environ['ALIS_TEST_PACKAGE_DIR']); import release_workspace as w; print(w.platform_game_tree_digest(Path(os.environ['ALIS_TEST_WINDOWS_GAME']),'windows-x86_64')); print(w.platform_game_tree_digest(Path(os.environ['ALIS_TEST_LINUX_GAME']),'linux-x86_64'))"
        Assert-CommandSucceeded -Action "Multi-platform game identities"
    }
    finally {
        Remove-Item Env:ALIS_TEST_PACKAGE_DIR, Env:ALIS_TEST_WINDOWS_GAME, Env:ALIS_TEST_LINUX_GAME -ErrorAction SilentlyContinue
    }
    $MultiManifest | Add-Member -NotePropertyName player_sources -NotePropertyValue @{
        "windows-x86_64" = @{
            revision = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
            source_state_sha256 = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"
            runtime_payload_tree_sha256 = [string]$MultiDigests[0]
            shipping_executable = "Alis/Binaries/Win64/Alis-Win64-Shipping.exe"
            shipping_executable_sha256 = (Get-FileHash -LiteralPath (Join-Path $MultiWindows "Alis\Binaries\Win64\Alis-Win64-Shipping.exe") -Algorithm SHA256).Hash.ToLowerInvariant()
        }
        "linux-x86_64" = @{
            revision = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
            source_state_sha256 = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"
            runtime_payload_tree_sha256 = [string]$MultiDigests[1]
            shipping_executable = "Alis/Binaries/Linux/Alis-Linux-Shipping"
            shipping_executable_sha256 = (Get-FileHash -LiteralPath (Join-Path $MultiLinux "Alis\Binaries\Linux\Alis-Linux-Shipping") -Algorithm SHA256).Hash.ToLowerInvariant()
        }
    } -Force
    $LinuxAcceptance = Join-Path $MultiGitHub "linux-acceptance.json"
    @{ runtime_payload_tree_sha256 = [string]$MultiDigests[1] } | ConvertTo-Json |
        Set-Content -LiteralPath $LinuxAcceptance -Encoding Ascii
    $LinuxAcceptanceHash = (Get-FileHash -LiteralPath $LinuxAcceptance -Algorithm SHA256).Hash.ToLowerInvariant()
    $MultiManifest.player_sources["linux-x86_64"].acceptance_artifact = "linux-acceptance.json"
    $MultiManifest.player_sources["linux-x86_64"].acceptance_sha256 = $LinuxAcceptanceHash
    $MultiManifest.artifacts += @{
        name = "linux-acceptance.json"
        byte_size = (Get-Item -LiteralPath $LinuxAcceptance).Length
        sha256 = $LinuxAcceptanceHash
    }
    $MultiManifest | ConvertTo-Json -Depth 10 |
        Set-Content -LiteralPath $MultiManifestPath -Encoding Ascii
    @{
        schema = "alis-release-workspace-v2"
        status = "complete"
        release_version = "9.9.1"
        release_tag = "v9.9.1"
        platforms = @("windows-x86_64", "linux-x86_64")
    } | ConvertTo-Json -Depth 4 |
        Set-Content -LiteralPath (Join-Path $MultiWorkspace "release-workspace.json") -Encoding Ascii

    $MultiFullWorkspace = Join-Path $PublicationRoot "v9.9.1"
    Copy-Item -LiteralPath $MultiWorkspace -Destination $MultiFullWorkspace -Recurse
    $MultiFullInput = Join-Path $PublicationRoot "inputs\v9.9.1"
    New-Item -ItemType Directory -Path $MultiFullInput | Out-Null
    & git -C $PendingFullSource tag v9.9.1 $PendingFullRevision
    Assert-CommandSucceeded -Action "Multi-platform candidate tag"
    & git clone --quiet --no-hardlinks $PendingFullSource (Join-Path $MultiFullInput "public-source")
    Assert-CommandSucceeded -Action "Retain multi-platform candidate source"
    & $ReleaseScript -ReleaseVersion "9.9.1" -ReleaseDir $MultiFullWorkspace -InputRoot $MultiFullInput `
        -GpgPath $GpgPath -GpgHome $GpgHome -SigningKeyFingerprint $Fingerprint
    Assert-CommandSucceeded -Action "Sign full multi-platform release before publication"
    $MultiRemote = Join-Path $TestRoot "multi-remote.git"
    & git init --bare -q $MultiRemote
    Assert-CommandSucceeded -Action "Local multi-platform publication remote"
    & $Publisher -ReleaseRoot $PublicationRoot -ReleaseTag "v9.9.1" -RemoteUrl $MultiRemote `
        -GpgPath $GpgPath -ExpectedFingerprint $Fingerprint
    Assert-CommandSucceeded -Action "Publish signed multi-platform release"
    if ((& git -C $MultiRemote rev-parse 'refs/tags/v9.9.1^{commit}') -cne $PendingFullRevision) {
        throw "Multi-platform publication did not tag its signed source."
    }

    & $ReleaseScript `
        -ReleaseVersion "9.9.1" `
        -ReleaseDir $MultiWorkspace `
        -Target Game `
        -GpgPath $GpgPath `
        -GpgHome $GpgHome `
        -SigningKeyFingerprint $Fingerprint
    if (-not $? -or
        -not (Test-Path -LiteralPath (Join-Path $MultiLinux "VERIFY_ALIS.sh")) -or
        -not (Test-Path -LiteralPath (Join-Path $MultiWindows "VERIFY_ALIS.bat")) -or
        -not (Test-Path -LiteralPath (Join-Path $MultiWindows "Verification\SHA256SUMS.txt.asc")) -or
        -not (Test-Path -LiteralPath (Join-Path $MultiLinux "Verification\SHA256SUMS.txt.asc")) -or
        (Test-Path -LiteralPath (Join-Path $MultiGitHub "SHA256SUMS.txt.asc")) -or
        (Test-Path -LiteralPath (Join-Path $MultiLinux "VERIFY_ALIS.bat"))) {
        throw "Workspace-v2 game finalization did not sign both platform projections only"
    }
    $MultiApproved = Get-Content -LiteralPath $MultiManifestPath -Raw | ConvertFrom-Json
    if ($MultiApproved.approval_scope -ne "game") {
        throw "Workspace-v2 game finalization did not record bounded game approval"
    }
    & python $WorkspaceTool verify --workspace-root $MultiWorkspace
    Assert-CommandSucceeded -Action "Signed multi-platform workspace verification"
    $Wsl = Get-Command "wsl.exe" -ErrorAction SilentlyContinue
    if ($Wsl) {
        $ShellVerifierFixture = Join-Path $TestRoot "verify_release_test_key.sh"
        $ShellVerifierText = Get-Content -LiteralPath (Join-Path $PackageDir "verify_release.sh") -Raw
        $ProductionFingerprint = "3B9885F0C2D8D927C27FAB58F61A530034CFB5E7"
        if (-not $ShellVerifierText.Contains($ProductionFingerprint)) {
            throw "Linux verifier does not bind the production release-key fingerprint"
        }
        $ShellVerifierText = $ShellVerifierText.Replace($ProductionFingerprint, $Fingerprint)
        [IO.File]::WriteAllText(
            $ShellVerifierFixture,
            $ShellVerifierText,
            [Text.UTF8Encoding]::new($false)
        )
        $WslRoot = "/mnt/" + $MultiLinux.Substring(0, 1).ToLowerInvariant() +
            $MultiLinux.Substring(2).Replace('\', '/')
        $WslVerifier = "/mnt/" + $ShellVerifierFixture.Substring(0, 1).ToLowerInvariant() +
            $ShellVerifierFixture.Substring(2).Replace('\', '/')
        & $Wsl.Source sh $WslVerifier $WslRoot
        Assert-CommandSucceeded -Action "Linux shell consumer verification"
        $WslBundleRoot = "/mnt/" + $BundleRoot.Substring(0, 1).ToLowerInvariant() +
            $BundleRoot.Substring(2).Replace('\', '/')
        & {
            $ErrorActionPreference = 'Continue'
            $ShellBundleResult = @(& $Wsl.Source sh $WslVerifier $WslBundleRoot 2>&1) -join "`n"
            if ($LASTEXITCODE -eq 0) {
                $script:BundleAccepted += "Linux shell"
            }
            elseif ($ShellBundleResult -notlike "*exactly one primary key*") {
                throw "Unexpected shell key-bundle verification result: $ShellBundleResult"
            }
        }
        "unexpected" | Set-Content -LiteralPath (Join-Path $MultiLinux "unexpected.bin") -Encoding Ascii
        $PreviousErrorAction = $ErrorActionPreference
        try {
            $ErrorActionPreference = "Continue"
            $RejectedShellOutput = @(& $Wsl.Source sh $WslVerifier $WslRoot 2>&1)
            $RejectedShellExit = $LASTEXITCODE
        }
        finally {
            $ErrorActionPreference = $PreviousErrorAction
        }
        if ($RejectedShellExit -eq 0 -or -not ($RejectedShellOutput -match "inventory differs")) {
            throw "Linux shell verifier accepted an unsigned extra file"
        }
        Remove-Item -LiteralPath (Join-Path $MultiLinux "unexpected.bin")
    }
    if ($BundleAccepted.Count) {
        throw "Unrelated signer was accepted from a mixed key bundle by: $($BundleAccepted -join ', ')."
    }

    New-Item -ItemType Directory -Path (Join-Path $GameDir "Alis\Content"), (Join-Path $GameDir "Engine\Content") -Force | Out-Null
    "game" | Set-Content -LiteralPath (Join-Path $GameDir "Alis.exe") -Encoding Ascii
    "alis data" | Set-Content -LiteralPath (Join-Path $GameDir "Alis\Content\fixture.bin") -Encoding Ascii
    "engine data" | Set-Content -LiteralPath (Join-Path $GameDir "Engine\Content\fixture.bin") -Encoding Ascii

    $RejectedUnrelatedGame = $false
    try {
        & $SignScript `
            -ReleaseDir $GameDir `
            -ApprovalDir $ReleaseDir `
            -Projection Game `
            -GpgPath (Join-Path $TestRoot "must-not-be-read-gpg.exe") `
            -GpgHome $GpgHome `
            -SigningKeyFingerprint $Fingerprint
    }
    catch {
        $RejectedUnrelatedGame = $_.Exception.Message -like "*same release workspace*"
    }
    if (-not $RejectedUnrelatedGame) {
        throw "Game signing accepted unrelated game and approval directories"
    }

    $GameDir = $CoordinatedGame
    $GameManifest = Join-Path $GameDir "Verification\SHA256SUMS.txt"
    if (-not ((Get-Content -LiteralPath $GameManifest) -match "\*Alis/Content/fixture\.bin") -or
        -not ((Get-Content -LiteralPath $GameManifest) -match "\*Engine/Content/fixture\.bin")) {
        throw "Game signature manifest does not preserve safe relative paths"
    }
    & $VerifyScript `
        -ReleaseDir $GameDir `
        -ManifestRelativePath "Verification\SHA256SUMS.txt" `
        -SignatureRelativePath "Verification\SHA256SUMS.txt.asc" `
        -BundledPublicKeyName "Verification\ALIS_PUBLIC_KEY.asc" `
        -AllowRelativeAssetPaths `
        -RequireExactInventory `
        -GpgPath $GpgPath `
        -ExpectedFingerprint $Fingerprint `
        -PublicKeyUrl ""
    if (-not $?) {
        throw "Signed game projection verification failed"
    }
    "mutated" | Set-Content -LiteralPath (Join-Path $GameDir "Alis\Content\fixture.bin") -Encoding Ascii
    $RejectedMutation = $false
    try {
        & $VerifyScript `
            -ReleaseDir $GameDir `
            -ManifestRelativePath "Verification\SHA256SUMS.txt" `
            -SignatureRelativePath "Verification\SHA256SUMS.txt.asc" `
            -BundledPublicKeyName "Verification\ALIS_PUBLIC_KEY.asc" `
            -AllowRelativeAssetPaths `
            -RequireExactInventory `
            -GpgPath $GpgPath `
            -ExpectedFingerprint $Fingerprint `
            -PublicKeyUrl ""
    }
    catch {
        $RejectedMutation = $_.Exception.Message -like "*Hash mismatch*"
    }
    if (-not $RejectedMutation) {
        throw "Game verification accepted a mutated packaged file"
    }
    "alis data" | Set-Content -LiteralPath (Join-Path $GameDir "Alis\Content\fixture.bin") -Encoding Ascii
    "unexpected" | Set-Content -LiteralPath (Join-Path $GameDir "unexpected.bin") -Encoding Ascii
    $RejectedExtra = $false
    try {
        & $VerifyScript `
            -ReleaseDir $GameDir `
            -ManifestRelativePath "Verification\SHA256SUMS.txt" `
            -SignatureRelativePath "Verification\SHA256SUMS.txt.asc" `
            -BundledPublicKeyName "Verification\ALIS_PUBLIC_KEY.asc" `
            -AllowRelativeAssetPaths `
            -RequireExactInventory `
            -GpgPath $GpgPath `
            -ExpectedFingerprint $Fingerprint `
            -PublicKeyUrl ""
    }
    catch {
        $RejectedExtra = $_.Exception.Message -like "*inventory mismatch*"
    }
    if (-not $RejectedExtra) {
        throw "Game verification accepted an unsigned extra file"
    }

    & $SignScript `
        -ReleaseDir $ReleaseDir `
        -GpgPath $GpgPath `
        -GpgHome $GpgHome `
        -SigningKeyFingerprint $Fingerprint
    if (-not $?) {
        throw "sign_release.ps1 failed"
    }

    $ExpectedHash = (Get-FileHash $ComponentManifestPath -Algorithm SHA256).Hash.ToLowerInvariant()
    $ExpectedLine = "$ExpectedHash *effective-component-manifest.json"
    $HashManifestPath = Join-Path $ReleaseDir "SHA256SUMS.txt"
    if ($ExpectedLine -notin (Get-Content -LiteralPath $HashManifestPath)) {
        throw "SHA256SUMS.txt does not cover the exact component manifest"
    }
    $ReadmeLines = @(Get-Content -LiteralPath (Join-Path $ReleaseDir "README.txt"))
    if ("PLAY ON WINDOWS" -notin $ReadmeLines -or "DEVELOP OR CONTRIBUTE" -notin $ReadmeLines) {
        throw "Combined release README.txt does not expose separate Player and Developer paths"
    }
    if ("Product terms: PRODUCT_TERMS.txt" -notin $ReadmeLines) {
        throw "Combined release README.txt does not route to Product terms"
    }

    & $VerifyScript `
        -ReleaseDir $ReleaseDir `
        -GpgPath $GpgPath `
        -PublicKeyPath (Join-Path $ReleaseDir "ALIS_PUBLIC_KEY.asc") `
        -ExpectedFingerprint $Fingerprint `
        -PublicKeyUrl ""
    if (-not $?) {
        throw "verify_release.ps1 failed"
    }
    if ($Wsl) {
        $WslFlatRoot = "/mnt/" + $ReleaseDir.Substring(0, 1).ToLowerInvariant() +
            $ReleaseDir.Substring(2).Replace('\', '/')
        & $Wsl.Source sh $WslVerifier $WslFlatRoot
        Assert-CommandSucceeded -Action "Flat GitHub shell consumer verification"
    }

    $DeveloperSubsetDir = Join-Path $TestRoot "developer-subset"
    New-Item -ItemType Directory -Path $DeveloperSubsetDir | Out-Null
    Copy-Item -LiteralPath `
        $HashManifestPath, `
        (Join-Path $ReleaseDir "SHA256SUMS.txt.asc"), `
        (Join-Path $ReleaseDir "ALIS_PUBLIC_KEY.asc"), `
        $ComponentManifestPath `
        -Destination $DeveloperSubsetDir
    & $VerifyScript `
        -ReleaseDir $DeveloperSubsetDir `
        -RequiredAsset "effective-component-manifest.json" `
        -GpgPath $GpgPath `
        -PublicKeyPath (Join-Path $DeveloperSubsetDir "ALIS_PUBLIC_KEY.asc") `
        -ExpectedFingerprint $Fingerprint `
        -PublicKeyUrl ""
    if (-not $?) {
        throw "Signed Developer subset verification failed"
    }
    if ((Test-Path -LiteralPath (Join-Path $ReleaseDir "sign_release_summary.txt")) -or
        (Test-Path -LiteralPath (Join-Path $ReleaseDir "verify_release_summary.txt")) -or
        (Test-Path -LiteralPath (Join-Path $DeveloperSubsetDir "verify_release_summary.txt"))) {
        throw "Signing or verification diagnostics leaked into the public asset directory"
    }
    $RejectedMissingEntry = $false
    try {
        & $VerifyScript `
            -ReleaseDir $DeveloperSubsetDir `
            -RequiredAsset "not-in-signed-manifest.bin" `
            -GpgPath $GpgPath `
            -PublicKeyPath (Join-Path $DeveloperSubsetDir "ALIS_PUBLIC_KEY.asc") `
            -ExpectedFingerprint $Fingerprint `
            -PublicKeyUrl ""
    }
    catch {
        $RejectedMissingEntry = $_.Exception.Message -like "*must appear exactly once*"
    }
    if (-not $RejectedMissingEntry) {
        throw "Subset verification accepted an asset absent from the signed manifest"
    }

    Write-Host "[OK] Flat full-release and signed Developer-subset verification passed"
}
finally {
    if (Test-Path -LiteralPath $GpgConfPath) {
        & $GpgConfPath --homedir $GpgHomeArgument --kill gpg-agent 2>$null
    }

    if (Test-Path -LiteralPath $TestRoot) {
        $ResolvedTemp = [IO.Path]::GetFullPath($ProjectTmpRoot).TrimEnd('\', '/')
        $ResolvedTestRoot = (Resolve-Path -LiteralPath $TestRoot).Path
        if (-not $ResolvedTestRoot.StartsWith(
                $ResolvedTemp + [IO.Path]::DirectorySeparatorChar,
                [System.StringComparison]::OrdinalIgnoreCase)) {
            throw "Refusing to remove unexpected test path: $ResolvedTestRoot"
        }
        Remove-Item -LiteralPath $ResolvedTestRoot -Recurse -Force
    }
}
