#Requires -Version 5.1
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../../../..')).Path
Set-Location -LiteralPath $repo
$generator = Join-Path $repo 'scripts/ue/vfx/generate_ambient_passages.ps1'
. (Join-Path $repo 'scripts/ue/generated_content/generated_content_mutation_lock.ps1')
$owner = Join-Path $repo 'Plugins/Resources/ProjectVFX'
$manifest = Join-Path $owner 'Data/Manifests/accepted.passage-manifest.json'
$recipe = Join-Path $owner 'Data/Recipes/Ambient/FlyingBirds.json'
$package = Join-Path $owner 'Content/Generated/Ambient/DA_VisualBirds.uasset'
$fixtureRecipe = Join-Path $owner 'Data/Recipes/Ambient/PlainName.json'
$fixturePackage = Join-Path $owner 'Content/Generated/Ambient/DA_AuthorityFixture.uasset'
$scratch = Join-Path $repo "tmp/vfx/authority-test/$([guid]::NewGuid().ToString('N'))"

function Get-Identity([string]$Path) {
    (Get-FileHash -LiteralPath $Path).Hash
}

function Assert-Refused([scriptblock]$Action, [string]$Message) {
    try { & $Action }
    catch {
        if ($_.Exception.Message -notlike "*$Message*") { throw }
        return
    }
    throw "Expected refusal: $Message"
}

$lock = Enter-ProjectGeneratedContentMutationLock -ProjectRoot $repo -OwnerName 'ambient passage authority test' -RequireOwnership
$prior = Enable-ProjectGeneratedContentLockDelegation -Lock $lock
try {
    & $generator -Mode Validate
    if ((Test-Path -LiteralPath $fixtureRecipe) -or (Test-Path -LiteralPath $fixturePackage)) {
        throw 'The disposable passage identity is already in use.'
    }
    $null = New-Item -ItemType Directory -Path $scratch -Force
    $baselinePackage = Get-Identity $package
    Copy-Item -LiteralPath $manifest -Destination "$scratch/baseline.json"
    Copy-Item -LiteralPath $package -Destination "$scratch/baseline.uasset"
    try {
        $source = [IO.File]::ReadAllText($recipe).Replace('"VisualBirds"', '"AuthorityFixture"')
        $variant = $source.Replace('"count": 2,', '"count": 4,')
        if ($variant -ceq $source) { throw 'The fixture could not change bird count.' }
        [IO.File]::WriteAllText($fixtureRecipe, $variant)
        & $generator
        & $generator -Mode Validate
        $both = Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
        if ($both.records.Count -ne 2 -or (Get-Identity $package) -cne $baselinePackage) {
            throw 'Adding the second recipe changed the existing passage.'
        }
        $firstFixture = Get-Identity $fixturePackage

        [IO.File]::WriteAllText($fixtureRecipe, $source)
        Assert-Refused { & $generator -Mode Validate } 'Accepted ambient passage is missing or stale'
        if ((Get-Identity $fixturePackage) -cne $firstFixture) { throw 'Validate changed the stale fixture.' }
        & $generator
        if ((Get-Identity $fixturePackage) -ceq $firstFixture -or (Get-Identity $package) -cne $baselinePackage) {
            throw 'Regeneration did not isolate the changed recipe.'
        }
        $acceptedManifest = Get-Identity $manifest
        $acceptedFixture = Get-Identity $fixturePackage
        & $generator
        if ((Get-Identity $manifest) -cne $acceptedManifest -or (Get-Identity $fixturePackage) -cne $acceptedFixture) {
            throw 'Replay changed the accepted collection.'
        }

        $renamed = Join-Path (Split-Path $fixtureRecipe) 'RenamedFlight.json'
        if (Test-Path -LiteralPath $renamed) { throw 'Rename fixture already exists.' }
        [IO.File]::Move($fixtureRecipe, $renamed)
        try {
            Assert-Refused { & $generator -Mode Validate } 'manifest differs'
            & $generator
            & $generator -Mode Validate
            if ((Get-Identity $fixturePackage) -cne $acceptedFixture) { throw 'Source rename rewrote the package.' }
        }
        finally { [IO.File]::Move($renamed, $fixtureRecipe) }
        & $generator
        [IO.File]::Move($fixtureRecipe, "$scratch/retired.passage.json")
        Assert-Refused { & $generator } 'packages have no current recipe'
        Assert-Refused { & $generator -Mode Validate } 'packages have no current recipe'
        if ((Get-Identity $manifest) -cne $acceptedManifest -or (Get-Identity $fixturePackage) -cne $acceptedFixture) {
            throw 'Retirement refusal mutated accepted state.'
        }
        # The fixture was never placed or referenced.
        [IO.File]::Move($fixturePackage, "$scratch/retired.uasset")
        & $generator
        & $generator -Mode Validate
        if ((Get-Identity $manifest) -cne (Get-Identity "$scratch/baseline.json")) {
            throw 'Explicit retirement did not restore the accepted one-recipe collection.'
        }

        $source = $source.Replace('../../Schemas/', '../../../../Plugins/Resources/ProjectVFX/Data/Schemas/')
        $fraction = $source.Replace('"count": 2,', '"count": 2.00000001,')
        $invalid = Join-Path $scratch 'TinyFraction.passage.json'
        [IO.File]::WriteAllText($invalid, $fraction)
        Assert-Refused { & $generator -TestRecipe $invalid } 'generation refused'
        if ((Get-Identity $package) -cne $baselinePackage -or
            (Get-Identity $manifest) -cne (Get-Identity "$scratch/baseline.json")) {
            throw 'Invalid fixture changed accepted state.'
        }
    }
    finally {
        foreach ($file in @($fixtureRecipe, $fixturePackage)) {
            if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
        }
        if (!(Test-Path -LiteralPath $manifest) -or (Get-Identity $manifest) -cne (Get-Identity "$scratch/baseline.json")) {
            Copy-Item -LiteralPath "$scratch/baseline.json" -Destination $manifest -Force
        }
        if (!(Test-Path -LiteralPath $package) -or (Get-Identity $package) -cne $baselinePackage) {
            Copy-Item -LiteralPath "$scratch/baseline.uasset" -Destination $package -Force
        }
    }
    Write-Host 'Ambient passage production authority, locality, retirement and native count checks passed.'
}
finally {
    Disable-ProjectGeneratedContentLockDelegation -Prior $prior
    $lock.Dispose()
}
