#Requires -Version 5.1
# License terms: see repository root LICENSE.

$ErrorActionPreference = 'Stop'
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$PackageRoot = Split-Path -Parent $ScriptDir
. (Join-Path $PackageRoot 'public_world_projection.ps1')
. (Join-Path $PackageRoot 'isolated_source_workspace.ps1')
. (Join-Path $PackageRoot 'release_definition_assets.ps1')
. (Join-Path $PackageRoot 'release_progress.ps1')
$ProjectRoot = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PackageRoot))
. (Join-Path $ProjectRoot 'scripts\ue\world\generated_content_transaction.ps1')
$TestParent = Join-Path $ProjectRoot 'tmp\release\tests\public-world-projection'
$TestRoot = Join-Path $TestParent ([Guid]::NewGuid().ToString('N'))
$CleanupWorkParent = $null

function Test-PublicProjectionPythonHost {
    param([string]$Fixture)

    $files = @(
        'scripts/ue/world/generated_content_transaction.ps1'
        'scripts/ue/world/canonical_selection_transition.ps1'
        'tools/World/ExecutionEnvironment/resolve_python_host.ps1'
        'tools/World/ExecutionEnvironment/requirements.lock.txt'
    )
    $worldData = 'Plugins/World/ProjectWorldData/Data'
    foreach ($city in 'kazan_territory', 'manhattan_showcase') {
        $files += "$worldData/Profiles/Realization/${city}_v1.realization.json"
        $files += "$worldData/Profiles/Realization/${city}_public_v1.realization.json"
        $files += "$worldData/Runtime/${city}_public_512_1536_v1.json"
    }
    foreach ($file in $files) {
        $destination = Join-Path $Fixture $file
        New-Item -ItemType Directory -Path (Split-Path -Parent $destination) -Force | Out-Null
        Copy-Item -LiteralPath (Join-Path $ProjectRoot $file) -Destination $destination
    }
    $compiler = Join-Path $Fixture 'tools/World/CanonicalCompilation/bootstrap.py'
    $fakeBin = Join-Path $Fixture 'wrong-python'
    New-Item -ItemType Directory -Path (Split-Path -Parent $compiler), $fakeBin -Force | Out-Null
    @'
import json
import sys
from pathlib import Path

lock = Path(__file__).parents[1] / "ExecutionEnvironment/requirements.lock.txt"
version = next(line.split(":", 1)[1].strip() for line in lock.read_text().splitlines()
               if line.startswith("# python-version:"))
assert f"{sys.version_info.major}.{sys.version_info.minor}" == version
assert sys.flags.no_site and sys.argv[1:3] == ["materialize", "--profile"]
print(json.dumps({"status": "accepted", "result_path": Path(sys.argv[3]).name}))
'@ | Set-Content -LiteralPath $compiler -Encoding Ascii
    @'
param([string]$CompileResult, [string]$EvidencePath, [switch]$ActorPlacementOnly)
$root = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
if (Test-Path -LiteralPath (Join-Path $root 'tmp/fail-realization')) {
    [IO.File]::WriteAllText($EvidencePath, '{"status":"rejected","errors":[{"code":"fixture-failure","message":"Fixture render failed.","detail":"bounds mismatch"}]}')
    [IO.File]::WriteAllText([IO.Path]::ChangeExtension($EvidencePath, '.log'),
        "Fixture engine evidence`npassword=fixture-sensitive-value")
    exit 7
}
if (!$ActorPlacementOnly) {
    [IO.File]::WriteAllText($EvidencePath, '{"status":"accepted"}')
    Split-Path -Leaf $CompileResult
}
exit 0
'@ | Set-Content -LiteralPath (Join-Path $Fixture 'scripts/ue/world/realize_canonical_world.ps1') -Encoding Ascii
    '@echo off', 'echo Python 3.11.4', 'exit /b 7' |
        Set-Content -LiteralPath (Join-Path $fakeBin 'python.cmd') -Encoding Ascii

    $originalPath = $env:PATH
    try {
        $env:PATH = "$fakeBin;$originalPath"
        if ((Get-Command python).Source -cne (Join-Path $fakeBin 'python.cmd')) {
            throw 'The projection fixture did not put incompatible Python first on PATH.'
        }
        $results = @(Invoke-WithProjectWorldPublicProjection -ProjectRoot $Fixture `
            -WorkRoot (Join-Path $Fixture 'tmp/release/work/test') -Action { 'action reached' })
        if (($results -join '|') -cne
            'kazan_territory_v1.compile.json|manhattan_showcase_v1.compile.json|action reached') {
            throw "Unexpected projection output: $($results -join ', ')"
        }
        $ProjectReleaseProgressPath = New-ProjectReleaseJournal -ProjectRoot $Fixture -ReleaseTag 'v3.0.0'
        $map = Join-Path $Fixture 'Plugins/World/ProjectWorldData/Content/Generated/Territory/L_ProjectWorldKazanTerritory.umap'
        New-Item -ItemType Directory -Path (Split-Path -Parent $map) -Force | Out-Null
        [IO.File]::WriteAllText($map, 'private fixture map')
        New-Item -ItemType File -Path (Join-Path $Fixture 'tmp/fail-realization') | Out-Null
        $failure = $null
        try {
            Invoke-ProjectReleaseStage -Stage 'Public World projection' -Operation {
                Invoke-WithProjectWorldPublicProjection -ProjectRoot $Fixture `
                    -WorkRoot (Join-Path $Fixture 'tmp/release/work/test') -Action { throw 'Failed projection reached composition.' }
            }
        }
        catch { $failure = $_.Exception.Message }
        $events = @(Get-Content -LiteralPath $ProjectReleaseProgressPath | ForEach-Object { $_ | ConvertFrom-Json })
        $references = @($events | ForEach-Object diagnostics | Where-Object { $_ })
        $retained = ($references | ForEach-Object {
            Get-Content -LiteralPath (Join-Path (Split-Path -Parent $ProjectReleaseProgressPath) $_) -Raw
        }) -join "`n"
        $evidenceRoot = Join-Path $Fixture 'Saved/Validation/WorldRealization/public-release'
        if ($failure -notlike '*fixture-failure*' -or $events[-1].error -cne $failure -or
            $events[-1].status -ne 'FAIL' -or $retained -notlike '*Fixture engine evidence*' -or
            $retained -notlike '*bounds mismatch*' -or $retained -like '*fixture-sensitive-value*' -or
            @(Get-ChildItem -LiteralPath $evidenceRoot).Count -ne 0 -or
            [IO.File]::ReadAllText($map) -cne 'private fixture map') {
            throw 'Projection failure did not retain bounded, redacted evidence through rollback.'
        }
    }
    finally {
        $env:PATH = $originalPath
    }
}

