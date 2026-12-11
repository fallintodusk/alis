#Requires -Version 5.1
[CmdletBinding()]
param(
    [ValidateSet('Regenerate', 'Validate')]
    [string]$Mode = 'Regenerate',
    [string]$TestRecipe = ''
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path
$configDir = Join-Path $repo 'scripts/config'
. "$configDir/Resolve-UEConfig.ps1"
. "$PSScriptRoot/../generated_content/generated_content_mutation_lock.ps1"
$config = Resolve-UEConfig -ConfigDir $configDir
$project = Join-Path $repo 'Alis.uproject'
$editor = Join-Path $config.UE_PATH 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$owner = Join-Path $repo 'Plugins/Resources/ProjectVFX'
$scratch = Join-Path $repo 'tmp/vfx'
$recipeRoot = Join-Path $owner 'Data/Recipes/Ambient'
$packageRoot = Join-Path $owner 'Content/Generated/Ambient'
$manifest = Join-Path $owner 'Data/Manifests/accepted.passage-manifest.json'
$manifestSchema = '../Schemas/ambient-passage-manifest.schema.json'
$utf8 = [Text.UTF8Encoding]::new($false)

if ($TestRecipe -and $Mode -eq 'Validate') {
    throw 'Validate checks the accepted compilation and takes no test recipe.'
}

function Get-TextDigest([string]$Value) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $hash = $sha.ComputeHash($utf8.GetBytes($Value.Replace("`r`n", "`n").Replace("`r", "`n")))
        return [BitConverter]::ToString($hash).Replace('-', '').ToLowerInvariant()
    }
    finally { $sha.Dispose() }
}

function Get-PackageDigest([string]$Path) {
    (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Build-Candidate([string]$RecipePath, [string]$AssetName, [string]$Run) {
    $candidate = Join-Path $Run "$AssetName.uasset"
    $log = Join-Path $Run "$AssetName.log"
    & $editor $project -run=ProjectVFXGeneratePassage -AllowCommandletRendering -NoSound -unattended -nop4 "-Recipe=$RecipePath" "-Output=$candidate" "-abslog=$log" *> "$log.console"
    if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $candidate)) {
        throw "Ambient passage generation refused. See $log"
    }
    return $candidate
}

function Get-AssetName([IO.FileInfo]$File) {
    $record = Get-Content -Raw -LiteralPath $File.FullName | ConvertFrom-Json
    $ref = $record.'$schema'
    if ($ref -isnot [string] -or !$ref -or [IO.Path]::IsPathRooted($ref) -or $ref.Contains(':')) {
        throw "Expected a relative passage schema in $File"
    }
    $declared = Get-Item -LiteralPath (Join-Path $File.DirectoryName $ref)
    $expected = Get-Item -LiteralPath (Join-Path $owner 'Data/Schemas/ambient-passage.schema.json')
    if ($declared.FullName -ne $expected.FullName -or $record.id -isnot [string] -or
        $record.id -cnotmatch '^[A-Za-z][A-Za-z0-9_]{0,47}\z') {
        throw "Invalid ambient passage schema or ID in $File"
    }
    return 'DA_' + $record.id
}

function Get-ProductionRecipes {
    $files = @(Get-ChildItem -LiteralPath $recipeRoot -Recurse -File -Filter '*.json' | Sort-Object Name)
    if (@($files | Where-Object DirectoryName -NE $recipeRoot).Count) {
        throw 'Ambient passage recipes must be direct children of the recipe directory.'
    }
    return $files
}

