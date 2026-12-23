# Unify object definition hosting

**Backlog.** Investigate how spawning, placement and saving can read and
write the same definition metadata through one interface. Keep one owner
per actor. A common interface can support different storage layouts.

## Preserve the default actor (L001)

The [object schema](../../../Plugins/Resources/ProjectObject/Data/Schemas/object.schema.json#L29-L31)
makes `spawnClass` optional. Of the 75 object definitions in the
[generated definitions manifest](../../../Plugins/Resources/ProjectObject/Data/Manifests/public_generated_definitions.json)
on 2026-12-21, 73 omit it. Only Hero and GrandPa specify a character class.
Keep the [spawn order](../../../Plugins/Resources/ProjectObject/Source/ProjectObject/Private/Spawning/ObjectSpawnUtility.cpp#L433-L466)
of caller override, definition class, then `AInteractableActor`. A door
should keep working without an explicit class even if editor shortcuts change.
Check rejected and unloadable classes separately from an omitted class.

## Investigate metadata access (L004)

[AProjectWorldActor](../../../Plugins/World/ProjectWorld/Source/ProjectWorld/Public/ProjectWorldActor.h#L37-L84)
already implements the host interface. The [host helpers](../../../Plugins/World/ProjectWorld/Source/ProjectWorld/Private/ObjectDefinitionHostHelpers.cpp#L49-L145)
access its fields directly and use interface calls for other actors or their
host components. This precedence protects [placement round trips](../../../Plugins/World/ProjectWorld/docs/architecture/structure.md#invariants).
No data loss has been demonstrated.

- [ ] Trace direct field access, Blueprint overrides, saved maps and World
  Partition actors. Include [pre-save handling](../../../Plugins/World/ProjectWorld/Source/ProjectWorld/Private/ProjectWorldActor.cpp#L32-L47)
  and [editor synchronization](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/DefinitionActorSyncSubsystem.cpp#L631-L656).
  Check which host wins when both actor and component implement the interface.
- [ ] First test interface access with existing serialized fields intact.
  Preserve the definition ID, asset path, structure hash and content hash.
  Keep component injection optional. Before adding components to every actor,
  measure component count, memory and spawn cost across streamed cells.
- [ ] Extend the [existing integration tests](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ObjectParentGeneralizationIntegrationTest.cpp)
  for default and explicit classes, host serialization and passive load.
  Verify placement, save/reload, content refresh, structural replacement,
  cook and packaged spawning. Confirm a refused placement leaves no duplicate.
- [ ] Remove the direct-field exception only after both host forms preserve
  the same results. If a difference remains, document the reproducer and
  keep the required behavior. Update the World invariant and code markers
  to reflect the verified contract.
