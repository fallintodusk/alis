# Evaluate incremental game updates and launcher requirements

**Parked** pending evidence that players or release operators need a different
way to install or update ALIS.

The [player install flow](../../../docs/build/packaging_guide.md#player) lets
players extract a release and run `Alis.exe` directly. The
[external launcher handoff](../../../docs/loading/launcher_integration.md)
remains unimplemented.

## When to unpark

Move this task to `00_current/` when at least one condition below is met.
Link the evidence and describe who is affected. Audience size alone does
not qualify.

- Players repeatedly report failed installs, skipped updates or difficulty
  downloading the whole game again. Link the reports and affected releases.
- Frequent fixes force large repeat downloads. Compare the full download
  with the changed files across releases and record the time or bandwidth
  cost to players or the distributor.
- Incompatible client versions prevent players from joining servers. Record
  affected versions and failed joins attributable to the mismatch.
- A planned release requires independent downloads or updates for a territory
  or content pack. Identify what must update separately, such as Manhattan
  buildings while Kazan stays installed and unchanged.

## First decision after reopening

Compare the current release process with existing distribution tools against
the documented need. Consider a custom launcher only if a specific gap remains.

If a launcher is needed, identify its owner, agree on signed release and
installed file checks, and keep credentials out of command lines and logs.
Before replacing [Orchestrator delivery helpers](../../../Plugins/Boot/Orchestrator/docs/architecture/structure.md#risks-and-technical-debt),
use the real executable to verify first install, update, an unchanged install,
rejection of corrupt or incompatible builds, and recovery to a working version
after an interrupted update or failed activation.
