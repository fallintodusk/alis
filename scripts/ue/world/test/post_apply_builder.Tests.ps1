# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.

BeforeAll {
    . (Join-Path $PSScriptRoot '..\execution_envelope.ps1')
    . (Join-Path $PSScriptRoot '..\generated_content_transaction.ps1')
    . (Join-Path $PSScriptRoot '..\generated_manifest.ps1')
    . (Join-Path $PSScriptRoot '..\realization_layer_operation.ps1')
}

Describe 'ProjectWorld commandlet rendering' {
    It 'limits shader job caching to the rendered twin comparison' {
        $twin = Get-ProjectWorldExecutionEnvelopeArguments -Rendering Required -TestTwinComparison
        $normal = Get-ProjectWorldExecutionEnvelopeArguments -Rendering Required
        $normal | Should -Not -Contain '-forceAllowShaderCompilerJobCache'
        $twin | Should -Be ($normal + '-forceAllowShaderCompilerJobCache')
        Assert-ProjectWorldExecutionEnvelope -Rendering Required -Arguments $twin
        { Get-ProjectWorldExecutionEnvelopeArguments -Rendering Disabled -TestTwinComparison } |
            Should -Throw '*requires rendering*'
    }
}

Describe 'ProjectWorld post-apply builder' {
    BeforeEach {
        $compile = Join-Path $TestDrive 'compile.json'
        Set-Content -LiteralPath $compile -Value 'admitted' -NoNewline
        $hash = Get-ProjectWorldFileSha256 -Path $compile
        $roots = [pscustomobject]@{
            MountRoot = '/ProjectWorldTestData/'
            ContentRoot = Join-Path $TestDrive 'Plugins/World/ProjectWorldTestData/Content'
        }
    }
    It 'runs a declared builder only for an accepted Apply result' {
        $meshResult = [pscustomobject]@{
            layer_inventories = @([pscustomobject]@{
                layer_id = 'terrain'
                generator_id = 'project_mesh_terrain'
                post_apply_builder = [pscustomobject]@{ inventory_commandlet = 'SomeInventory' }
            })
        }
        $nonMeshResult = [pscustomobject]@{
            layer_inventories = @([pscustomobject]@{
                layer_id = 'another_layer'
                generator_id = 'project_water_mesh'
                post_apply_builder = $null
            })
        }

        Test-ProjectWorldPostApplyBuildRequired -Mode apply -Result $meshResult |
            Should -BeTrue
        Test-ProjectWorldPostApplyBuildRequired -Mode validate -Result $meshResult |
            Should -BeFalse
        Test-ProjectWorldPostApplyBuildRequired -Mode delete -Result $meshResult |
            Should -BeFalse
        Test-ProjectWorldPostApplyBuildRequired -Mode apply -Result $nonMeshResult |
            Should -BeFalse
    }

    It 'uses the captured empty inventory and dispatches only the builder and final audit' {
        $projectRoot = Join-Path $TestDrive 'generic-builder'
        $roots.ContentRoot = Join-Path $projectRoot 'Plugins/World/ProjectWorldTestData/Content'
        $evidenceRoot = Join-Path $projectRoot 'tmp\world\builder-evidence'
        $relative = 'Plugins/World/ProjectWorldTestData/Content/__ExternalActors__/Generated/L_Probe/0/00/NEW.uasset'
        $artifactPath = Join-Path $projectRoot $relative.Replace('/', '\')
        New-Item -ItemType Directory -Path (Split-Path -Parent $artifactPath), $evidenceRoot -Force | Out-Null
        Set-Content -LiteralPath $artifactPath -Value 'generated' -NoNewline
        $fakeEditor = Join-Path $projectRoot 'fake-editor.ps1'
        $callLog = Join-Path $evidenceRoot 'calls.txt'
        $env:PROJECT_WORLD_TEST_BUILDER_CALLS = $callLog
        $env:PROJECT_WORLD_TEST_BUILDER_ARTIFACT = $relative
        $fakeSource = @'
param([Parameter(ValueFromRemainingArguments = $true)][string[]]$Arguments)
$global:LASTEXITCODE = 0
if ($Arguments -contains '-forceAllowShaderCompilerJobCache' -or
    @($Arguments | Where-Object { $_ -eq '-DisablePython' }).Count -ne 1) {
    throw 'Expected the native commandlet arguments for both builder and inventory.'
}
$commandlet = @($Arguments | Where-Object { $_ -like '-run=*' })[0]
Add-Content -LiteralPath $env:PROJECT_WORLD_TEST_BUILDER_CALLS -Value $commandlet
$resultArgument = @($Arguments | Where-Object { $_ -like '-Result=*' })
if ($resultArgument.Count -gt 0) {
    $resultPath = $resultArgument[0].Substring(8)
    $compile = @($Arguments | Where-Object { $_ -like '-CompileResult=*' })[0].Substring(15)
    $map = @($Arguments | Where-Object { $_ -like '-Map=*' })[0].Substring(5)
    $receipt = @{
        schema = 'probe-inventory:v1'
        compile_result_sha256 = (Get-FileHash -LiteralPath $compile).Hash.ToLowerInvariant()
        map = $map
        status = 'accepted'
        builder_artifacts = @(@{
            path = $env:PROJECT_WORLD_TEST_BUILDER_ARTIFACT
            kind = 'external_actor'
        })
    }
    $receipt | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $resultPath
}
'@
        Set-Content -LiteralPath $fakeEditor -Value $fakeSource
        $inventory = [pscustomobject]@{
            layer_id = 'probe'
            artifacts = @()
            post_apply_builder = [pscustomobject]@{
                prior_artifact_paths = @()
                inventory_commandlet = 'ProbeInventory'
                inventory_arguments = @('-AllowCommandletRendering')
                inventory_schema = 'probe-inventory:v1'
                builder_commandlet = 'ProbeBuilder'
                builder_arguments = @('-Builder=Probe')
            }
        }
        $result = [pscustomobject]@{ input_sha256 = $hash; layer_inventories = @($inventory) }
        $dispatch = {
            Invoke-ProjectWorldPostApplyBuilders -EditorCommand $fakeEditor `
                -ProjectFile 'Project.uproject' -ProjectRoot $projectRoot -WorldDataRoots $roots `
                -MapPackage '/ProjectWorldTestData/Generated/L_Probe' `
                -CompileResult $compile -CompileHash $hash -EvidenceDirectory $evidenceRoot -Result $result
        }
        try {
            & $dispatch
            @(Get-Content -LiteralPath $callLog) | Should -Be @('-run=ProbeBuilder', '-run=ProbeInventory')
            @($inventory.artifacts).Count | Should -Be 1
            $inventory.artifacts[0].path | Should -Be $relative
            $inventory.post_apply_builder.prior_artifact_paths = @($relative)
            $receipt = Join-Path $evidenceRoot 'probe-postbuild-inventory.json'
            $original = Get-ProjectWorldFileSha256 -Path $receipt

            Set-Content -LiteralPath $fakeEditor -Value '$global:LASTEXITCODE = 0'
            $dispatch | Should -Throw '*inventory failed*'
            Set-Content -LiteralPath $fakeEditor -Value ($fakeSource.Replace(
                '(Get-FileHash -LiteralPath $compile).Hash.ToLowerInvariant()', "('0' * 64)"))
            $dispatch | Should -Throw '*inventory is invalid*'
            $result.input_sha256 = '0' * 64
            $dispatch | Should -Throw '*admitted compile result*'
            $result.input_sha256 = $hash
            Set-Content -LiteralPath $fakeEditor -Value $fakeSource
            Set-Content -LiteralPath $compile -Value 'replaced'
            $dispatch | Should -Throw '*admitted compile result*'
            Get-ProjectWorldFileSha256 -Path $receipt | Should -Be $original
            $inventory.artifacts[0].path | Should -Be $relative
        }
        finally {
            Remove-Item Env:PROJECT_WORLD_TEST_BUILDER_CALLS -ErrorAction SilentlyContinue
            Remove-Item Env:PROJECT_WORLD_TEST_BUILDER_ARTIFACT -ErrorAction SilentlyContinue
        }
    }

    It 'rejects an unsafe declared argument before starting the editor' {
        $inventory = [pscustomobject]@{
            layer_id = 'probe'
            artifacts = @()
            post_apply_builder = [pscustomobject]@{
                inventory_commandlet = 'ProbeInventory'
                inventory_arguments = @('-Good', ';Remove-Item')
                inventory_schema = 'probe-inventory:v1'
                builder_commandlet = 'ProbeBuilder'
                builder_arguments = @('-Builder=Probe')
            }
        }
        $safe = [pscustomobject]@{
            layer_id = 'safe'
            artifacts = @()
            post_apply_builder = [pscustomobject]@{
                prior_artifact_paths = @()
                inventory_commandlet = 'ProbeInventory'
                inventory_arguments = @('-Good')
                inventory_schema = 'probe-inventory:v1'
                builder_commandlet = 'ProbeBuilder'
                builder_arguments = @('-Builder=Probe')
            }
        }
        $result = [pscustomobject]@{ input_sha256 = $hash; layer_inventories = @($safe, $inventory) }
        {
            Invoke-ProjectWorldPostApplyBuilders -EditorCommand 'missing-editor' `
                -ProjectFile 'Project.uproject' -ProjectRoot $TestDrive -WorldDataRoots $roots `
                -MapPackage '/ProjectWorldTestData/Generated/L_Probe' `
                -CompileResult $compile -CompileHash $hash -EvidenceDirectory $TestDrive -Result $result
        } | Should -Throw '*Unsafe post-apply builder argument*'
    }

    It 'rejects missing, duplicate, foreign or unowned prior packages before dispatch' {
        $path = 'Plugins/World/ProjectWorldTestData/Content/__ExternalActors__/Generated/L_Probe/0/00/OLD.uasset'
        $foreign = $path.Replace('L_Probe/', 'L_ProbeOther/')
        $builder = [pscustomobject]@{
            inventory_commandlet = 'ProbeInventory'
            inventory_arguments = @()
            inventory_schema = 'probe-inventory:v1'
            builder_commandlet = 'ProbeBuilder'
            builder_arguments = @()
        }
        $inventory = [pscustomobject]@{
            layer_id = 'probe'
            artifacts = @($path, $foreign | ForEach-Object { [pscustomobject]@{ path = $_; kind = 'external_actor' } })
            post_apply_builder = $builder
        }
        $result = [pscustomobject]@{ input_sha256 = $hash; layer_inventories = @($inventory) }
        $dispatch = {
            Invoke-ProjectWorldPostApplyBuilders -EditorCommand 'missing-editor' `
                -ProjectFile 'Project.uproject' -ProjectRoot $TestDrive -WorldDataRoots $roots `
                -MapPackage '/ProjectWorldTestData/Generated/L_Probe' `
                -CompileResult $compile -CompileHash $hash -EvidenceDirectory $TestDrive -Result $result
        }
        $dispatch | Should -Throw '*prior*'
        $builder | Add-Member NoteProperty prior_artifact_paths @($path, $path)
        $dispatch | Should -Throw '*prior*'
        $builder.prior_artifact_paths = @($foreign)
        $dispatch | Should -Throw '*prior*'
        $builder.prior_artifact_paths = @($path.Replace('OLD', 'UNKNOWN'))
        $dispatch | Should -Throw '*prior*'
    }

    It 'accepts a compiled section already present in the terrain inventory' {
        $projectRoot = Join-Path $TestDrive 'mesh-existing'
        $relative = 'Plugins/World/ProjectWorldTestData/Content/__ExternalActors__/Generated/Twin/0/00/SECTION.uasset'
        $artifact = Join-Path $projectRoot $relative.Replace('/', '\')
        New-Item -ItemType Directory -Path (Split-Path -Parent $artifact) -Force | Out-Null
        Set-Content -LiteralPath $artifact -Value 'compiled-section' -NoNewline
        $digest = Get-ProjectWorldFileSha256 -Path $artifact
        $inventory = @([pscustomobject]@{
            path = $relative
            kind = 'external_actor'
            digest_kind = 'sha256'
            digest = $digest
        })

        $merged = @(Merge-ProjectWorldPostApplyArtifacts `
            -LayerArtifacts $inventory `
            -BuilderArtifacts @([pscustomobject]@{ path = $relative; kind = 'external_actor' }) `
            -ProjectRoot $projectRoot)

        $merged.Count | Should -Be 1
        $merged[0].path | Should -Be $relative
        $merged[0].semantic_sha256 | Should -Be $digest
    }

    It 'still rejects duplicate section paths emitted by the audit' {
        $projectRoot = Join-Path $TestDrive 'mesh-duplicate'
        $relative = 'Plugins/World/ProjectWorldTestData/Content/__ExternalActors__/Generated/Twin/0/00/SECTION.uasset'
        $artifact = Join-Path $projectRoot $relative.Replace('/', '\')
        New-Item -ItemType Directory -Path (Split-Path -Parent $artifact) -Force | Out-Null
        Set-Content -LiteralPath $artifact -Value 'compiled-section' -NoNewline
        $sections = @(
            [pscustomobject]@{ path = $relative; kind = 'external_actor' },
            [pscustomobject]@{ path = $relative; kind = 'external_actor' }
        )

        {
            Merge-ProjectWorldPostApplyArtifacts `
                -LayerArtifacts @() -BuilderArtifacts $sections -ProjectRoot $projectRoot
        } | Should -Throw '*invalid or duplicate artifact*'
    }

    It 'replaces prior compiled sections but still rejects a missing authoring artifact' {
        $projectRoot = Join-Path $TestDrive 'mesh-replacement'
        $oldSection = 'Plugins/World/ProjectWorldTestData/Content/old-section.uasset'
        $newSection = 'Plugins/World/ProjectWorldTestData/Content/new-section.uasset'
        $authoring = 'Plugins/World/ProjectWorldTestData/Content/authoring.uasset'
        foreach ($relative in @($newSection, $authoring)) {
            $fullPath = Join-Path $projectRoot $relative.Replace('/', '\')
            New-Item -ItemType Directory -Path (Split-Path -Parent $fullPath) -Force | Out-Null
            Set-Content -LiteralPath $fullPath -Value $relative -NoNewline
        }
        $inventory = @($oldSection, $authoring) | ForEach-Object {
            [pscustomobject]@{ path = $_; kind = 'external_actor'; digest_kind = 'sha256'; digest = 'prior' }
        }
        $arguments = @{
            LayerArtifacts = $inventory
            PriorBuilderPaths = @($oldSection)
            BuilderArtifacts = @([pscustomobject]@{ path = $newSection; kind = 'external_actor' })
            ProjectRoot = $projectRoot
        }

        $merged = @(Merge-ProjectWorldPostApplyArtifacts @arguments)
        @($merged.path) | Should -Be @($authoring, $newSection)

        Remove-Item -LiteralPath (Join-Path $projectRoot $authoring.Replace('/', '\')) -Force
        { Merge-ProjectWorldPostApplyArtifacts @arguments } |
            Should -Throw '*removed a declared layer artifact*'
    }
}