$lock = Enter-ProjectGeneratedContentMutationLock -ProjectRoot $repo -OwnerName 'ambient passage generation'
try {
    if ($TestRecipe) {
        $recipeFiles = @(Get-Item -LiteralPath $TestRecipe)
        if (!$recipeFiles[0].FullName.StartsWith("$scratch\", [StringComparison]::OrdinalIgnoreCase)) {
            throw 'Test recipes must be in project VFX scratch.'
        }
    }
    else {
        $recipeFiles = @(Get-ProductionRecipes)
        if (!$recipeFiles.Count) {
            throw 'An accepted ambient passage collection requires at least one recipe.'
        }
    }
    $names = @{}
    $ids = @{}
    foreach ($recipe in $recipeFiles) {
        $name = Get-AssetName $recipe
        $ids.Add($name, $recipe.Name)
        $names.Add($recipe.Name, $name)
    }
    if (!$TestRecipe) {
        if (Test-Path -LiteralPath $packageRoot) {
            $expectedNames = @($names.Values | ForEach-Object { $_ + '.uasset' })
            $retired = @(Get-ChildItem -LiteralPath $packageRoot -Recurse -File -Filter '*.uasset' |
                Where-Object { $_.DirectoryName -ne $packageRoot -or $_.Name -cnotin $expectedNames })
            if ($retired.Count) {
                throw "Ambient passage packages have no current recipe: $($retired.Name -join ', '). Restore the recipes or resolve references and remove the unused assets in Unreal."
            }
        }
    }
    $run = Join-Path $scratch "generation/$([guid]::NewGuid().ToString('N'))"
    if ($TestRecipe) {
        Assert-ProjectGeneratedContentNoProjectUnrealProcess -ProjectFile $project -Purpose 'Ambient passage fixture'
        $null = New-Item -ItemType Directory -Path $run -Force
        $name = $names[$recipeFiles[0].Name]
        Write-Host "Candidate: $(Build-Candidate $recipeFiles[0].FullName $name $run)"
        return
    }

    $compiler = & python -B "$PSScriptRoot/ambient_passage_identity.py" --repo-root $repo
    if ($LASTEXITCODE -ne 0 -or $compiler -cnotmatch '^[0-9a-f]{64}$') {
        throw 'Could not authenticate the ambient passage compiler inputs.'
    }
    $engineVersion = Join-Path $config.UE_PATH 'Engine/Build/Build.version'
    $engineBuild = Get-TextDigest ([IO.File]::ReadAllText($engineVersion))
    $prior = @{}
    if (Test-Path -LiteralPath $manifest) {
        $accepted = Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
        if ($accepted.schema_version -eq 2 -and $accepted.'$schema' -ceq $manifestSchema -and
            $accepted.compiler_sha256 -ceq $compiler -and $accepted.engine_build_sha256 -ceq $engineBuild) {
            foreach ($record in $accepted.records) { $prior.Add($record.output_object_path, $record) }
        }
    }
    if ($Mode -eq 'Validate' -and !$prior.Count) {
        throw 'Accepted ambient passage compiler or engine identity is stale or missing. Build the Editor and regenerate.'
    }
    $candidates = @()
    $records = @(foreach ($recipe in $recipeFiles) {
        $name = $names[$recipe.Name]
        $package = Join-Path $packageRoot "$name.uasset"
        $objectPath = "/ProjectVFX/Generated/Ambient/$name.$name"
        $digest = Get-TextDigest ([IO.File]::ReadAllText($recipe.FullName))
        $old = $prior[$objectPath]
        if ($old -and $old.recipe_source_sha256 -ceq $digest -and $old.output_object_path -ceq $objectPath -and
            (Test-Path -LiteralPath $package) -and $old.package_sha256 -ceq (Get-PackageDigest $package)) {
            $old.recipe_path = $recipe.Name
            $old
            continue
        }
        if ($Mode -eq 'Validate') {
            throw "Accepted ambient passage is missing or stale: $($recipe.Name). Regenerate the collection."
        }
        Assert-ProjectGeneratedContentNoProjectUnrealProcess -ProjectFile $project -Purpose 'Ambient passage generation'
        $null = New-Item -ItemType Directory -Path $run -Force
        $candidate = Build-Candidate $recipe.FullName $name $run
        $candidates += @{ Source = $candidate; Target = $package; Backup = "$candidate.prior" }
        [ordered]@{
            recipe_path = $recipe.Name
            recipe_source_sha256 = $digest
            output_object_path = $objectPath
            package_sha256 = Get-PackageDigest $candidate
        }
    })
    if ((@(Get-ProductionRecipes).Name -join '|') -cne ($recipeFiles.Name -join '|')) {
        throw 'Ambient passage recipe membership changed during generation.'
    }
    for ($i = 0; $i -lt $recipeFiles.Count; $i++) {
        if ((Get-TextDigest ([IO.File]::ReadAllText($recipeFiles[$i].FullName))) -cne $records[$i].recipe_source_sha256) {
            throw "Ambient passage recipe changed during generation: $($recipeFiles[$i].Name)"
        }
    }
    $recordSet = [ordered]@{
        '$schema' = $manifestSchema
        schema_version = 2
        compiler_sha256 = $compiler
        engine_build_sha256 = $engineBuild
        records = $records
    }
    $manifestText = ($recordSet | ConvertTo-Json -Depth 5).Replace("`r`n", "`n") + "`n"
    if (!$candidates.Count -and (Test-Path -LiteralPath $manifest) -and [IO.File]::ReadAllText($manifest) -ceq $manifestText) {
        Write-Host 'Ambient passages already current. Zero writes.'
        return
    }
    if ($Mode -eq 'Validate') {
        throw 'Accepted ambient passage manifest differs from the current collection. Regenerate the collection.'
    }
    Assert-ProjectGeneratedContentNoProjectUnrealProcess -ProjectFile $project -Purpose 'Ambient passage publication'
    $null = New-Item -ItemType Directory -Path $run, $packageRoot, (Split-Path -Parent $manifest) -Force
    $stagedManifest = Join-Path $run 'manifest.json'
    [IO.File]::WriteAllText($stagedManifest, $manifestText, $utf8)
    $installed = [Collections.Generic.List[object]]::new()
    try {
        foreach ($candidate in $candidates) {
            if (Test-Path -LiteralPath $candidate.Target) {
                [IO.File]::Replace($candidate.Source, $candidate.Target, $candidate.Backup)
            }
            else { [IO.File]::Move($candidate.Source, $candidate.Target) }
            $installed.Add($candidate)
        }
        if (Test-Path -LiteralPath $manifest) { [IO.File]::Replace($stagedManifest, $manifest, [NullString]::Value) }
        else { [IO.File]::Move($stagedManifest, $manifest) }
    }
    catch {
        for ($i = $installed.Count - 1; $i -ge 0; $i--) {
            $item = $installed[$i]
            if (Test-Path -LiteralPath $item.Backup) { [IO.File]::Replace($item.Backup, $item.Target, [NullString]::Value) }
            else { [IO.File]::Delete($item.Target) }
        }
        throw
    }
    Write-Host "Accepted $($records.Count) ambient passage recipes. Generated $($candidates.Count) packages."
}
finally { $lock.Dispose() }
