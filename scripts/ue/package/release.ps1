#Requires -Version 5.1
# License terms: see repository root LICENSE.

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$')]
    [string]$ReleaseVersion,
    [ValidateSet("All", "Game")][string]$Target = "All",
    [switch]$SkipSigning,
    [string]$SourceCommit,
    [string]$InputRoot,
    [string]$ReleaseDir,
    [string]$PublicSourceRoot,
    [string]$PlayerPackageRoot,
    [string]$PlayerEvidence,
    [string]$LinuxPackageRoot,
    [string]$LinuxAcceptance,
    [string]$DeveloperReleaseDir,
    [string]$ComponentManifest,
    [string]$DependencyReport,
    [string]$PrivacyReport,
    [string]$MapLoadReport,
    [string]$ProductTerms,
    [string]$FinalPublicSourceRoot,
    [string]$PublicRemoteUrl = "https://github.com/fallintodusk/alis.git",
    [string]$PublicBranch = "main",
    [string]$GpgPath,
    [string]$GpgHome,
    [string]$SigningKeyFingerprint
)

$ErrorActionPreference = "Stop"
$AcceptInconclusivePerformance = $true
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$ProjectRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $ScriptDir))
. (Join-Path $ScriptDir 'release_progress.ps1')
$ReleaseAttempt = "Release $ReleaseVersion"
$ReleaseClock = [Diagnostics.Stopwatch]::StartNew()
$ProjectReleaseProgressPath = New-ProjectReleaseJournal -ProjectRoot $ProjectRoot -ReleaseTag "v$ReleaseVersion"
Write-ProjectReleaseProgress -Status RUN -Stage $ReleaseAttempt
trap {
    Write-ProjectReleaseProgress -Status FAIL -Stage $ReleaseAttempt -Clock $ReleaseClock `
        -Outcome 'failed' -ExitCode 1 -ErrorMessage $_.Exception.Message
    break
}
. (Join-Path $ScriptDir 'release_check_policy.ps1')
$CheckPolicy = Resolve-ProjectReleaseCheckPolicy -Selection $env:RELEASE_CHECKS
$SkipPerformanceBenchmark = $CheckPolicy.Performance -ceq 'off'
if ($CheckPolicy.DiagnosticOnly -and (!$SkipSigning -or $Target -ne 'All' -or $InputRoot -or $ReleaseDir)) {
    throw 'Disabling a required public check requires RELEASE_SIGN=0 and the automatic diagnostic output path.'
}

function Complete-ProjectReleaseAttempt {
    param([string]$Outcome, [string]$Status = 'PASS')
    Write-ProjectReleaseProgress -Status $Status -Stage $ReleaseAttempt -Clock $ReleaseClock `
        -Outcome $Outcome -ExitCode 0
}

$Python = Get-Command python -ErrorAction SilentlyContinue
if (-not $Python) {
    throw "Python was not found on PATH."
}

function Resolve-ProjectPath {
    param(
        [string]$Path,
        [string]$DefaultPath
    )

    $Candidate = if ([string]::IsNullOrWhiteSpace($Path)) { $DefaultPath } else { $Path }
    if (-not [IO.Path]::IsPathRooted($Candidate)) {
        $Candidate = Join-Path $ProjectRoot $Candidate
    }
    return [IO.Path]::GetFullPath($Candidate)
}

function Assert-PathUnderRoot {
    param(
        [string]$Path,
        [string]$Root,
        [string]$Description
    )

    $ResolvedRoot = [IO.Path]::GetFullPath($Root).TrimEnd('\', '/')
    if (-not $Path.StartsWith(
            $ResolvedRoot + [IO.Path]::DirectorySeparatorChar,
            [StringComparison]::OrdinalIgnoreCase)) {
        throw "$Description must remain under $ResolvedRoot`: $Path"
    }
}

function Invoke-PythonReleaseTool {
    param([string[]]$Arguments)

    & $Python.Source (Join-Path $ScriptDir "prepare_release.py") @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "Release manifest command failed: $($Arguments -join ' ')"
    }
}

function Get-OneFile {
    param(
        [string]$Directory,
        [string]$Filter,
        [string]$Description
    )

    $Matches = @(Get-ChildItem -LiteralPath $Directory -Filter $Filter -File -ErrorAction Stop)
    if ($Matches.Count -ne 1) {
        throw "Expected exactly one $Description in $Directory; found $($Matches.Count)."
    }
    return $Matches[0].FullName
}

function Read-ReleaseManifest {
    param([string]$Directory, [switch]$CheckPerformanceSelection)

    $ManifestPath = Join-Path $Directory "release_manifest.json"
    if (-not (Test-Path -LiteralPath $ManifestPath -PathType Leaf)) {
        throw "Release manifest is missing: $ManifestPath"
    }
    $Document = Get-Content -LiteralPath $ManifestPath -Raw | ConvertFrom-Json
    if ($Document.performance_review.status -ceq 'inconclusive' -and -not $AcceptInconclusivePerformance) {
        throw 'Release policy requires a passing performance result.'
    }
    if ($CheckPerformanceSelection -and $CheckPolicy.PerformanceSpecified) {
        $ExpectedPerformance = if ($SkipPerformanceBenchmark) { @('not_run') } else { @('accepted', 'inconclusive') }
        if ($Document.performance_review.status -cnotin $ExpectedPerformance) {
            throw 'The release workspace performance evidence differs from RELEASE_CHECKS. Resume without changing its policy.'
        }
    }
    return $Document
}

