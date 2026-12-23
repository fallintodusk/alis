# Investigate object spawn dependency preloading and runtime stalls

Status: Parked. The 2026-12-21 source review found synchronous loads.
No current gameplay stall has been attributed to them.

When an object appears, the game thread may have to wait for a mesh or
material that is missing from memory. The same call can return immediately
if the asset is already loaded. Measure that difference before changing
when an actor becomes usable.

## When to resume

Resume if a player can reproduce a hitch during spawning, dropping or
equipping an item, a gameplay trace shows a loading wait over 50 ms, or a
new map or feature introduces a representative burst of dynamic NPC or
item spawns. Record the map, build, action and object count.

## What the current code does

- [ProjectLoading](../../../Plugins/Systems/ProjectLoading/Source/ProjectLoading/Private/Executors/PreloadCriticalAssetsPhaseExecutor.cpp#L59-L147)
  preloads selected assets asynchronously. [Automatic discovery](../../../Plugins/Systems/ProjectLoading/Source/ProjectLoading/Private/Experience/InitialExperienceLoader.cpp#L223-L242)
  runs when no critical IDs were supplied and [selects up to 20 assets](../../../Plugins/Systems/ProjectLoading/Source/ProjectLoading/Private/Experience/InitialExperienceLoader.cpp#L705-L730).
  Check which dependencies are still loaded when gameplay needs them.
- [Object definitions](../../../Plugins/Resources/ProjectObject/Source/ProjectObject/Private/Data/ObjectDefinition.cpp#L59-L147)
  list meshes, materials, animation classes, groom bindings and equipment
  ability sets in the `Default` bundle. The inventory cache requests
  [individual definitions](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Services/ObjectDefinitionCache.cpp#L118)
  and [warmup batches](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Services/ObjectDefinitionCache.cpp#L210)
  without naming that bundle. A loaded definition alone cannot establish
  whether its dependencies are ready.
- [Spawning by ID](../../../Plugins/Resources/ProjectObject/Source/ProjectObject/Private/Spawning/ObjectSpawnUtility.cpp#L1467-L1494)
  can load a missing definition synchronously. Construction also resolves
  [meshes and groom bindings](../../../Plugins/Resources/ProjectObject/Source/ProjectObject/Private/Spawning/ObjectSpawnUtility.cpp#L590-L639),
  [animation classes and materials](../../../Plugins/Resources/ProjectObject/Source/ProjectObject/Private/Spawning/ObjectSpawnUtility.cpp#L723-L824)
  and [trigger materials](../../../Plugins/Resources/ProjectObject/Source/ProjectObject/Private/Spawning/ObjectSpawnUtility.cpp#L1057).
  [GrandPa](../../../Plugins/Resources/ProjectObject/Content/Human/GrandPa/GrandPa.json#L29-L63)
  and [GasCloud](../../../Plugins/Resources/ProjectObject/Content/Environment/Hazard/GasCloud.json#L10-L15)
  illustrate these dependencies. Confirm the scenario actually spawns
  the object dynamically before attributing a stall to this code.
- [Equipping](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent.cpp#L1500-L1525)
  loads an ability set only when configured. The reviewed object JSON files
  declared no ability or effect grants. The identified definition reapply
  callers handle [editor synchronization](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/DefinitionActorSyncSubsystem.cpp#L886)
  and [editor saves](../../../Plugins/World/ProjectWorld/Source/ProjectWorld/Private/ProjectWorldActor.cpp#L22-L66).

## Investigation and acceptance

1. Trace the same action after a fresh launch and on repeat in a packaged
   build. Identify the blocking asset, game-thread wait and frame time.
   Separate [waiting for the arrival cell](../../../Plugins/Gameplay/ProjectSinglePlay/Source/ProjectSinglePlay/Private/SinglePlayerGameModeSpawn.cpp#L42-L69)
   from asset loading and actor construction.
2. If a missing dependency causes the stall, test preparing just the needed
   assets before spawn. Keep them loaded until construction completes.
   Compare the same trace with and without preloading, including peak memory,
   time to usable actor and any wait moved to an earlier frame.
3. Verify that cancellation, a destroyed owner or a failed load cannot leave
   a partial actor or complete a stale request. Preserve [item drop behavior](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent_Mutation.cpp#L276-L328)
   so a failed spawn leaves inventory and equipment unchanged. Add regression
   coverage for any confirmed defect. If the delay comes from another source,
   record that finding and leave spawn timing unchanged.
