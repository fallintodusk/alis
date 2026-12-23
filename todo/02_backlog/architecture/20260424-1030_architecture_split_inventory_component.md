# Separate equipment handling from inventory requests and storage

Status: backlog

## Current gap

The [component](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent.cpp)
still mixes equip and unequip operations with requests, queries and save/load
coordination (1,664 lines). The [mutation file](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent_Mutation.cpp)
also owns both equipment removal helpers (1,043 lines). Counts checked
2026-12-21. One equipment change can require edits in both files.

## First extraction

- Trace callers, then move the internal equip and unequip methods and the
  removal check and commit into `ProjectInventoryComponent_Equipment.cpp`.
  Keep the same component, reflected declarations and RPC entry points.
- Keep grant policy changes separate. Preserve the order of storage checks,
  world spawn, equipment removal and inventory notifications. Keep the
  [world-container authority](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Subsystems/ProjectWorldContainerAuthoritySubsystem.cpp)
  and client UI cache in their existing owners.
- Build the Editor and compare equip, unequip, successful drop, blocked drop
  and failed spawn before and after the move. Check item counts, granted
  storage, abilities and client updates. Recount each file. Evaluate further
  splits only where the remaining responsibilities justify them.

The active size guardrail and baseline live in
[canonical agent guidance](../../../docs/agents/canonical.md#10-mega-file-baseline--file-size-guardrail).
