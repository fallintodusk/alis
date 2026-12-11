# DefinitionActorSyncSubsystem

Editor subsystem that syncs placed actors when definitions are regenerated.

## SOLID Architecture (Dependency Inversion)

This subsystem is DECOUPLED from ProjectDefinitionGenerator via ProjectEditorCore:

```
ProjectEditorCore (shared abstractions)
+-- FDefinitionEvents::OnDefinitionRegenerated() delegate
         ^                    ^
         |                    |
ProjectDefinitionGenerator    ProjectPlacementEditor
(broadcasts)                  (subscribes via this subsystem)
```

**Why this matters:**
- Neither plugin depends on the other - both depend on the abstraction
- Independent development and testing of each plugin
- Generator doesn't know about actors; sync subsystem doesn't know about JSON parsing

## Separation of Concerns (SOLID)

| Component | Responsibility |
|-----------|---------------|
| ProjectDefinitionGenerator | JSON -> UObjectDefinition asset generation |
| DefinitionActorSyncSubsystem | ALL definition update logic (CanReapply + Reapply + Replace) |
| ProjectObjectActorFactory | Initial actor spawning from definitions |
| AInteractableActor | Pure runtime container (interaction dispatch, metadata only) |

**Actor is SOLID-compliant:** Has NO knowledge of definitions. Subsystem owns all definition logic.

## Update Flow

```
1. User edits JSON file
          |
          v
2. DefinitionGeneratorEditorSubsystem detects change, shows regenerate notification
          |
          v
3. User clicks "Regenerate" -> DefinitionGeneratorSubsystem regenerates asset
          |
          v
4. Generator broadcasts FDefinitionEvents::OnDefinitionRegenerated()
          |
          v
5. This subsystem receives event, finds matching actors, shows countdown
          |
          v
6. After countdown (or "Apply Now"), updates actors via Reapply or Replace
```

## Two-Tier Update Approach

### 1. Reapply (default) - `ReapplyDefinition()`

The host applies compatible definition changes to its existing components.
The editor countdown dispatches the host event inside an editor script execution
guard so a non-playing editor world can execute the reflected call.

**Preserves:**
- Actor references (other actors referencing this one)
- Sequencer bindings
- Attachments to other actors
- Folder assignments in World Outliner

**Used for:**
- Property changes (capability settings, etc.)
- Mesh transforms (position, rotation, scale within actor)
- Mesh asset swaps (different StaticMesh)

### 2. Replace (fallback) - `ReplaceActorFromDefinition()`

The factory spawns the replacement in the original level. The subsystem verifies
its transform and folder before retiring the original through the editor world.
A refused spawn leaves the placed actor intact. If the placement check or
retirement fails, the subsystem discards the provisional replacement.

**Preserves:**
- Transform (world position/rotation/scale)
- Actor label
- Folder assignment
- Editor selection on a successfully replaced actor

**Used for:**
- Structural changes: meshes added or removed
- Structural changes: capabilities added or removed

### Structure Detection - `CanReapplyDefinition()`

On-the-fly comparison of:
- Mesh IDs (via DefMeshId component tags)
- Capability types (via CDO PrimaryAssetId)

If structure matches, Reapply is safe. Otherwise, Replace.

## Key Properties

| Property | Location | Purpose |
|----------|----------|---------|
| `ObjectDefinitionId` | Actor | Links actor to source definition (metadata for subsystem lookup) |
| `DefinitionStructureHash` | Actor | Set by factory, reserved for future optimization |
| `DefMeshId` component tag | Mesh components | Links mesh to definition entry for reliable matching |

## Subsystem Methods

| Method | Purpose |
|--------|---------|
| `CanReapplyDefinition()` | Check if structure matches (mesh IDs + capability types) |
| `ReapplyDefinition()` | In-place update: mesh assets, transforms, capability properties |
| `ReplaceActorFromDefinition()` | Replace a structurally incompatible actor through its editor factory |

## Related Files

- [ProjectEditorCore/DefinitionEvents.h](../../ProjectEditorCore/Source/ProjectEditorCore/Public/DefinitionEvents.h) - Shared delegate
- [ProjectObjectActorFactory.h](../Source/ProjectPlacementEditor/Public/ProjectObjectActorFactory.h) - Sets tracking properties
- [AInteractableActor](../../../Resources/ProjectObject/Source/ProjectObject/Public/Template/Interactable/InteractableActor.h) - Pure runtime container (metadata only)

## See Also

- [ProjectObject README](../../../Resources/ProjectObject/README.md#definition-update-system-auto-update-when-json-changes)
