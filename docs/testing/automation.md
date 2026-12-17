# Unreal test automation

Use [iterate.ps1](../../scripts/ue/test/unit/iterate.ps1) for one exact test.
[Development policy](../agents/canonical.md#dev-loop-contract-dev-mode-default)
owns test selection and gate escalation.

## Plan the editor batch

Before the first Unreal-dependent step, check the owner's process requirements,
build, startup map and rendering mode. Agents must reuse one compatible
offscreen automation editor per checkout, even for one request. Leave it
running across batches and agent handoffs. Keep desktop focus with the operator.

| Work | Session choice |
|---|---|
| Tests, validation and generation exposed as Unreal automation | [The test runner](#exact-development-loop) verifies or starts the session under one lock. Reuse it across plugins. |
| Capture of existing editor state | Verify the rendered session and required viewport first. A new empty session cannot prove the requested state. |
| Live inspection or supervised generation requiring MCP | [Enable MCP on the same editor](../ue_engine/mcp_editor_control.md#agent-owned-startup-and-recovery) on demand. Reuse its verified endpoint and serialize calls. |
| Exclusive generation, cook, standalone game or independent reload | Group compatible inputs in the owner's wrapper. Preserve its locks and fresh-process evidence. [World realization](../../scripts/ue/world/README.md#canonical-realization-contract) owns its generation commands. |
| Offline checks | Run directly without starting Unreal. |

When the build is already verified, run
[`persistent_editor_start.ps1`](../../scripts/ue/test/unit/persistent_editor_start.ps1)
early to ensure readiness while doing independent read-only work. Repeating
start verifies and reuses a compatible session. Wait for success before
dispatch. Run requests sequentially and stop dispatch on failure.

Use [the stop script](../../scripts/ue/test/unit/persistent_editor_stop.ps1)
only for an explicit shutdown, recovery, incompatible launch settings,
rebuild or work requiring exclusive access. Confirm the session is free
first. Group the exclusive work, then resume reuse on the next compatible
request. Never replace a busy or unidentified editor.

For exclusive jobs, initialize once per compatible batch. Submit all affected
inputs in one supported invocation. For example, World Apply plans the layers
together. A stock `-run=` commandlet exits after its job. The editor console's
`RunCommandlet` is a debugging facility and cannot prove clean loading.
Keep cook and fresh inventory checks in their owner processes. Reuse accepted
outputs when [the required evidence is unchanged](world_pipeline_layers.md#changed-owner-selection).

New tools should use the existing session for compatible operations.
The plugin still owns its inputs, writes and acceptance checks. Running a
generation fixture in the editor does not authorize publishing its outputs.

### Operator working in VS Code

The operator owns the interactive editor. Never attach automation to it,
send desktop input, or close it to free a test slot. Check the launcher
selection through the [project configuration](../ue_engine/version_update.md)
before starting. A stale shell path can select a different engine in VS Code.

On Windows the persistent editor runs on a private desktop. This isolates
Live Coding windows while keeping rendering available for PIE. The runner
checks the desktop on reuse and refuses an unverified session. Never switch
to that desktop. The command watcher leaves MCP off unless explicitly requested.

- If the interactive editor is already open, a new persistent or cold test
  launch refuses. Continue offline checks. Wait for an exclusive slot when
  a fresh launch is required. Do not bypass the preflight.
- With the test session ready first, a separate editor can remain open
  during read-only tests on verified, unchanged binaries. Use
  `-CompileMode None` and the session's own log. VS Code's Development launch
  runs a build task first. If a rebuild is needed, finish the batch before
  launching. The runner refuses Live Coding while another editor is open.
  Never overlap shared builds, asset writes or generation against the same
  checkout. If the operator needs the MCP port, leave it free.
- If an input changes or ownership becomes uncertain, stop dispatch.
  Rebuild and recheck affected tests once the checkout is available.

## Exact development loop

```powershell
$unit = 'scripts/ue/test/unit'
$test = 'Project.World.Realization.Verify.BaselineRules'
& "$unit/iterate.ps1" -TestFilter $test
```

With no session, the default `Auto` mode [builds incrementally](../../scripts/ue/standalone/build.ps1),
starts the editor and waits for readiness. After the first successful check
on a verified build, reuse it for unchanged inputs across plugin boundaries.

```powershell
if ($LASTEXITCODE) { throw 'World check failed' }
foreach ($id in 'Project.Texture.Runtime.TwoNodeGeneration',
                'Project.Material.River.AuthenticatedNativeSample') {
    & "$unit/run_single.ps1" $id
    if ($LASTEXITCODE) { throw "Test failed: $id" }
}
```

- In a live session, `Auto` requires a successful synchronous Live Coding
  result. Use it for C++ function body changes only. `-CompileMode LiveCoding`
  requires a session. For headers, reflected types, registration, startup or
  dependency changes, stop, rebuild and start again.
- `-CompileMode None` and `run_single.ps1` use the binaries you already
  verified. A compile failure, warning about type changes or unconfirmed
  request blocks reuse. Stop the editor, rebuild, restart and rerun.
- Use `-NoRHI` consistently for startup and requests only after verifying that the
  exact test is independent of rendering. Compare with a rendered run first.
  This skips Unreal's interactive frame-rate wait. Keep rendering for UI,
  viewport, visual evidence and World acceptance. The runner refuses
  mismatched render modes or an incompatible explicit startup map.
- Use `-Force` on start to replace an owned session. A busy session,
  mismatched process identity or stale PID is a refusal. Stop handles a
  dead editor with valid session metadata. Inspect unidentified state
  before removing it. Never kill other editors by name.

## Acceptance gates

For an explicit set of compatible tests, pass an array from PowerShell.
Use verified binaries for this example.

```powershell
$unit = 'scripts/ue/test/unit'
$tests = 'BuildingMassing','Road','Vegetation','Water' |
    ForEach-Object { "Project.World.Realization.Verify.$_" }
& "$unit/iterate.ps1" -Mode Gate -ExactTests $tests -CompileMode None
if ($LASTEXITCODE) { throw 'World fixture gate failed' }
```

The runner validates unique test IDs against source before starting work.
It sends one native request, pays the rendered readiness wait once and
requires every selected ID to start and complete exactly once. Unreal
chooses the execution order. Use separate requests for ordered checks
or when the next operation depends on the previous result. Keep normal
development on a single exact test. Do not mix `-ExactTests` with tags,
`-TestFilter` or `-NoRHI`.

Use a prefix or tag only when the entire matching pool is intended.

```powershell
& "$unit/iterate.ps1" -Mode Gate -TestFilter "Project.Accepted.Prefix"
& "$unit/iterate.ps1" -Mode Gate -Tags "Fast"
```

Tag selection needs a rendered session and one token. The default pool
is `ProjectIntegrationTests`. Supply `-TestFilter` to narrow the pool.
Each dispatch sets or clears the engine's tag filter.

Stop the session before a cold gate. `ALIS_NO_PERSISTENT_EDITOR=1`, game
mode, custom launch or console arguments, caller-owned logs, required log
markers, the low-level `-ExpectedTestNames` parameter and test-exit-only requests require a
fresh process. The [World test layers](world_pipeline_layers.md#changed-owner-selection)
determine when that evidence is required.

For a cold run that needs only the editor's own automation worker,
`run_cpp_tests_safe.ps1 -LocalWorker` uses Unreal's `Automation Now`.
Unreal still waits for editor readiness. Leave the default discovery
delay in place when other workers must join.

## Evidence

The [session owner](../../scripts/ue/test/unit/persistent_editor_session.ps1)
serializes startup, compilation, tests, capture and shutdown. Only the
editor launched for that session accepts its commands. The log slice begins
after the new request ID. Exact warm tests use native `Automation Now` and
anchored selectors. The [shared census](../../scripts/ue/test/unit/test_census.ps1)
checks discovery, unique starts, completions, required markers and expected
paths. Warm results also require a matching terminal queue count.

- Session identity, pending request and `editor.log` live in
  `scripts/ue/artifacts/persistent/`. Stop rotates the log unless you use
  `-KeepLog`. A timeout leaves the session unavailable until stopped.
- The cold runner prints the full log path. Unreal logs and exported reports
  also live in `Saved/Logs/` and `Saved/Automation/Reports/` when produced.
- A zero exit requires matching evidence. The test census distinguishes
  assertion failure (1), invalid evidence (2) and editor failure (3).
  Iteration refuses a failed compile (5). Request timeout returns 124.
  Process containment failures also include the owner's diagnostic.
- Failed tests are never retried automatically. Use
  [rerun_failed.ps1](../../scripts/ue/test/unit/rerun_failed.ps1)
  with `-LogPath` for an explicit rerun of a completed rendered batch.
