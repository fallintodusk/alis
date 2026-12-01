#Requires -Version 5.1
# License terms: see repository root LICENSE.

function Resolve-ProjectReleaseCheckPolicy {
    param([string]$Selection)

    $supported = [ordered]@{
        performance = @('run', 'reuse', 'off')
        reinstall = @('run', 'off')
        license = @('run', 'off')
        'public-build' = @('run', 'off')
        dependency = @('run', 'off')
        'map-load' = @('run', 'off')
        privacy = @('run')
    }
    $selected = @{}
    if ($Selection) {
        foreach ($entry in $Selection.Split(',')) {
            if ($entry -cnotmatch '^([a-z-]+)=(run|reuse|off)$') {
                throw "Invalid release check '$entry'. Use check=run, check=reuse, or check=off."
            }
            $name = $Matches[1]
            $mode = $Matches[2]
            if (!$supported.Contains($name) -or $mode -cnotin $supported[$name] -or $selected.ContainsKey($name)) {
                throw "Unsupported or repeated release check '$entry'."
            }
            $selected[$name] = $mode
        }
    }
    $disabledPublicChecks = @($selected.Keys | Where-Object { $_ -cne 'performance' -and $selected[$_] -ceq 'off' })
    if ('public-build' -cin $disabledPublicChecks -and
            ('dependency' -cnotin $disabledPublicChecks -or 'map-load' -cnotin $disabledPublicChecks)) {
        throw 'Dependency and map-load checks require the public build. Disable both to omit the build in diagnostics.'
    }
    $diagnostic = @($disabledPublicChecks | Where-Object { $_ -cin @('license', 'public-build', 'dependency', 'map-load') }).Count -gt 0
    if ($diagnostic -and $selected.ContainsKey('performance')) {
        throw 'Public input diagnostics do not run player validation. Omit the performance selector.'
    }
    [pscustomobject]@{
        Performance = if ($selected.ContainsKey('performance')) { $selected.performance } else { 'run' }
        PerformanceSpecified = $selected.ContainsKey('performance')
        DisabledPublicChecks = $disabledPublicChecks
        DiagnosticOnly = $diagnostic
    }
}
