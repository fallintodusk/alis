# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.

Describe 'World lifecycle test entrypoint' {
    BeforeAll {
        $world = Join-Path $TestDrive 'scripts/ue/world/test'
        $shared = Join-Path $TestDrive 'scripts/ue/generated_content/test'
        $material = Join-Path $TestDrive 'scripts/ue/material/test'
        New-Item -ItemType Directory -Force -Path "$world/integration", $shared, $material | Out-Null
        $runner = Join-Path $world 'run_all.ps1'
        Copy-Item (Join-Path $PSScriptRoot 'run_all.ps1') $runner
        $pass = 'Describe ''Fixture'' { It ''runs'' { Add-Content "$PSCommandPath.done" $PID } }'
        $files = @("$world/generated_fixture.Tests.ps1", "$shared/fixture.Tests.ps1",
            "$world/canonical_input.Tests.ps1", "$shared/canonical_outer_recovery.Tests.ps1",
            "$material/material_host_recovery.Tests.ps1", "$world/ordinary.Tests.ps1")
        Set-Content -LiteralPath $files -Value $pass
    }

    It 'rejects skipped coverage while still finishing the other owners' {
        Copy-Item (Join-Path $PSScriptRoot 'run_batch.ps1') $world
        Set-Content "$world/integration/skipped.Tests.ps1" "Describe 'Incomplete' { It 'skips' -Skip {} }"

        $output = & powershell.exe -NoProfile -File $runner 2>&1
        $LASTEXITCODE | Should -Not -Be 0
        ($output -join ' ') | Should -Match 'skipped.Tests.ps1'
        foreach ($file in $files) {
            $executions = @(Get-Content -LiteralPath "$file.done" -ErrorAction Stop)
            $executions.Count | Should -Be 1
        }
        $canonical = Get-Content "$world/canonical_input.Tests.ps1.done"
        $canonical | Should -Be (Get-Content "$shared/canonical_outer_recovery.Tests.ps1.done")
        $canonical | Should -Not -Be (Get-Content "$shared/fixture.Tests.ps1.done")
        $canonical | Should -Not -Be (Get-Content "$material/material_host_recovery.Tests.ps1.done")
    }

    It 'rejects an empty batch result even when the child exits successfully' {
        Set-Content "$world/run_batch.ps1" 'param($Batch) [IO.File]::WriteAllText("$Batch.passed", "")'
        $output = & powershell.exe -NoProfile -File $runner 2>&1
        $LASTEXITCODE | Should -Not -Be 0
        ($output -join ' ') | Should -Match 'Lifecycle batch failed'
    }
}
