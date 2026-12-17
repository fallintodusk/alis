# Copyright ALIS. All Rights Reserved.
# License terms: see repository root LICENSE.
#
# Dev Loop Contract enforcement surface (docs/agents/canonical.md section 7):
# exactly one full test name is accepted in dev mode; prefixes, wildcards,
# unions, and tag expressions are refused. Automation tests live BOTH in the
# shared Plugins/Test plugin and inside each owning plugin's own Tests
# directory, so recognition must cover both - otherwise plugin-owned exact
# IDs get pushed onto -Mode Gate, which ALSO unlocks broad filters and
# inverts the guardrail.

BeforeAll {
    . (Join-Path $PSScriptRoot '..\Test-FilterShape.ps1')
}

Describe 'Dev-loop exact filter recognition' {
    It 'accepts an exact test id owned by a plugin outside Plugins/Test' {
        $shape = Test-ExactFilter -Filter 'Project.World.Presentation.ProductRouteGroundPlacementPolicy'
        $shape.IsExact | Should -BeTrue
    }

    It 'accepts an exact test id under a test module Private/Unit folder' {
        $shape = Test-ExactFilter -Filter 'ProjectLoading.Unit.TravelURL.Provenance'
        $shape.IsExact | Should -BeTrue
    }

    It 'accepts an exact test id in the shared test plugin' {
        $shape = Test-ExactFilter -Filter 'ProjectIntegrationTests.UI.Framework.Inventory.CellDropTarget.BuilderWrapsEveryCell'
        $shape.IsExact | Should -BeTrue
    }

    It 'still refuses a prefix of a plugin-owned test id' {
        # Same leading segments as the accepted world test, but not a test.
        $shape = Test-ExactFilter -Filter 'Project.World.Presentation'
        $shape.IsExact | Should -BeFalse
    }

    It 'still refuses broad shapes' {
        foreach ($filter in @(
            'ProjectIntegrationTests.UI',
            'ProjectIntegrationTests.UI.*',
            'Project.World.Area.Test+Project.World.Area.Other',
            '^Project.World.Area.Test$',
            'Project.World.Realization.Runtime.RouteCollision;Project.World.Realization.Runtime.ProfileContract',
            'Group:World')) {
            (Test-ExactFilter -Filter $filter).IsExact | Should -BeFalse
        }
    }
}

Describe 'Test source traversal' {
    BeforeEach {
        $scratch = Join-Path (Get-TestRepoRoot) ('tmp/test/source/' + [guid]::NewGuid().ToString('N'))
        $testRoot = Join-Path $scratch 'Plugins/Fixture/Source/ExampleTests'
        New-Item -ItemType Directory -Force "$testRoot/Hidden", "$testRoot/Private/Tests" | Out-Null
        $script:TestSourceBlobCache = $null
        Mock Get-TestRepoRoot { $scratch }
    }

    It 'reads nested tests once and excludes hidden files, directories and reparse points' {
        Set-Content "$testRoot/Private/Tests/Test.cpp" 'visible'
        Set-Content "$testRoot/Hidden/Ignore.cpp" 'hidden'
        Set-Content "$testRoot/Ignore.h" 'hidden'
        (Get-Item "$testRoot/Hidden").Attributes = 'Hidden'
        (Get-Item "$testRoot/Ignore.h").Attributes = 'Hidden'
        (Get-TestSourceBlob).Trim() | Should -Be 'visible'
        ($script:ExcludedSourceAttributes -band [IO.FileAttributes]::ReparsePoint) | Should -Be ([IO.FileAttributes]::ReparsePoint)
    }

    It 'refuses a partial lookup when a test file cannot be read' {
        $file = [IO.File]::Open("$testRoot/Locked.cpp", 'CreateNew', 'Write', 'None')
        try { { Get-TestSourceBlob } | Should -Throw }
        finally { $file.Dispose() }
        $script:TestSourceBlobCache | Should -BeNullOrEmpty
    }
}