function Remove-ObsoleteUnsignedRelease {
    param(
        [string]$Directory,
        [string]$ExpectedDirectory,
        [string]$ReleaseRoot,
        [string]$ReleaseVersion,
        [string]$ReleaseTag,
        [object]$Manifest
    )

    $ResolvedDirectory = [IO.Path]::GetFullPath($Directory).TrimEnd('\', '/')
    $ResolvedExpected = [IO.Path]::GetFullPath($ExpectedDirectory).TrimEnd('\', '/')
    $ResolvedReleaseRoot = [IO.Path]::GetFullPath($ReleaseRoot).TrimEnd('\', '/')
    if (-not $ResolvedDirectory.Equals($ResolvedExpected, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Obsolete release cleanup is limited to the default version path: $ResolvedExpected"
    }
    Assert-PathUnderRoot -Path $ResolvedDirectory -Root $ResolvedReleaseRoot -Description "Obsolete release directory"
    if ($Manifest.schema -notin @("alis-release-manifest-v1", "alis-release-manifest-v2", "alis-release-manifest-v3") -or
        $Manifest.status -ne "pending_owner_approval" -or
        $Manifest.release_version -ne $ReleaseVersion -or
        $Manifest.release_tag -ne $ReleaseTag) {
        throw "Obsolete release is not the matching unsigned pending release; it was left unchanged for inspection."
    }

    $OldSigningManifest = Join-Path $ResolvedDirectory "SHA256SUMS.txt"
    $OldSignature = Join-Path $ResolvedDirectory "SHA256SUMS.txt.asc"
    if ((Test-Path -LiteralPath $OldSigningManifest) -or (Test-Path -LiteralPath $OldSignature)) {
        throw "Obsolete release has signed or incomplete signing output; it was left unchanged for inspection."
    }
    $ReleaseItem = Get-Item -LiteralPath $ResolvedDirectory -Force
    if (($ReleaseItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
        throw "Obsolete release path is a reparse point; it was left unchanged for inspection."
    }

    Remove-Item -LiteralPath $ResolvedDirectory -Recurse -Force
}

function Remove-AutomaticReleaseInputs {
    param(
        [string]$InputRoot,
        [string]$ProjectTmpRoot,
        [bool]$UsesExplicitInputs
    )

    if ($UsesExplicitInputs -or -not (Test-Path -LiteralPath $InputRoot)) {
        return
    }
    Assert-PathUnderRoot -Path $InputRoot -Root $ProjectTmpRoot -Description "Automatic release inputs"
    Remove-Item -LiteralPath $InputRoot -Recurse -Force
}

$ReleaseTag = "v$ReleaseVersion"
$ResolvedInputRoot = Resolve-ProjectPath -Path $InputRoot -DefaultPath "tmp\release\inputs\$ReleaseTag"
$ResolvedReleaseDir = Resolve-ProjectPath -Path $ReleaseDir -DefaultPath "tmp\release\$ReleaseTag"
if ($CheckPolicy.DiagnosticOnly) {
    $DiagnosticRoot = Join-Path $ProjectRoot ('tmp/release/diagnostic/' + [Guid]::NewGuid().ToString('N'))
    $ResolvedInputRoot = Join-Path $DiagnosticRoot 'inputs'
    $ResolvedReleaseDir = Join-Path $DiagnosticRoot 'workspace'
}
$ExistingWorkspaceStatePath = Join-Path $ResolvedReleaseDir "release-workspace.json"
$PolicyJson = & $Python.Source (Join-Path $ScriptDir "release_platforms.py") policy
if ($LASTEXITCODE -ne 0) { throw "Unable to resolve release platform policy." }
$RequiredWorkspaceSchema = [string](($PolicyJson -join "`n" | ConvertFrom-Json).workspace_schema)
if (Test-Path -LiteralPath $ExistingWorkspaceStatePath -PathType Leaf) {
    $ExistingWorkspaceState = Get-Content -LiteralPath $ExistingWorkspaceStatePath -Raw | ConvertFrom-Json
    $RequiredWorkspaceSchema = [string]$ExistingWorkspaceState.schema
    if ($RequiredWorkspaceSchema -notin @("alis-release-workspace-v1", "alis-release-workspace-v2")) {
        throw "Unsupported release workspace schema: $RequiredWorkspaceSchema"
    }
}
$UseMultiPlatformSchema = $RequiredWorkspaceSchema -eq "alis-release-workspace-v2"
$ResolvedGameDir = Join-Path $ResolvedReleaseDir "game"
$ResolvedGitHubDir = Join-Path $ResolvedReleaseDir "github"
$ResolvedPlayerPackageRoot = Resolve-ProjectPath -Path $PlayerPackageRoot -DefaultPath "Saved\PackageRelease\KazanPlayableTour\Candidate"
$ResolvedLinuxPackageRoot = Resolve-ProjectPath -Path $LinuxPackageRoot -DefaultPath (Join-Path $ResolvedInputRoot "linux-package")
$ResolvedLinuxAcceptance = if ([string]::IsNullOrWhiteSpace($LinuxAcceptance)) {
    $null
}
else {
    Resolve-ProjectPath -Path $LinuxAcceptance -DefaultPath ""
}
$WorkspaceTool = Join-Path $ScriptDir "release_workspace.py"
$ProjectTmpRoot = Join-Path $ProjectRoot "tmp"
$ReleaseRoot = Join-Path $ProjectTmpRoot "release"
Assert-PathUnderRoot -Path $ResolvedReleaseDir -Root $ProjectTmpRoot -Description "ReleaseDir"
if ($Target -eq "Game" -and $SkipSigning) {
    throw "TARGET=game is a signing command and cannot be combined with RELEASE_SIGN=0."
}
if ($Target -eq "Game" -and -not (Test-Path -LiteralPath $ResolvedReleaseDir -PathType Container)) {
    throw "TARGET=game requires an existing reviewed release workspace: $ResolvedReleaseDir"
}
$UsesExplicitInputs = -not [string]::IsNullOrWhiteSpace($PublicSourceRoot) -or
    -not [string]::IsNullOrWhiteSpace($PlayerPackageRoot) -or
    -not [string]::IsNullOrWhiteSpace($PlayerEvidence) -or
    -not [string]::IsNullOrWhiteSpace($LinuxPackageRoot) -or
    -not [string]::IsNullOrWhiteSpace($LinuxAcceptance) -or
    -not [string]::IsNullOrWhiteSpace($DeveloperReleaseDir) -or
    -not [string]::IsNullOrWhiteSpace($ComponentManifest) -or
    -not [string]::IsNullOrWhiteSpace($DependencyReport) -or
    -not [string]::IsNullOrWhiteSpace($PrivacyReport) -or
    -not [string]::IsNullOrWhiteSpace($MapLoadReport)
if ($CheckPolicy.DiagnosticOnly -and ($UsesExplicitInputs -or [version]$ReleaseVersion -lt [version]'3.0.0')) {
    throw 'Public input diagnostics require automatic source preparation for release 3.0.0 or later.'
}
if ($UsesExplicitInputs -and $env:RELEASE_CHECKS -and !(Test-Path -LiteralPath $ResolvedReleaseDir)) {
    throw 'RELEASE_CHECKS applies to automatic release preparation, not explicitly supplied evidence.'
}
if ([version]$ReleaseVersion -ge [version]'3.0.0' -and
    -not $UsesExplicitInputs -and $Target -ne 'Game' -and
    -not (Test-Path -LiteralPath $ExistingWorkspaceStatePath -PathType Leaf)) {
    $FullCommitPattern = '^[0-9a-f]{40}$'
    $SourceHead = [string](& git -C $ProjectRoot rev-parse --quiet --verify 'HEAD^{commit}')
    if ($LASTEXITCODE -ne 0 -or $SourceHead -cnotmatch $FullCommitPattern) {
        throw 'Automatic release preparation could not resolve HEAD to a full commit ID.'
    }
    if (-not $SourceCommit) {
        $SourceCommit = $SourceHead
    }
    if ($SourceCommit -cnotmatch $FullCommitPattern) {
        throw 'Automatic release preparation requires SOURCE_COMMIT as one full 40-digit commit ID.'
    }
    if ($SourceHead -cne $SourceCommit) {
        throw 'SOURCE_COMMIT does not match the current release checkout HEAD.'
    }
    $SourceStatus = @(& git -C $ProjectRoot status --porcelain=v1 --untracked-files=all)
    if ($LASTEXITCODE -ne 0 -or @($SourceStatus | Where-Object {
            -not [string]::IsNullOrWhiteSpace($_)
        }).Count -ne 0) {
        throw 'Automatic release preparation requires a clean frozen source checkout.'
    }
    Write-Host "[Release] Frozen source commit: $SourceCommit"
    Invoke-ProjectReleaseStage -Stage "Source admission $SourceCommit" -Operation {
        $resolver = Join-Path $ProjectRoot 'tools\World\ExecutionEnvironment\resolve_python_host.ps1'
        $worldPython = @(& $resolver)
        if ($LASTEXITCODE -ne 0 -or $worldPython.Count -ne 1) {
            throw 'Unable to resolve the pinned World Python host for release preparation.'
        }
    }
}
$SigningManifest = Join-Path $ResolvedGitHubDir "SHA256SUMS.txt"
$Signature = Join-Path $ResolvedGitHubDir "SHA256SUMS.txt.asc"
$GitHubVerifyArguments = @{ ReleaseDir = $ResolvedGitHubDir }
$GameProjections = @(if ($UseMultiPlatformSchema) {
    @(
        [PSCustomObject]@{ Platform = "windows-x86_64"; Directory = (Join-Path $ResolvedGameDir "windows-x86_64") },
        [PSCustomObject]@{ Platform = "linux-x86_64"; Directory = (Join-Path $ResolvedGameDir "linux-x86_64") }
    )
}
else {
    @([PSCustomObject]@{ Platform = $null; Directory = $ResolvedGameDir })
})
foreach ($GameProjection in $GameProjections) {
    $GameProjection | Add-Member -NotePropertyName Manifest -NotePropertyValue `
        (Join-Path $GameProjection.Directory "Verification\SHA256SUMS.txt")
    $GameProjection | Add-Member -NotePropertyName Signature -NotePropertyValue `
        (Join-Path $GameProjection.Directory "Verification\SHA256SUMS.txt.asc")
    $VerifyArguments = @{
        ReleaseDir = $GameProjection.Directory
        ManifestRelativePath = "Verification\SHA256SUMS.txt"
        SignatureRelativePath = "Verification\SHA256SUMS.txt.asc"
        BundledPublicKeyName = "Verification\ALIS_PUBLIC_KEY.asc"
        AllowRelativeAssetPaths = $true
        RequireExactInventory = $true
    }
    $GameProjection | Add-Member -NotePropertyName VerifyArguments -NotePropertyValue $VerifyArguments
}
if ($GpgPath) {
    $GitHubVerifyArguments.GpgPath = $GpgPath
    foreach ($GameProjection in $GameProjections) {
        $GameProjection.VerifyArguments.GpgPath = $GpgPath
    }
}
if ($SigningKeyFingerprint) {
    $GitHubVerifyArguments.ExpectedFingerprint = $SigningKeyFingerprint
    foreach ($GameProjection in $GameProjections) {
        $GameProjection.VerifyArguments.ExpectedFingerprint = $SigningKeyFingerprint
    }
}
$PreparedThisRun = $false
$AutomaticPlayerEvidence = $null

if (Test-Path -LiteralPath $ResolvedReleaseDir -PathType Container) {
    $WorkspaceState = Join-Path $ResolvedReleaseDir "release-workspace.json"
    $FlatManifest = Join-Path $ResolvedReleaseDir "release_manifest.json"
    if (Test-Path -LiteralPath $WorkspaceState -PathType Leaf) {
        $RecoveryArguments = @('recover-github', '--workspace-root', $ResolvedReleaseDir)
        if ($AcceptInconclusivePerformance) { $RecoveryArguments += '--accept-inconclusive-performance' }
        Invoke-ProjectReleaseStage -Stage 'Release workspace recovery and verification' -Operation {
            & $Python.Source $WorkspaceTool @RecoveryArguments
            if ($LASTEXITCODE -ne 0) {
                throw "Unable to recover an interrupted GitHub projection replacement."
            }
            $null = Read-ReleaseManifest -Directory $ResolvedGitHubDir -CheckPerformanceSelection
            $ExistingWorkspace = Get-Content -LiteralPath $WorkspaceState -Raw | ConvertFrom-Json
            if ($ExistingWorkspace.schema -eq "alis-release-workspace-v2") {
                & $Python.Source $WorkspaceTool adopt-v2 `
                    --workspace-root $ResolvedReleaseDir `
                    --windows-candidate-root (Join-Path $ResolvedPlayerPackageRoot "Windows") `
                    --linux-candidate-root $ResolvedLinuxPackageRoot
            }
            else {
                & $Python.Source $WorkspaceTool adopt `
                    --workspace-root $ResolvedReleaseDir `
                    --candidate-root $ResolvedPlayerPackageRoot
            }
            if ($LASTEXITCODE -ne 0) {
                throw "Unable to resume the release workspace game adoption."
            }
            & $Python.Source $WorkspaceTool verify --workspace-root $ResolvedReleaseDir
            if ($LASTEXITCODE -ne 0) {
                throw "Release workspace verification failed."
            }
        }
    }
    elseif (Test-Path -LiteralPath $FlatManifest -PathType Leaf) {
        $ExistingManifest = Read-ReleaseManifest -Directory $ResolvedReleaseDir
        if (-not $SkipSigning) {
            throw "Release directory uses an obsolete public layout. Run the unsigned release command first to remove and replace it."
        }
        $ExpectedReleaseDir = Join-Path $ReleaseRoot $ReleaseTag
        Remove-ObsoleteUnsignedRelease `
            -Directory $ResolvedReleaseDir `
            -ExpectedDirectory $ExpectedReleaseDir `
            -ReleaseRoot $ReleaseRoot `
            -ReleaseVersion $ReleaseVersion `
            -ReleaseTag $ReleaseTag `
            -Manifest $ExistingManifest
        Write-Host "[Release] Removed obsolete unsigned release: $ResolvedReleaseDir"
    }
    else {
        throw "Release directory has no recognized game/github workspace: $ResolvedReleaseDir"
    }
}

if (-not (Test-Path -LiteralPath $ResolvedReleaseDir -PathType Container)) {
    if (-not $UsesExplicitInputs) {
        $PublicInputArguments = @{ ReleaseVersion = $ReleaseVersion; InputRoot = $ResolvedInputRoot; SourceCommit = $SourceCommit }
        if ($CheckPolicy.DisabledPublicChecks.Count) {
            $PublicInputArguments.DisabledChecks = $CheckPolicy.DisabledPublicChecks
        }
        if ($CheckPolicy.DiagnosticOnly) {
            Invoke-ProjectReleaseStage -Stage 'Public input diagnostics' -Operation {
                & (Join-Path $ScriptDir 'prepare_release_inputs.ps1') @PublicInputArguments
                if ($LASTEXITCODE -ne 0) { throw 'Public input diagnostics failed.' }
            }
            Write-Host "[Release] Diagnostic inputs: $ResolvedInputRoot"
            Complete-ProjectReleaseAttempt -Outcome 'diagnostic_only'
            exit 0
        }

        $AcceptanceScript = Join-Path $ProjectRoot "scripts\ue\world\accept_playable_tour_candidate.ps1"
        $BenchmarkArguments = @{}
        if ($SkipPerformanceBenchmark) { $BenchmarkArguments.SkipPerformanceBenchmark = $true }
        if ($CheckPolicy.Performance -ceq 'reuse') { $BenchmarkArguments.RequireMeasuredPerformance = $true }
        $StatusJson = @(& $AcceptanceScript -Mode Status -ReleaseVersion $ReleaseVersion `
                -AcceptInconclusivePerformance:$AcceptInconclusivePerformance @BenchmarkArguments)
        if ($LASTEXITCODE -ne 0 -or $StatusJson.Count -ne 1) {
            throw "Unable to resolve the player Candidate acceptance state."
        }
        $AcceptanceStatus = $StatusJson[0] | ConvertFrom-Json
        if ($CheckPolicy.Performance -ceq 'reuse' -and ($AcceptanceStatus.state -notin @('awaiting_operator', 'accepted') -or
                [string]::IsNullOrWhiteSpace([string]$AcceptanceStatus.composite))) {
            throw 'Performance reuse requires a current candidate with verified benchmark evidence.'
        }
        $InputsToReplace = if ([string]::IsNullOrWhiteSpace($InputRoot)) { Join-Path $ReleaseRoot 'inputs' } else { $ResolvedInputRoot }
        if (Test-Path -LiteralPath $InputsToReplace) {
            Assert-PathUnderRoot -Path $InputsToReplace -Root $ProjectTmpRoot -Description 'InputRoot'
            Remove-Item -LiteralPath $InputsToReplace -Recurse -Force
        }
        Invoke-ProjectReleaseStage -Stage 'Public release inputs' -Operation {
            & (Join-Path $ScriptDir 'prepare_release_inputs.ps1') @PublicInputArguments
            if ($LASTEXITCODE -ne 0) { throw 'Automatic release input preparation failed.' }
        }
        if ($AcceptanceStatus.state -in @("candidate_missing", "candidate_stale")) {
            Invoke-ProjectReleaseStage -Stage 'Player candidate validation' -Operation {
                & (Join-Path $ProjectRoot "scripts\ue\world\test\performance\run_kazan_playable_tour.ps1") `
                    -AcceptInconclusivePerformance:$AcceptInconclusivePerformance @BenchmarkArguments
                if ($LASTEXITCODE -ne 0) {
                    throw "Player Candidate machine acceptance failed."
                }
            }
            $StatusJson = @(& $AcceptanceScript -Mode Status -ReleaseVersion $ReleaseVersion `
                    -AcceptInconclusivePerformance:$AcceptInconclusivePerformance @BenchmarkArguments)
            if ($LASTEXITCODE -ne 0 -or $StatusJson.Count -ne 1) {
                throw "Unable to recheck the player Candidate acceptance state."
            }
            $AcceptanceStatus = $StatusJson[0] | ConvertFrom-Json
            if ($AcceptanceStatus.state -notin @("awaiting_operator", "accepted")) {
                throw "The machine gate did not produce a reviewable Candidate."
            }
        }
        else {
            Write-ProjectReleaseProgress -Status SKIP -Stage 'Player validation (reusing candidate evidence)'
        }
        if ($AcceptanceStatus.state -notin @("awaiting_operator", "accepted") -or
            [string]::IsNullOrWhiteSpace([string]$AcceptanceStatus.composite)) {
            throw "The player Candidate has no current machine-acceptance evidence."
        }
        $AutomaticPlayerEvidence = [string]$AcceptanceStatus.composite

        if ($UseMultiPlatformSchema) {
            . (Join-Path $ProjectRoot "scripts\config\Resolve-UEConfig.ps1")
            $ReleaseConfig = Resolve-UEConfig -ConfigDir (Join-Path $ProjectRoot "scripts\config")
            if ([string]::IsNullOrWhiteSpace([string]$ReleaseConfig.UE_SOURCE_PATH)) {
                throw "UE_SOURCE_PATH is required for the Linux public-release package."
            }
            Write-Host "[Release] Building and verifying the Linux x86-64 player package."
            & (Join-Path $ScriptDir "package_release.ps1") `
                -OutputDir $ResolvedLinuxPackageRoot `
                -Platform Linux `
                -EngineRoot $ReleaseConfig.UE_SOURCE_PATH `
                -SourceRelease
            if ($LASTEXITCODE -ne 0) {
                throw "Linux player package preparation failed."
            }
        }
    }

    $ResolvedPublicSourceRoot = Resolve-ProjectPath -Path $PublicSourceRoot -DefaultPath (Join-Path $ResolvedInputRoot "public-source")
    $ResolvedPlayerEvidence = if ($AutomaticPlayerEvidence) {
        [IO.Path]::GetFullPath($AutomaticPlayerEvidence)
    }
    else {
        Resolve-ProjectPath -Path $PlayerEvidence -DefaultPath "Saved\Validation\WorldRealization\playable-tour\Candidate\operator-acceptance.json"
    }
    $ResolvedDeveloperReleaseDir = Resolve-ProjectPath -Path $DeveloperReleaseDir -DefaultPath (Join-Path $ResolvedInputRoot "developer")
    $ResolvedComponentManifest = Resolve-ProjectPath -Path $ComponentManifest -DefaultPath (Join-Path $ResolvedInputRoot "reports\effective-component-manifest.json")
    $ResolvedDependencyReport = Resolve-ProjectPath -Path $DependencyReport -DefaultPath (Join-Path $ResolvedInputRoot "reports\developer-dependency-report.json")
    $ResolvedPrivacyReport = Resolve-ProjectPath -Path $PrivacyReport -DefaultPath (Join-Path $ResolvedInputRoot "reports\public-source-privacy.json")
    $ResolvedMapLoadReport = Resolve-ProjectPath -Path $MapLoadReport -DefaultPath (Join-Path $ResolvedInputRoot "reports\public-world-map-load.json")
    $ResolvedProductTerms = Resolve-ProjectPath -Path $ProductTerms -DefaultPath "PRODUCT_TERMS.txt"

    $RequiredDirectories = @($ResolvedPublicSourceRoot, $ResolvedPlayerPackageRoot, $ResolvedDeveloperReleaseDir)
    if ($UseMultiPlatformSchema) {
        $RequiredDirectories += $ResolvedLinuxPackageRoot
    }
    foreach ($RequiredDirectory in $RequiredDirectories) {
        if (-not (Test-Path -LiteralPath $RequiredDirectory -PathType Container)) {
            throw "Required release input directory is missing: $RequiredDirectory"
        }
    }
    $RequiredFiles = @($ResolvedPlayerEvidence, $ResolvedComponentManifest, $ResolvedDependencyReport, $ResolvedPrivacyReport, $ResolvedMapLoadReport, $ResolvedProductTerms)
    foreach ($RequiredFile in $RequiredFiles) {
        if (-not (Test-Path -LiteralPath $RequiredFile -PathType Leaf)) {
            throw "Required release input file is missing: $RequiredFile"
        }
    }

    $DeveloperPayloadManifest = Get-OneFile -Directory $ResolvedDeveloperReleaseDir -Filter "*.developer-payload.json" -Description "developer payload manifest"
    $AttributionNotice = Get-OneFile -Directory $ResolvedDeveloperReleaseDir -Filter "*.notices.json" -Description "developer attribution notice"
    $PrepareArguments = @(
        "-NoLogo", "-NoProfile", "-ExecutionPolicy", "Bypass",
        "-File", (Join-Path $ScriptDir "prepare_release.ps1"),
        "-ReleaseDir", $ResolvedReleaseDir,
        "-PublicSourceRoot", $ResolvedPublicSourceRoot,
        "-PlayerPackageRoot", $ResolvedPlayerPackageRoot,
        "-PlayerEvidence", $ResolvedPlayerEvidence,
        "-DeveloperReleaseDir", $ResolvedDeveloperReleaseDir,
        "-DeveloperPayloadManifest", $DeveloperPayloadManifest,
        "-ComponentManifest", $ResolvedComponentManifest,
        "-DependencyReport", $ResolvedDependencyReport,
        "-PrivacyReport", $ResolvedPrivacyReport,
        "-MapLoadReport", $ResolvedMapLoadReport,
        "-AttributionNotice", $AttributionNotice,
        "-ProductTerms", $ResolvedProductTerms,
        "-ReleaseVersion", $ReleaseVersion
    )
    if ($AcceptInconclusivePerformance) { $PrepareArguments += '-AcceptInconclusivePerformance' }
    if ($UseMultiPlatformSchema) {
        $PrepareArguments += @("-LinuxPackageRoot", $ResolvedLinuxPackageRoot)
        if ($ResolvedLinuxAcceptance) {
            $PrepareArguments += @("-LinuxAcceptance", $ResolvedLinuxAcceptance)
        }
    }
    Invoke-ProjectReleaseStage -Stage 'Release workspace assembly' -Operation {
        & powershell.exe @PrepareArguments
        if ($LASTEXITCODE -ne 0) {
            throw "Release preparation failed."
        }
    }
    $PreparedThisRun = $true
}

$Manifest = Read-ReleaseManifest -Directory $ResolvedGitHubDir -CheckPerformanceSelection
if ($Manifest.schema -notin @("alis-release-manifest-v3", "alis-release-manifest-v4")) {
    throw "Release directory uses an unsupported manifest schema."
}
if ($UseMultiPlatformSchema -ne ($Manifest.schema -eq "alis-release-manifest-v4")) {
    throw "Release manifest generation does not match the selected workspace schema."
}
if ($Manifest.release_version -ne $ReleaseVersion -or $Manifest.release_tag -ne $ReleaseTag) {
    throw "Release directory identity does not match requested version $ReleaseVersion."
}
$ApprovalScope = if ($Manifest.PSObject.Properties["approval_scope"]) {
    [string]$Manifest.approval_scope
}
else {
    "full"
}
$RequestedApprovalScope = if ($Target -eq "Game") { "game" } else { "full" }
if ($Target -eq "All" -and $Manifest.status -eq "ready_for_signature" -and $ApprovalScope -eq "game") {
    throw "Game-only approval cannot be promoted to a full GitHub release; prepare a new release workspace."
}

$HasSigningManifest = Test-Path -LiteralPath $SigningManifest -PathType Leaf
$HasSignature = Test-Path -LiteralPath $Signature -PathType Leaf
if ($HasSigningManifest -ne $HasSignature) {
    throw "Release directory contains an incomplete signing result; inspect it before retrying."
}
$SignedGameProjectionCount = 0
foreach ($GameProjection in $GameProjections) {
    $HasProjectionManifest = Test-Path -LiteralPath $GameProjection.Manifest -PathType Leaf
    $HasProjectionSignature = Test-Path -LiteralPath $GameProjection.Signature -PathType Leaf
    if ($HasProjectionManifest -ne $HasProjectionSignature) {
        throw "Game projection contains an incomplete signing result: $($GameProjection.Directory)"
    }
    if ($HasProjectionManifest) {
        $SignedGameProjectionCount++
    }
}
$AllGameProjectionsSigned = $SignedGameProjectionCount -eq $GameProjections.Count
$AnyGameProjectionSigned = $SignedGameProjectionCount -gt 0
if ($AnyGameProjectionSigned -and -not $AllGameProjectionsSigned) {
    throw "Release workspace contains only a partially signed platform set."
}

if ($HasSigningManifest) {
    if ($SkipSigning) {
        throw "Unsigned rehearsal requires an unsigned release directory: $ResolvedReleaseDir"
    }
    if (-not $AllGameProjectionsSigned) {
        throw "Signed GitHub projection is missing the signed game projection."
    }
    Invoke-ProjectReleaseStage -Stage 'Existing signed release verification' -Operation {
        & (Join-Path $ScriptDir "verify_release.ps1") @GitHubVerifyArguments
        if (-not $?) {
            throw "Consumer-side release verification failed."
        }
        foreach ($GameProjection in $GameProjections) {
            $ProjectionVerifyArguments = $GameProjection.VerifyArguments
            & (Join-Path $ScriptDir "verify_release.ps1") @ProjectionVerifyArguments
            if (-not $?) {
                throw "Game projection verification failed: $($GameProjection.Platform)"
            }
        }
    }
    Remove-AutomaticReleaseInputs `
        -InputRoot $ResolvedInputRoot `
        -ProjectTmpRoot $ProjectTmpRoot `
        -UsesExplicitInputs $UsesExplicitInputs
    Write-Host "[OK] Existing signed release verified: $ResolvedReleaseDir" -ForegroundColor Green
    Complete-ProjectReleaseAttempt -Outcome 'signed_release_verified'
    exit 0
}

Invoke-ProjectReleaseStage -Stage 'Release manifest verification' -Operation {
    Invoke-PythonReleaseTool -Arguments @("verify", "--release-dir", $ResolvedGitHubDir)
}
if ($Manifest.performance_review.status -ceq 'inconclusive') {
    foreach ($City in $Manifest.performance_review.cities.PSObject.Properties) {
        if ($City.Value.measurement_status -ceq 'rejected') {
            Write-ProjectReleaseProgress -Status WARN -Stage "$($City.Name) performance" `
                -Outcome 'performance_budget_miss' -Message ('Frame p95 {0:F3} ms, budget {1:F3} ms. Continuing release.' -f
                    $City.Value.frame_p95_ms, $City.Value.frame_p95_budget_ms)
        }
    }
}
elseif ($Manifest.performance_review.status -ceq 'not_run') {
    Write-ProjectReleaseProgress -Status SKIP -Stage 'Development performance benchmark' -Outcome 'not_run'
}

if ($PreparedThisRun -and -not $SkipSigning) {
    Write-ProjectReleaseProgress -Status WAIT -Stage 'Release review'
    Write-Host "[CHECKPOINT] Unsigned release prepared and verified: $ResolvedReleaseDir" -ForegroundColor Yellow
    Write-Host "Review game\ and github\, then rerun:"
    Write-Host "  make release $ReleaseVersion"
    Complete-ProjectReleaseAttempt -Outcome 'review_pending'
    exit 0
}

if ($SkipSigning) {
    if ($Manifest.status -ne "pending_owner_approval") {
        throw "Unsigned rehearsal expected pending_owner_approval, found $($Manifest.status)."
    }
    Write-Host "[OK] Unsigned release prepared and verified: $ResolvedReleaseDir" -ForegroundColor Green
    Write-Host "[OK] Private-key access and signing were skipped." -ForegroundColor Green
    Complete-ProjectReleaseAttempt -Outcome 'unsigned_release_verified'
    exit 0
}

$OwnedFinalPublicSource = $null
$OwnedFinalPublicSourceParent = $null
$SigningStage = 'Local signing and verification'
$SigningClock = [Diagnostics.Stopwatch]::StartNew()
$SigningFailure = $null
Write-ProjectReleaseProgress -Status RUN -Stage $SigningStage
try {
    if ($Target -eq "All" -and $Manifest.status -eq "pending_owner_approval") {
        $ResolvedFinalPublicSource = if ([string]::IsNullOrWhiteSpace($FinalPublicSourceRoot)) {
            $FinalSourceParent = Join-Path $ProjectRoot "tmp\release\final-public-source"
            $FinalSource = Join-Path $FinalSourceParent $ReleaseTag
            $ResolvedFinal = [IO.Path]::GetFullPath($FinalSource)
            Assert-PathUnderRoot `
                -Path $ResolvedFinal `
                -Root $FinalSourceParent `
                -Description "Final public source checkout"
            $OwnedFinalPublicSource = $ResolvedFinal
            $OwnedFinalPublicSourceParent = $FinalSourceParent
            if (Test-Path -LiteralPath $ResolvedFinal) {
                Remove-Item -LiteralPath $ResolvedFinal -Recurse -Force
            }
            New-Item -ItemType Directory -Path $FinalSourceParent -Force | Out-Null
            & git -c core.longpaths=true clone --no-tags --depth 1 --branch $PublicBranch `
                $PublicRemoteUrl $ResolvedFinal
            if ($LASTEXITCODE -ne 0) {
                throw "Unable to resolve final public source branch $PublicBranch."
            }
            & git -C $ResolvedFinal config core.longpaths true
            if ($LASTEXITCODE -ne 0) {
                throw "Unable to persist long-path support in the final public source checkout."
            }
            $ResolvedFinal
        }
        else {
            Resolve-ProjectPath -Path $FinalPublicSourceRoot -DefaultPath ""
        }
        & $Python.Source (Join-Path $ScriptDir "finalize_release.py") `
            --release-dir $ResolvedGitHubDir `
            --final-public-source $ResolvedFinalPublicSource `
            --branch $PublicBranch
        if ($LASTEXITCODE -ne 0) {
            throw "Final public source binding failed."
        }
        $Manifest = Read-ReleaseManifest -Directory $ResolvedGitHubDir
    }
    if ($Manifest.status -eq "pending_owner_approval") {
        Invoke-PythonReleaseTool -Arguments @(
            "approve", "--release-dir", $ResolvedGitHubDir,
            "--approve-product-terms-and-rights",
            "--approval-scope", $RequestedApprovalScope
        )
        $Manifest = Read-ReleaseManifest -Directory $ResolvedGitHubDir
    }

    Invoke-PythonReleaseTool -Arguments @("verify", "--release-dir", $ResolvedGitHubDir, "--require-ready")
    if (-not $AllGameProjectionsSigned) {
        foreach ($GameProjection in $GameProjections) {
            $GameSignArguments = @{
                ReleaseDir = $GameProjection.Directory
                ApprovalDir = $ResolvedGitHubDir
                Projection = "Game"
            }
            if ($GameProjection.Platform) { $GameSignArguments.GamePlatform = $GameProjection.Platform }
            if ($GpgPath) { $GameSignArguments.GpgPath = $GpgPath }
            if ($GpgHome) { $GameSignArguments.GpgHome = $GpgHome }
            if ($SigningKeyFingerprint) { $GameSignArguments.SigningKeyFingerprint = $SigningKeyFingerprint }
            & (Join-Path $ScriptDir "sign_release.ps1") @GameSignArguments
            if (-not $?) {
                throw "Game projection signing failed: $($GameProjection.Platform)"
            }
        }
    }
    foreach ($GameProjection in $GameProjections) {
        $ProjectionVerifyArguments = $GameProjection.VerifyArguments
        & (Join-Path $ScriptDir "verify_release.ps1") @ProjectionVerifyArguments
        if (-not $?) {
            throw "Game projection verification failed: $($GameProjection.Platform)"
        }
    }

    if ($Target -eq "Game") {
        Remove-AutomaticReleaseInputs `
            -InputRoot $ResolvedInputRoot `
            -ProjectTmpRoot $ProjectTmpRoot `
            -UsesExplicitInputs $UsesExplicitInputs
        Write-Host "[OK] Signed game release is ready for distribution: $ResolvedGameDir" -ForegroundColor Green
        Write-Host "[OK] GitHub source validation, archive refresh, and signing were skipped." -ForegroundColor Green
        Write-ProjectReleaseProgress -Status PASS -Stage $SigningStage -Clock $SigningClock
        Complete-ProjectReleaseAttempt -Outcome 'game_signed'
        exit 0
    }

    $RefreshWork = Join-Path $ReleaseRoot ("work\{0}-signed-{1}" -f $ReleaseTag, [Guid]::NewGuid().ToString("N"))
    $ArchiveOutput = Join-Path $RefreshWork "windows-archive"
    $LinuxArchiveOutput = Join-Path $RefreshWork "linux-archive"
    $RefreshedGitHub = Join-Path $RefreshWork "github"
    $PreviousGitHub = Join-Path $ResolvedReleaseDir ("github-previous-" + [Guid]::NewGuid().ToString("N"))
    try {
        $WindowsGameDir = if ($UseMultiPlatformSchema) {
            Join-Path $ResolvedGameDir "windows-x86_64"
        }
        else {
            $ResolvedGameDir
        }
        & $Python.Source (Join-Path $ScriptDir "prepare_release.py") archive-game `
            --game-root $WindowsGameDir `
            --output-dir $ArchiveOutput `
            --release-version $ReleaseVersion
        if ($LASTEXITCODE -ne 0) {
            throw "Signed game archive preparation failed."
        }
        if ($UseMultiPlatformSchema) {
            $LinuxGameDir = Join-Path $ResolvedGameDir "linux-x86_64"
            $LinuxSource = $Manifest.player_sources.PSObject.Properties["linux-x86_64"].Value
            & $Python.Source (Join-Path $ScriptDir "release_platforms.py") archive-linux `
                --game-root $LinuxGameDir `
                --output-dir $LinuxArchiveOutput `
                --release-version $ReleaseVersion `
                --source-revision ([string]$LinuxSource.revision) `
                --source-state-sha256 ([string]$LinuxSource.source_state_sha256)
            if ($LASTEXITCODE -ne 0) {
                throw "Signed Linux game archive preparation failed."
            }
            & $Python.Source (Join-Path $ScriptDir "refresh_github_release_v4.py") `
                --source-github $ResolvedGitHubDir `
                --output-github $RefreshedGitHub `
                --windows-game-root $WindowsGameDir `
                --windows-archive-report (Join-Path $ArchiveOutput "player-archive.json") `
                --linux-game-root $LinuxGameDir `
                --linux-archive-report (Join-Path $LinuxArchiveOutput "linux-player-archive.json")
        }
        else {
            & $Python.Source (Join-Path $ScriptDir "refresh_github_release.py") `
                --source-github $ResolvedGitHubDir `
                --output-github $RefreshedGitHub `
                --game-root $ResolvedGameDir `
                --archive-report (Join-Path $ArchiveOutput "player-archive.json")
        }
        if ($LASTEXITCODE -ne 0) {
            throw "GitHub projection refresh failed."
        }
        Move-Item -LiteralPath $ResolvedGitHubDir -Destination $PreviousGitHub
        try {
            Move-Item -LiteralPath $RefreshedGitHub -Destination $ResolvedGitHubDir
        }
        catch {
            Move-Item -LiteralPath $PreviousGitHub -Destination $ResolvedGitHubDir
            throw
        }
        Remove-Item -LiteralPath $PreviousGitHub -Recurse -Force
    }
    finally {
        if (Test-Path -LiteralPath $RefreshWork) {
            Remove-Item -LiteralPath $RefreshWork -Recurse -Force
        }
    }

    $SignArguments = @{ ReleaseDir = $ResolvedGitHubDir }
    if ($GpgPath) { $SignArguments.GpgPath = $GpgPath }
    if ($GpgHome) { $SignArguments.GpgHome = $GpgHome }
    if ($SigningKeyFingerprint) { $SignArguments.SigningKeyFingerprint = $SigningKeyFingerprint }
    & (Join-Path $ScriptDir "sign_release.ps1") @SignArguments
    if (-not $?) {
        throw "Release signing failed."
    }
    & (Join-Path $ScriptDir "verify_release.ps1") @GitHubVerifyArguments
    if (-not $?) {
        throw "Consumer-side release verification failed."
    }
    foreach ($GameProjection in $GameProjections) {
        $ProjectionVerifyArguments = $GameProjection.VerifyArguments
        & (Join-Path $ScriptDir "verify_release.ps1") @ProjectionVerifyArguments
        if (-not $?) {
            throw "Game projection verification failed: $($GameProjection.Platform)"
        }
    }
}
catch {
    $SigningFailure = $_
    Write-ProjectReleaseProgress -Status FAIL -Stage $SigningStage -Clock $SigningClock `
        -ErrorMessage $_.Exception.Message
    throw
}
finally {
    try {
        if ($OwnedFinalPublicSource -and (Test-Path -LiteralPath $OwnedFinalPublicSource)) {
            Assert-PathUnderRoot `
                -Path $OwnedFinalPublicSource `
                -Root $OwnedFinalPublicSourceParent `
                -Description "Final public source checkout"
            Remove-Item -LiteralPath $OwnedFinalPublicSource -Recurse -Force
        }
    }
    catch {
        if (!$SigningFailure) {
            Write-ProjectReleaseProgress -Status FAIL -Stage $SigningStage -Clock $SigningClock `
                -ErrorMessage $_.Exception.Message
            throw
        }
        Write-ProjectReleaseProgress -Status FAIL -Stage 'Final public source cleanup' -ErrorMessage $_.Exception.Message
    }
}
Write-ProjectReleaseProgress -Status PASS -Stage $SigningStage -Clock $SigningClock

Remove-AutomaticReleaseInputs `
    -InputRoot $ResolvedInputRoot `
    -ProjectTmpRoot $ProjectTmpRoot `
    -UsesExplicitInputs $UsesExplicitInputs

Write-Host "[OK] Signed release is ready for upload: $ResolvedReleaseDir" -ForegroundColor Green
Write-Host "[OK] No remote write was performed." -ForegroundColor Green
Complete-ProjectReleaseAttempt -Outcome 'release_signed'
