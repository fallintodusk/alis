# Verify and fix batch definition sync

**Backlog.** When a designer adds a lock to a door definition, a batch
resave should persist the lock on existing doors or report which placements
could not be updated. Verify the saved result before changing the editor.

## Evidence

- The [generator](../../../Plugins/Editor/ProjectDefinitionGenerator/Source/ProjectDefinitionGenerator/Private/DefinitionGeneratorSubsystem.cpp#L583-L631)
  includes mesh IDs, capability types and scopes in the structure hash.
  Changing a hinge angle leaves the structure intact. Adding or removing
  a lock changes it.
- The placement editor can replace incompatible actors during
  [interactive regeneration](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/DefinitionActorSyncSubsystem.cpp#L487-L525)
  and [passive loading](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/DefinitionActorSyncSubsystem.cpp#L649-L691).
  December's editor tests covered both paths. They did not establish what
  a batch resave writes to disk.
- [Actor PreSave](../../../Plugins/World/ProjectWorld/Source/ProjectWorld/Private/ProjectWorldActor.cpp#L23-L77)
  skips procedural saves and calls `ApplyDefinition` for eligible actors.
  [InteractableActor](../../../Plugins/Resources/ProjectObject/Source/ProjectObject/Private/Template/Interactable/InteractableActor.cpp#L194-L210)
  can reject a structural change. The save hook logs the refusal and returns.
  Whether a stale actor reaches disk through a supported save route is open.

## Reproduce and verify

- [ ] Create an isolated World Partition test map with a saved external
  actor modeled on the [hinged door](../../../Plugins/Resources/ProjectObject/Content/HumanMade/Building/Fenestration/Door/Scenario/Door_GrandPa.json#L16-L31).
  Start with a hinge only. Change `OpenAngle`, then add and remove
  `Lockable` in separate runs. Use an unchanged door as a control.
- [ ] Run `WorldPartitionResaveActorsBuilder` and manual save separately
  from the same starting state. Record which callbacks ran, whether an
  earlier update repaired the actor and which external packages were saved
  or retired. Inspect the saved actor before passive loading can repair it.
  Reopen in a fresh session and exercise the hinge and lock.
- [ ] Compare with interactive regeneration and passive loading. A property
  edit should update the existing actor. A structural edit should leave
  exactly one correctly configured actor with matching definition ID,
  hashes, level, transform, label and folder. Check references, editor
  undo/redo where supported and an unchanged second save. Make the test
  own its editor world and assert the intended path ran. The existing
  [passive test](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ObjectParentGeneralizationIntegrationTest.cpp#L1525-L1545)
  depends on the current editor world.

## If a save misses the change

- [ ] Keep replacement in the placement editor. Reuse its
  [replacement checks](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/DefinitionActorSyncSubsystem.cpp#L790-L855)
  where available. Resolve structural changes before selecting packages
  for each batch. Never replace an actor inside its own `PreSave`.
  In UE 5.9, `UnrealEd/Private/FileHelpers.cpp` uses an existing
  `FinalSaveList` around `PreSaveExternalActors`. The resave builder
  collects external packages separately. Verify each route includes the
  replacement and handles the original package.
- [ ] Extend the [factory failure test](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/DefinitionActorReplacementFailureTest.cpp#L11-L52)
  to cover batch failure. Preserve the original actor and saved package,
  leave no duplicate, identify the failed placement and report failure
  to the caller. Verify a corrected retry succeeds.

Update the [placement guide](../../../Plugins/Editor/ProjectPlacementEditor/README.md#definitionactorsyncsubsystem---actor-auto-update-system)
with the verified behavior for each route. If the original cases already
pass, retain the regression evidence and close without adding another save hook.
