# Reconcile the file size check with the first-party baseline

Status: Backlog.

The [documented scan](../../../docs/agents/canonical.md#10-mega-file-baseline--file-size-guardrail)
omits Editor plugins and scripts covered by the [project rules](../../../AGENTS.md).
A 2026-12-21 tracked-file check found these additional files at or above
1,000 lines. Recount before editing.

| File | Lines | Responsibility to isolate |
|---|---:|---|
| [Cinematic subsystem](../../../Plugins/Editor/ProjectCinematic/Source/ProjectCinematicEditor/Private/ProjectCinematicSubsystem.cpp) | 1,335 | Separate sequence stamping, director binding and camera cuts from capture and recording. |
| [Inventory mutation](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent_Mutation.cpp) | 1,043 | Recount after the equipment extraction. Keep the behavioral tests with Inventory. |
| [Release preparation](../../../scripts/ue/package/prepare_release.py) | 1,070 | Isolate manifest construction and verification while preserving the release CLI and output. |

## Acceptance

- Make the documented scan cover first-party C++, headers, Python and
  PowerShell across the relevant roots, including Editor. Verify handling of
  spaces, test and vendor exclusions, and the 1,000-line boundary.
- Recheck responsibility boundaries with an architecture review. Verify
  sequence playback and capture, inventory behavior and release manifest
  validation through their owners. Avoid unrelated file moves.
- Compare the complete scan with the table. Reconcile stale counts and retired
  rows without silently raising the baseline. The December counts for the
  object browser (956), World realization service (996) and product route
  gate (970) no longer justify splits on size alone.
