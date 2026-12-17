BeforeAll {
    $gate = Join-Path $PSScriptRoot '../verify_gate_report.ps1'
    $selectors = 'StartsWith:First+StartsWith:Second'
}

Describe 'Unreal unit gate evidence' {
    It 'requires a fresh successful result for every selected root' {
        $report = Join-Path $TestDrive 'index.json'
        $first = @{ fullTestPath = 'First.One'; state = 'Success' }
        $second = @{ fullTestPath = 'Second.Two'; state = 'Success' }
        @{ tests = @($first) } | ConvertTo-Json | Set-Content $report
        { & $gate $report $selectors 1 } | Should -Throw '*Second.*'

        @{ tests = @($first, $second) } | ConvertTo-Json | Set-Content $report
        { & $gate $report $selectors 1 } | Should -Not -Throw
        { & $gate $report $selectors ([long]::MaxValue) } | Should -Throw '*fresh*'

        $second.state = 'Fail'
        @{ tests = @($first, $second) } | ConvertTo-Json | Set-Content $report
        { & $gate $report $selectors 1 } | Should -Throw '*Second.*'
    }
}
