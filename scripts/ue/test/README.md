# Unreal Test Scripts

## Development Entry Point

Run one exact test through the guarded iteration wrapper:

```powershell
.\scripts\ue\test\unit\iterate.ps1 -TestFilter "Project.Full.Exact.Test.Name"
```

`iterate.ps1` and the prebuilt `run_single.ps1` automatically
[start or reuse one offscreen editor](../../../docs/testing/automation.md#plan-the-editor-batch)
for compatible requests. Both reject broad filters in development.

## Gate Routes

| Boundary | Owner |
|---|---|
| Broad Unreal automation acceptance | `unit/iterate.ps1 -Mode Gate` |
| Editor boot smoke | `smoke/boot_test.bat` |
| Packaged boot smoke | `smoke/packaged_boot_test.ps1` |
| Cross-system boot | `integration/autonomous_boot_test.bat` |
| Definition discovery in a fresh commandlet | [Explicit discovery and rejection](integration/definition_commandlet.ps1) |
| Character evidence capture | `character/capture_parity.ps1` |
| Inventory evidence capture | [Inventory testing](inventory/README.md) |

Shared process and log helpers under `lib/` are not independent user entry
points. Test selection policy and evidence interpretation are owned by the
[testing documentation](../../../docs/testing/README.md).

The [shared process helper](lib/owned_test_process.ps1) and
[Windows Job adapter](lib/owned_test_process.cs) own suspended startup, descendant
containment, bounded completion and verified cleanup. The
[unit adapter](unit/owned_test_process.ps1) adds the cold-editor preflight;
[composed acceptance](lib/run_owned_process.ps1) reuses the same process owner.
Composed acceptance refuses normal root exit with live descendants, even if
forced cleanup succeeds. The native unit runner explicitly retains its established
worker-retirement policy: retire its own workers, verify the Job empty, retain
the root exit code, then require the exact test census and results. Retirement is
recorded; uncertain cleanup refuses in both policies.
The [real-process regressions](unit/test/ProcessCompletion.Tests.ps1) cover
deadlines, fast intermediate exit, retained output and cleanup failure.

Rendered automation uses `-RenderOffScreen`. Windows child applications can
still open their own windows. The [persistent editor](../../../docs/testing/automation.md#operator-working-in-vs-code)
isolates Live Coding on its private desktop. Standalone interactive play
keeps the normal desktop.
