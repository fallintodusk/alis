$script:ProjectTestQueuePattern = 'LogAutomationCommandLine: Display: \.\.\.Automation Test Queue Empty (?<Count>\d+) tests performed\.\r?\n'

function Get-ProjectTestResult {
    param([string]$LogContent, [int]$ExitCode = 0, [string[]]$ExpectedTestNames = @(),
          [string[]]$RequiredLogPatterns = @(), [switch]$Warm)

    # Parse discovery, start, and completion independently. A process exit code or
    # an empty automation queue is not evidence that the requested tests ran.
    $discoveryMatches = [regex]::Matches(
        $logContent,
        "Found\s+(?<Count>\d+)\s+automation tests based on")
    $discoveredCount = if ($discoveryMatches.Count -eq 1) {
        [int]$discoveryMatches[$discoveryMatches.Count - 1].Groups["Count"].Value
    } else {
        $null
    }

    $startedMatches = [regex]::Matches(
        $logContent,
        "Test Started\..*?Path=\{(?<Path>[^}]+)\}")
    $startedPaths = @($startedMatches | ForEach-Object { $_.Groups["Path"].Value })

    $completedMatches = [regex]::Matches(
        $logContent,
        "Test Completed\. Result=\{(?<Result>Success|Fail)\}.*?Path=\{(?<Path>[^}]+)\}")
    $completedPaths = @($completedMatches | ForEach-Object { $_.Groups["Path"].Value })

    $passedCount = @($completedMatches | Where-Object { $_.Groups["Result"].Value -eq "Success" }).Count
    $failedCount = @($completedMatches | Where-Object { $_.Groups["Result"].Value -eq "Fail" }).Count
    $totalCount = $passedCount + $failedCount
    $uniqueStartedPaths = @($startedPaths | Sort-Object -Unique)
    $uniqueCompletedPaths = @($completedPaths | Sort-Object -Unique)
    $duplicateStartedPaths = @($startedPaths | Group-Object | Where-Object { $_.Count -gt 1 } | ForEach-Object { $_.Name })
    $duplicateCompletedPaths = @($completedPaths | Group-Object | Where-Object { $_.Count -gt 1 } | ForEach-Object { $_.Name })

    $validationErrors = [System.Collections.Generic.List[string]]::new()

    if ($Warm) {
        $queues = [regex]::Matches($LogContent, $script:ProjectTestQueuePattern)
        if ($queues.Count -ne 1 -or [int]$queues[0].Groups['Count'].Value -ne $totalCount -or
            ($totalCount -gt 0 -and $queues[0].Index -lt $completedMatches[$totalCount - 1].Index)) {
            $validationErrors.Add('Incomplete or inconsistent automation queue.')
        }
        if ($startedPaths.Count -eq $totalCount -and $discoveryMatches.Count -eq 1) {
            for ($i = 0; $i -lt $totalCount; ++$i) {
                if ($startedMatches[$i].Index -lt $discoveryMatches[0].Index -or
                    $completedMatches[$i].Index -lt $startedMatches[$i].Index -or
                    $startedPaths[$i] -cne $completedPaths[$i]) {
                    $validationErrors.Add('Inconsistent editor test order.')
                    break
                }
            }
        }
    }

    if ($exitCode -ne 0) {
        $validationErrors.Add("Editor process exited with code $exitCode")
    }

    if ($null -eq $discoveredCount) {
        $validationErrors.Add("Expected exactly one automation discovery marker")
    } elseif ($discoveredCount -le 0) {
        $validationErrors.Add("Automation discovery matched zero tests")
    }

    if ($startedPaths.Count -eq 0) {
        $validationErrors.Add("No automation test start marker was found")
    }

    if ($totalCount -eq 0) {
        $validationErrors.Add("No automation test completion marker was found")
    }

    if ($startedPaths.Count -ne $totalCount) {
        $validationErrors.Add(
            "Started/completed count mismatch: started=$($startedPaths.Count), completed=$totalCount")
    }

    if ($null -ne $discoveredCount -and $discoveredCount -ne $startedPaths.Count) {
        $validationErrors.Add(
            "Discovered/started count mismatch: discovered=$discoveredCount, started=$($startedPaths.Count)")
    }

    if ($null -ne $discoveredCount -and $discoveredCount -ne $totalCount) {
        $validationErrors.Add(
            "Discovered/completed count mismatch: discovered=$discoveredCount, completed=$totalCount")
    }

    if ($duplicateStartedPaths.Count -gt 0) {
        $validationErrors.Add("Duplicate test start markers: $($duplicateStartedPaths -join ', ')")
    }

    if ($duplicateCompletedPaths.Count -gt 0) {
        $validationErrors.Add("Duplicate test completion markers: $($duplicateCompletedPaths -join ', ')")
    }

    $startedWithoutCompletion = @($uniqueStartedPaths | Where-Object { $uniqueCompletedPaths -cnotcontains $_ })
    $completedWithoutStart = @($uniqueCompletedPaths | Where-Object { $uniqueStartedPaths -cnotcontains $_ })
    if ($startedWithoutCompletion.Count -gt 0) {
        $validationErrors.Add("Started tests did not complete: $($startedWithoutCompletion -join ', ')")
    }
    if ($completedWithoutStart.Count -gt 0) {
        $validationErrors.Add("Completed tests had no start marker: $($completedWithoutStart -join ', ')")
    }

    $foundRequiredPatternCount = 0
    foreach ($pattern in $RequiredLogPatterns) {
        if (-not [regex]::IsMatch($logContent, $pattern)) {
            $validationErrors.Add("Required log pattern was not found: $pattern")
        } else {
            $foundRequiredPatternCount++
        }
    }

    $expectedNames = @($ExpectedTestNames | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
    if ($expectedNames.Count -gt 0) {
        $uniqueExpectedNames = @($expectedNames | Sort-Object -Unique)
        if ($uniqueExpectedNames.Count -ne $expectedNames.Count) {
            $validationErrors.Add("Expected test names contain duplicates")
        }

        if ($null -ne $discoveredCount -and $discoveredCount -ne $expectedNames.Count) {
            $validationErrors.Add(
                "Discovered test count mismatch: expected=$($expectedNames.Count), discovered=$discoveredCount")
        }

        $missingStarts = @($expectedNames | Where-Object { $startedPaths -cnotcontains $_ })
        $missingCompletions = @($expectedNames | Where-Object { $completedPaths -cnotcontains $_ })
        $unexpectedStarts = @($startedPaths | Where-Object { $expectedNames -cnotcontains $_ })
        $unexpectedCompletions = @($completedPaths | Where-Object { $expectedNames -cnotcontains $_ })

        if ($missingStarts.Count -gt 0) {
            $validationErrors.Add("Expected tests did not start: $($missingStarts -join ', ')")
        }
        if ($missingCompletions.Count -gt 0) {
            $validationErrors.Add("Expected tests did not complete: $($missingCompletions -join ', ')")
        }
        if ($unexpectedStarts.Count -gt 0) {
            $validationErrors.Add("Unexpected tests started: $($unexpectedStarts -join ', ')")
        }
        if ($unexpectedCompletions.Count -gt 0) {
            $validationErrors.Add("Unexpected tests completed: $($unexpectedCompletions -join ', ')")
        }
    }

    $invalidEvidence = $validationErrors.Count -gt 0
    if ($failedCount -gt 0) {
        $validationErrors.Add("$failedCount automation test(s) failed")
    }

    Write-Host ""
    Write-Host "  Discovered:   $(if ($null -eq $discoveredCount) { '(missing)' } else { $discoveredCount })" -ForegroundColor Gray
    Write-Host "  Started:      $($startedPaths.Count)" -ForegroundColor Gray
    Write-Host "  Completed:    $totalCount" -ForegroundColor Gray
    Write-Host "  Passed:       $passedCount" -ForegroundColor Green
    Write-Host "  Failed:       $failedCount" -ForegroundColor $(if ($failedCount -eq 0) { "Green" } else { "Red" })
    Write-Host "  Markers:      $foundRequiredPatternCount/$($RequiredLogPatterns.Count)" -ForegroundColor Gray
    Write-Host "  Duplicates:   starts=$($duplicateStartedPaths.Count), completions=$($duplicateCompletedPaths.Count)" -ForegroundColor Gray
    Write-Host ""

    # Show failures if any
    if ($validationErrors.Count -gt 0) {
        Write-Host "  Validation failures:" -ForegroundColor Red
        foreach ($validationError in $validationErrors) {
            Write-Host "    - $validationError" -ForegroundColor Red
        }

        if ($failedCount -gt 0) {
            Write-Host "  Failed test log lines:" -ForegroundColor Red
        }
        $logContent -split "`n" |
            Where-Object { $_ -match "LogAutomationController: Error:.*failed" } |
            ForEach-Object { Write-Host "    $_" -ForegroundColor Red }
        $exitCode = if ($exitCode -ne 0) { 3 } elseif ($invalidEvidence) { 2 } else { 1 }
    } else {
        Write-Host "  All tests passed!" -ForegroundColor Green
        $exitCode = 0
    }
    return $exitCode
}