try {
    New-Item -ItemType Directory -Path $TestRoot -Force | Out-Null
    Test-PublicProjectionPythonHost -Fixture (Join-Path $TestRoot 'python-host')
    $tokens = $null
    $parseErrors = $null
    $projectionAst = [System.Management.Automation.Language.Parser]::ParseFile(
        (Join-Path $PackageRoot 'public_world_projection.ps1'), [ref]$tokens, [ref]$parseErrors)
    if ($parseErrors.Count -ne 0) {
        throw 'Public World projection script did not parse.'
    }
    $transactionCalls = @($projectionAst.FindAll({
        param($node)
        $node -is [System.Management.Automation.Language.CommandAst] -and
            $node.GetCommandName() -in @('Get-ProjectWorldGeneratedPaths', 'Remove-ProjectWorldGeneratedPaths')
    }, $true))
    if ($transactionCalls.Count -ne 2) {
        throw "Expected two generated-content transaction calls in public projection; found $($transactionCalls.Count)."
    }
    foreach ($call in $transactionCalls) {
        $parameters = (Get-Command $call.GetCommandName()).Parameters
        foreach ($argument in @($call.CommandElements | Where-Object {
                    $_ -is [System.Management.Automation.Language.CommandParameterAst]
                })) {
            if (-not $parameters.ContainsKey($argument.ParameterName)) {
                throw "Public World projection passes unknown $($call.GetCommandName()) parameter: $($argument.ParameterName)"
            }
        }
    }
    $realizerCalls = @($projectionAst.FindAll({
        param($node)
        $node -is [System.Management.Automation.Language.CommandAst] -and
            $node.CommandElements.Count -gt 0 -and
            $node.CommandElements[0].Extent.Text -ceq '$realizer'
    }, $true))
    $fullRealizerCalls = @($realizerCalls | Where-Object {
        @($_.CommandElements | Where-Object { $_.Extent.Text -ceq '-ActorPlacementOnly' }).Count -eq 0
    })
    if ($realizerCalls.Count -ne 2 -or $fullRealizerCalls.Count -ne 1) {
        throw 'Expected one full public World realization and one actor-placement call.'
    }
    $realizerParameters = (Get-Command (Join-Path $ProjectRoot `
        'scripts\ue\world\realize_canonical_world.ps1')).Parameters
    foreach ($call in $realizerCalls) {
        foreach ($argument in @($call.CommandElements | Where-Object {
                    $_ -is [System.Management.Automation.Language.CommandParameterAst]
                })) {
            if (-not $realizerParameters.ContainsKey($argument.ParameterName)) {
                throw "Public World projection passes unknown realizer parameter: $($argument.ParameterName)"
            }
        }
    }
    $fullRealizerCall = $fullRealizerCalls[0]
    $runtimeArguments = @($fullRealizerCall.CommandElements | Where-Object {
            $_ -is [System.Management.Automation.Language.CommandParameterAst] -and
            $_.ParameterName -ceq 'RuntimeProfile'
        })
    if ($runtimeArguments.Count -ne 1 -or
        $fullRealizerCall.CommandElements[$fullRealizerCall.CommandElements.IndexOf($runtimeArguments[0]) + 1].Extent.Text -cne '$world.Runtime') {
        throw 'Public World realization does not pass the pinned runtime profile.'
    }
    $dataRoot = Join-Path $ProjectRoot 'Plugins\World\ProjectWorldData\Data'
    $publicRuntimeIds = [ordered]@{
        kazan_territory_public_v1 = 'kazan_territory_public_512_1536_v1'
        manhattan_showcase_public_v1 = 'manhattan_showcase_public_512_1536_v1'
    }
    foreach ($name in $publicRuntimeIds.Keys) {
        $profile = Get-Content -LiteralPath (Join-Path $dataRoot "Profiles\Realization\$name.realization.json") `
            -Raw | ConvertFrom-Json
        $runtimePath = Resolve-ProjectWorldPublicRuntimeProfile `
            -DataRoot $dataRoot -RealizationProfile $profile
        $runtime = Get-Content -LiteralPath $runtimePath -Raw | ConvertFrom-Json
        if ($runtime.environment_time.enabled -ne $true -or $runtime.environment_time.cosmetic_stars -eq $true) {
            throw "Public World must preserve the clock without depending on the cosmetic sky: $name."
        }
        $playerPath = Join-Path $dataRoot "Runtime\$($publicRuntimeIds[$name].Replace('_public_', '_')).json"
        $playerRuntime = Get-Content -LiteralPath $playerPath -Raw | ConvertFrom-Json
        $playerRuntime.profile_id = $runtime.profile_id
        $playerRuntime.environment_time.cosmetic_stars = $false
        if (($runtime | ConvertTo-Json -Depth 20 -Compress) -cne ($playerRuntime | ConvertTo-Json -Depth 20 -Compress)) {
            throw "Public World runtime profile differs from its player profile beyond identity and cosmetic sky: $name."
        }
        if (@($profile.layers | Where-Object { $_.layer_id -ceq 'vegetation' }).Count -ne 0) {
            throw "Reduced public World profile unexpectedly includes vegetation: $name."
        }
        if ([string]$profile.runtime_profile_id -cne $publicRuntimeIds[$name] -or
            $runtimePath -ceq '' -or
            [string]$runtime.profile_id -cne [string]$profile.runtime_profile_id) {
            throw "Public World runtime profile is absent or has the wrong identity: $name."
        }
    }
    $fixtureRuntime = Join-Path $TestRoot 'Runtime'
    New-Item -ItemType Directory -Path $fixtureRuntime -Force | Out-Null
    [IO.File]::WriteAllText((Join-Path $fixtureRuntime 'pinned.json'), '{"profile_id":"pinned"}')
    $pinnedPath = Resolve-ProjectWorldPublicRuntimeProfile -DataRoot $TestRoot `
        -RealizationProfile ([pscustomobject]@{ runtime_profile_id = 'pinned' })
    if ($pinnedPath -cne (Join-Path $fixtureRuntime 'pinned.json')) {
        throw 'Pinned public World runtime profile did not resolve.'
    }
    [IO.File]::WriteAllText((Join-Path $fixtureRuntime 'pinned.json'), '{"profile_id":"other"}')
    $mismatchRejected = $false
    try {
        Resolve-ProjectWorldPublicRuntimeProfile -DataRoot $TestRoot `
            -RealizationProfile ([pscustomobject]@{ runtime_profile_id = 'pinned' }) | Out-Null
    }
    catch {
        $mismatchRejected = $_.Exception.Message -like '*identity drift*'
    }
    if (-not $mismatchRejected) {
        throw 'Mismatched public World runtime profile was accepted.'
    }
    $rejectedReceipt = Join-Path $TestRoot 'rejected-realization.json'
    [IO.File]::WriteAllText($rejectedReceipt,
        '{"status":"rejected","errors":[{"code":"runtime-acceptance","message":"Structural budget failed.","detail":"generated_actor_count=5001"}]}')
    $failure = Get-ProjectWorldPublicRealizationFailure `
        -WorldName 'kazan' -ExitCode 5 -ReceiptPath $rejectedReceipt
    if ($failure -notlike '*runtime-acceptance*' -or
        $failure -notlike '*generated_actor_count=5001*') {
        throw 'Public World projection hid the realizer rejection detail.'
    }
    $file = Join-Path $TestRoot 'asset.uasset'
    [IO.File]::WriteAllBytes($file, [byte[]](1, 2, 3))
    $definitionAssets = @(Get-ProjectReleaseDefinitionAssets -Root $ProjectRoot)
    if (@($definitionAssets | Where-Object { $_.path -like 'Plugins/Resources/ProjectObject/*' }).Count -eq 0 -or
        @($definitionAssets | Where-Object { $_.path -like 'Plugins/Resources/ProjectExperienceData/*' }).Count -eq 0) {
        throw 'Developer release contract did not select both definition owners.'
    }
    Assert-ProjectReleaseDefinitionAssets -Root $ProjectRoot -Assets $definitionAssets
    $corruptDefinitionFailed = $false
    try {
        Assert-ProjectReleaseDefinitionAssets -Root $TestRoot -Assets @(
            [pscustomobject]@{ path = 'asset.uasset'; sha256 = ('0' * 64) })
    }
    catch {
        $corruptDefinitionFailed = $_.Exception.Message -like '*differs from its accepted manifest*'
    }
    if (-not $corruptDefinitionFailed) {
        throw 'A corrupted developer definition asset was accepted.'
    }
    $records = @([pscustomobject]@{ Source = $file })
    $before = Get-ProjectWorldProjectionDigest -Records $records
    [IO.File]::WriteAllBytes($file, [byte[]](1, 2, 4))
    $after = Get-ProjectWorldProjectionDigest -Records $records
    if ($before -ceq $after) {
        throw 'Projection restoration digest did not detect changed bytes.'
    }
    $resolved = Convert-ProjectWorldPackageRootToContentPath `
        -ContentRoot $TestRoot -PackageRoot '/ProjectWorldData/Generated/Territory/Water/'
    if (-not $resolved.EndsWith('Generated\Territory\Water')) {
        throw "Public package root resolved incorrectly: $resolved"
    }
    $rejected = $false
    try {
        Convert-ProjectWorldPackageRootToContentPath `
            -ContentRoot $TestRoot -PackageRoot '/Other/Generated/Territory/Water/' | Out-Null
    }
    catch {
        $rejected = $_.Exception.Message -like '*Unsupported public World artifact root*'
    }
    if (-not $rejected) {
        throw 'Foreign public World asset owner was not rejected.'
    }
    $inputSource = Get-Content -LiteralPath (Join-Path $PackageRoot 'prepare_release_inputs.ps1') -Raw
    $inputAst = [System.Management.Automation.Language.Parser]::ParseInput(
        $inputSource, [ref]$tokens, [ref]$parseErrors)
    $checked = $inputAst.Find({
        param($node)
        $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -and
            $node.Name -eq 'Invoke-Checked'
    }, $true)
    Set-Item Function:Invoke-Checked -Value $checked.Body.GetScriptBlock()
    $DisabledChecks = @()
    $checkedOutput = @(Invoke-Checked 'Fixture tool' {
        & $env:ComSpec /d /c 'exit 0'
        'fixture result'
    })
    if ($checkedOutput.Count -ne 1 -or $checkedOutput[0] -cne 'fixture result') {
        throw 'Timed preparation stage did not run its operation exactly once.'
    }
    $componentStage = $inputAst.Find({
        param($node)
        $node -is [System.Management.Automation.Language.CommandAst] -and
            $node.GetCommandName() -eq 'Invoke-Checked' -and
            $node.CommandElements[1].Value -eq 'Component-license manifest'
    }, $true)
    & {
        $PublicSource = Join-Path $TestRoot 'public-source'
        $generator = Join-Path $PublicSource 'scripts\ue\check\governance\generate_component_manifest.py'
        New-Item -ItemType Directory -Path (Split-Path -Parent $generator) -Force | Out-Null
        @('import sys', 'sys.exit("fixture license rejection")') |
            Set-Content -LiteralPath $generator -Encoding Ascii
        $ComponentReport = Join-Path $TestRoot 'component-manifest.json'
        $ReleaseTag = 'fixture'
        $ProjectReleaseProgressPath = Join-Path $TestRoot 'component-progress.jsonl'
        $failed = $false
        try {
            & ([scriptblock]::Create($componentStage.Extent.Text))
        }
        catch {
            if (!(Test-Path -LiteralPath $ProjectReleaseProgressPath -PathType Leaf)) { throw }
            $failed = $_.Exception.Message -like '*exit code 1. fixture license rejection*'
        }
        $event = Get-Content -LiteralPath $ProjectReleaseProgressPath -Tail 1 | ConvertFrom-Json
        if (!$failed -or $event.status -cne 'FAIL' -or $event.error -notlike '*fixture license rejection*') {
            throw 'The journal did not retain the component manifest failure detail.'
        }
        $DisabledChecks = @('license')
        Invoke-Checked 'Component-license manifest' -Check 'license' -Action { throw 'Disabled check ran.' }
        $event = Get-Content -LiteralPath $ProjectReleaseProgressPath -Tail 1 | ConvertFrom-Json
        if ($event.status -cne 'SKIP' -or $event.outcome -cne 'not_run') {
            throw 'The disabled check did not leave a skip receipt in the journal.'
        }
    }
    if ($inputSource -match 'Find-PublicAssetRoot' -or
        $inputSource -match 'Sort-Object\s+LastWriteTimeUtc') {
        throw 'Release inputs still discover a historical public World projection.'
    }
    if ($inputSource -notmatch 'Invoke-WithProjectWorldPublicProjection') {
        throw 'Release inputs do not use the current ProjectWorldData projection owner.'
    }
    $producerInputs = @(Get-ProjectWorldPublicProducerInputs -ProjectRoot $ProjectRoot)
    $vegetationDescriptor = Get-Content -LiteralPath (Join-Path $ProjectRoot `
        'Plugins\World\ProjectWorld\Data\Producers\project_vegetation_instances.json') -Raw |
        ConvertFrom-Json
    if (@($vegetationDescriptor.data_inputs | Where-Object { $_ -cnotin $producerInputs }).Count -gt 0 -or
        $inputSource -notmatch 'Get-ProjectWorldPublicProducerInputs' -or
        $inputSource -notmatch '(?s)\$RequiredReleaseAssets\s*=\s*@\(.*?\$ProducerInputs.*?\)' -or
        $inputSource -notmatch '-RequiredPaths\s+\$RequiredReleaseAssets') {
        throw 'Release inputs do not materialize World producer data inputs before projection.'
    }
    if ($inputSource -notmatch "(?s)\`$RequiredReleaseAssets\s*=\s*@\(.*?@\('Content', 'Plugins'\)" -or
        [regex]::Matches($inputSource, 'Initialize-ProjectIsolatedCommittedFiles').Count -ne 1) {
        throw 'Public projection must batch the mounted asset roots with the declared inputs.'
    }
    $assetMaterializationStep = $inputSource.IndexOf('Initialize-ProjectIsolatedCommittedFiles', [StringComparison]::Ordinal)
    $worldBuildStep = $inputSource.IndexOf('Isolated World projection Editor build', [StringComparison]::Ordinal)
    $projectionStep = $inputSource.IndexOf('Invoke-WithProjectWorldPublicProjection', [StringComparison]::Ordinal)
    if ($assetMaterializationStep -lt 0 -or $assetMaterializationStep -gt $worldBuildStep) {
        throw 'Release projection exposes Git LFS pointers to the Unreal asset registry.'
    }
    if ($worldBuildStep -lt 0 -or $worldBuildStep -gt $projectionStep) {
        throw 'Release projection runs before its isolated Editor modules are built.'
    }
    if ($inputSource -notmatch 'git\s+-c\s+core\.longpaths=true\s+-c\s+advice\.detachedHead=false\s+clone\s+--quiet') {
        throw 'Public clean checkout does not enable long paths and suppress expected clone progress and detached-tag advice.'
    }
    if ($inputSource -notmatch 'git\s+-C\s+\$CleanCheckout\s+config\s+core\.longpaths\s+true') {
        throw 'Public clean checkout does not persist Windows long-path support for consumer scripts.'
    }
    $mirrorSource = Get-Content -LiteralPath `
        (Join-Path $ProjectRoot 'scripts\git\mirror\mirror_to_github.sh') -Raw
    if ($mirrorSource -notmatch 'config core\.longpaths true') {
        throw 'Reviewed public source repositories do not persist Windows long-path support.'
    }
    if ($inputSource -notmatch 'Join-Path \$PrivateProjectRoot "tmp\\release\\c"' -or
        $inputSource -match '\$CleanCheckout\s*=\s*Join-Path \$WorkRoot') {
        throw 'Public clean checkout is not isolated under the short release-owned path.'
    }
    if ($inputSource -notmatch 'New-ProjectIsolatedCommittedWorkspace' -or
        $inputSource -notmatch '\$ProjectRoot\s*=\s*\[string\]\$IsolatedWorkspace.checkout_root') {
        throw 'Public projection is not bound to the exact committed checkout.'
    }
    if ($inputSource -notmatch '(?s)finally\s*\{.*Remove-Item\s+-LiteralPath\s+\$CleanCheckout\s+-Recurse\s+-Force' -or
        $inputSource -notmatch '(?s)finally\s*\{.*-not\s+\$InputsPromoted.*Remove-Item\s+-LiteralPath\s+\$WorkRoot\s+-Recurse\s+-Force') {
        throw 'Release input preparation does not clean ephemeral checkouts and failed work trees.'
    }
    $CleanupVersion = "9.8.$([DateTime]::UtcNow.Ticks)"
    $CleanupTag = "v$CleanupVersion"
    $CleanupWorkParent = Join-Path $ProjectRoot "tmp\release\work\$CleanupTag"
    $CleanupInputRoot = Join-Path $TestRoot 'failed-inputs'
    $MissingCommitFailed = $false
    try {
        & (Join-Path $PackageRoot 'prepare_release_inputs.ps1') `
            -ReleaseVersion $CleanupVersion -InputRoot $CleanupInputRoot *> $null
    }
    catch {
        $MissingCommitFailed = $_.Exception.Message -like '*exact 40-digit SourceCommit*'
    }
    if (-not $MissingCommitFailed -or (Test-Path -LiteralPath $CleanupInputRoot) -or
        (Test-Path -LiteralPath $CleanupWorkParent)) {
        throw 'Missing SourceCommit did not refuse before release input mutation.'
    }
    $PreparationFailed = $false
    try {
        & (Join-Path $PackageRoot 'prepare_release_inputs.ps1') `
            -ReleaseVersion $CleanupVersion `
            -InputRoot $CleanupInputRoot `
            -PublicAssetRoot $TestRoot *> $null
    }
    catch {
        $PreparationFailed = $true
    }
    if (-not $PreparationFailed) {
        throw 'Invalid release inputs unexpectedly passed preparation.'
    }
    if (Test-Path -LiteralPath $CleanupWorkParent) {
        throw 'Failed release input preparation left its work tree behind.'
    }
    $ProjectReleaseProgressPath = New-ProjectReleaseJournal -ProjectRoot $TestRoot -ReleaseTag 'v3.0.0'
    $placementPaths = foreach ($city in 'kazan', 'manhattan') {
        $source = Join-Path $TestRoot "placement/$city/placement.json"
        New-Item -ItemType Directory -Path (Split-Path -Parent $source) -Force | Out-Null
        [IO.File]::WriteAllText($source, "$city placement evidence")
        $source
    }
    $placementReferences = @(Save-ProjectReleaseDiagnostics -Paths $placementPaths)
    if (@($placementReferences | Select-Object -Unique).Count -ne 2) {
        throw 'Same-named city diagnostics collided in the attempt journal.'
    }
    $placementExcerpts = @($placementReferences | ForEach-Object {
        Get-Content -LiteralPath (Join-Path (Split-Path -Parent $ProjectReleaseProgressPath) $_) -Raw
    })
    if (($placementExcerpts -join '|') -cne 'kazan placement evidence|manhattan placement evidence') {
        throw 'The journal did not preserve the separate city diagnostic contents.'
    }
    Write-Host '[OK] Public World release projection is current-owner-bound and drift-sensitive.'
}
finally {
    if ($CleanupWorkParent -and (Test-Path -LiteralPath $CleanupWorkParent)) {
        Remove-Item -LiteralPath $CleanupWorkParent -Recurse -Force
    }
    if (Test-Path -LiteralPath $TestRoot) {
        Remove-Item -LiteralPath $TestRoot -Recurse -Force
    }
}
