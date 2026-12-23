# ProjectObject

Composed world objects for ALIS - characters, creatures, buildings, furniture, and interactive elements.

This README describes the code-side composition model. Some folder examples refer to the full project checkout; the public mirror excludes Unreal content payloads and other non-code assets.

## Purpose

- Owns concrete object definitions and composed actors
- Placeable C++ actors for world objects
- Composes capability components from ProjectObjectCapabilities
- Composes motion components from ProjectMotionSystem
- Thin wrappers - behavior lives in reusable components
- Definitions can combine meshes, triggers and capabilities. A trigger such
  as [GasCloud](Content/Environment/Hazard/GasCloud.json) needs no visual mesh.

## Actors vs Components (IMPORTANT)

[AInteractableActor](Source/ProjectObject/Public/Template/Interactable/InteractableActor.h)
dispatches interactions. The separate [ProjectOpenableTemplates](../../Gameplay/ProjectOpenableTemplates/README.md)
plugin owns the openable, hinged and sliding actor classes.

ProjectObject owns the definition of a concrete placeable object. Reusable
capabilities such as locks belong to ProjectObjectCapabilities. The system that
interprets the definition owns its execution and runtime lifecycle.

## Architecture

```
Plugins/Resources/ProjectObject/
|-- Data/
|   |-- Schemas/
|   `-- LootProfiles/                <- Loot profile sources
|-- Content/
|   |-- Human/
|   |-- Animal/
|   |-- HumanMade/
|   |   `-- Building/Fenestration/   <- Doors and windows
|   |-- Environment/
|   |-- LootProfiles/                <- Generated profiles
|   `-- Nature/
`-- Source/ProjectObject/
    |-- Public/Template/Interactable/InteractableActor.h
    `-- Private/Template/Interactable/InteractableActor.cpp
```

## Cross-Reference Consumers (check before renaming)

Object definition IDs, dialogue tree IDs, loot profile IDs, and audio preset IDs
are referenced across multiple plugins. Renaming any of these breaks downstream
consumers silently at runtime.

Consumers:
- **seedEntries objectId** -- loot containers and object defs reference object IDs
- **lootProfileId** -- object defs reference loot profile profileId
- **DialogueTreeAsset** -- object capabilities reference generated dialogue asset paths
- **AudioPresetAsset** -- object capabilities reference generated audio preset paths
- **Dialogue actions** -- Dialogue actions reference object IDs and other DLG trees
- **Dialogue conditions** -- Dialogue options reference object IDs for inventory checks
- **ProjectMind signal_tags** -- thought mappings reference dialogue tree/node IDs

The data validator checks inline schemas under this plugin's `Content` root
alongside plugin `Data` directories. Object definitions with a `Loot_` filename
participate in object ID and storage-reference checks.

Run both checks after changing a definition or its references.
```bash
python scripts/ue/check/data/validate_all.py
python scripts/ue/check/gameplay/projectmind/validate_data.py
```

Pre-commit hook (`.githooks/pre-commit`) runs these automatically when
relevant JSON files are staged.

## Content Categories

| Folder | Purpose | Examples |
|--------|---------|----------|
| `Human/` | Humanoid characters with skeletal meshes | Player, NPCs, zombies |
| `Animal/` | Animal creatures with skeletal meshes | Dogs, birds, mutants |
| `HumanMade/` | Manufactured and built objects | Furniture, doors, consumables |
| `Environment/` | Environmental objects and hazards | GasCloud, SniperZone |
| `LootProfiles/` | Generated loot profiles | Scavenge_SmallConsumables |
| `Nature/` | Natural world objects | Rocks, trees (non-animated) |

Concrete objects and characters reference assets from shared resource libraries:
- ProjectAnimation (skeletal templates, animations, blendspaces)
- ProjectMesh (static mesh parts)
- ProjectMaterial (materials)
- ProjectTexture (textures)
- [ProjectElement](../ProjectElement/README.md) (reusable surface elements)

They **compose** these universal assets into complete characters/objects.

### Design-specific resources

The concrete design owns its `ObjectId`, composition, and private assets. Keep a
private mesh, sound, effect, or animation close to the definition that uses it.
The design owns which finish each mesh slot uses and any design-specific
overrides. Keep a private atlas tied to the design's UV layout with its material
binding and matching geometry. A roof design that uses shared rough asphalt
references the published finish in its slot. All instances of the roof design
can share that binding. [Surface ownership](../../../docs/architecture/principles.md#surface-ownership)

Reference published shared assets from the corresponding [resource library](../README.md).
An authored crow creature or placeable ambient emitter belongs here as a concrete
definition. Its JSON selects shared calls from ProjectAudio and visual effects from
ProjectVFX when those resources fit the design. Territory data owns the placement.
A building design can similarly reference a standard frame from ProjectMesh and a
procedural brick family from ProjectMaterial. Apply the
[resource ownership rule](../../../docs/architecture/principles.md#resource-ownership)
when promoting private assets. Compilers and runtime systems keep their own
execution responsibilities.

## Dependency Flow

[ProjectObject](Source/ProjectObject/ProjectObject.Build.cs) uses ProjectCore,
ProjectWorld and ProjectObjectCapabilities. [ProjectInventory](../../Features/ProjectInventory/Source/ProjectInventory/ProjectInventory.Build.cs)
uses ProjectCore interfaces for item data and spawning.

## Door Actor

The [indoor door definition](Content/HumanMade/Building/Fenestration/Door/Indoor/Inner/Complex/ComplexDoor_Inner_1/ComplexDoor_Inner_Beige.json)
declares separate frame, door and glass meshes. The glass is parented to the
door. The `Hinged` capability targets the door mesh and sets `OpenAngle` to
-85 degrees. The frame stays fixed. Use the generated object definition in
[ProjectPlacementEditor](../../Editor/ProjectPlacementEditor/README.md).

### Interaction Flow (Single Selection)

When multiple capabilities are eligible for the same interaction, `AInteractableActor` selects exactly one capability.
Selection follows the same rule as focus/HUD label resolution.

```
Player presses E on "door" mesh
    |
    v
AInteractableActor::OnInteract
    |
    Select best capability:
      1) highest-priority mesh-scoped capability matching hit hierarchy
      2) else highest-priority actor-scoped capability
    |
    [100] LockableComponent::OnComponentInteract()
            -> executes once (no multi-trigger fan-out)
```

**Selection rules:**
- **Mesh-scoped**: highest-priority matching capability wins.
- **Actor-scope fallback**: if no mesh match, highest-priority actor-scoped capability wins.
- **No hit component**: highest-priority cached capability executes.

## Data-Driven Objects

[UObjectDefinition](Source/ProjectObject/Public/Data/ObjectDefinition.h) enables fully data-driven object creation from JSON.

**Pattern:** JSON describes complete object (meshes + capabilities + optional item data), factory builds dynamically on `spawnClass` (or falls back to [AInteractableActor](Source/ProjectObject/Public/Template/Interactable/InteractableActor.h)).

**Schema:** Every object JSON file declares `$schema` as its first field and
points to `Data/Schemas/object.schema.json` by a relative path.

Site-fitted buildings use the `building` section for floor and entrance intent.
Their mesh entries reference the shared kit. ProjectObject exposes the design by
its primary asset ID through the [building design provider](../../Foundation/ProjectCore/Source/ProjectCore/Public/Interfaces/ProjectBuildingDesignProvider.h).
Assembly uses the facade width and kit to decide whether that entrance fits the site. Direct object placement and reapplication require an
ordinary object definition.

See the [layer contract](docs/layer_contract.md) for mesh, capability and section ownership.

### Structure

| Property | Type | Description |
|----------|------|-------------|
| `ObjectId` | FName | Stable ID (decoupled from asset path) |
| `SpawnClass` | TSoftClassPtr | Optional parent actor class for spawn (`spawnClass` JSON field). Accepted input forms: `/Game/.../BP_Name` or `/Script/Module.ClassName` |
| `AttachToComponentTag` | FName | Optional default attach root tag for generated meshes |
| `ActorTags` | TArray<FName> | Optional actor tags applied to spawned actor instance (`actorTags` JSON field) |
| `Meshes` | TArray | Mesh ID + soft object ref + optional materials |
| `Capabilities` | TArray | Type + scope + properties |

**ID Resolution:** `ObjectId` is stable for gameplay/runtime references (survives folder moves). Folder path is for editor browsing only. Cross-plugin lookup via `AssetManager->GetPrimaryAssetObject()`.

### Mesh Entry Fields

For skeletal meshes, see [roles and visibility](docs/layer_contract.md#skeletal-assembly-extensions)
and [Hero retargeting](docs/layer_contract.md#hero-retargeting).

Common mesh fields

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `id` | string | [v] | Mesh identifier for capability scoping |
| `asset` | string | [v] | Mesh path. See [runtime-populated meshes](docs/layer_contract.md#skeletal-assembly-extensions) for the empty value. |
| `parent` | string | | Parent mesh ID for hierarchical attachment |
| `transform` | object | | Relative location/rotation/scale |
| `physics` | object | | Mass, damping, collision settings |
| `materials` | array | | Material overrides (index = slot) |

**Material Overrides:**
- Array index maps to material slot index (0 = slot 0, etc.)
- Supports short paths: `/ProjectObject/Materials/M_Wood`
- Auto-normalized to full soft paths: `/ProjectObject/Materials/M_Wood.M_Wood`
- Null entries use mesh default for that slot
- Empty array or omitted = use all mesh defaults

**Example:**
```json
{
  "id": "frame",
  "asset": "/ProjectObject/.../SM_DoorFrame",
  "materials": [
    "/ProjectObject/Materials/M_Oak",
    null,
    "/Game/Materials/M_Handle"
  ]
}
```

### Capabilities

[Capability validation](docs/layer_contract.md#capabilities) applies to both
actor and mesh scopes. Common interaction components include the following.

| ID | Component | Scope |
|----|-----------|-------|
| `Lockable` | [ULockableComponent](../../Gameplay/ProjectObjectCapabilities/Source/ProjectObjectCapabilities/Public/Access/LockableComponent.h) | actor |
| `Hinged` | [USpringRotatorComponent](../../Systems/ProjectMotionSystem/Source/ProjectMotionSystem/Public/Components/SpringRotatorComponent.h) | mesh |
| `Sliding` | [USpringSliderComponent](../../Systems/ProjectMotionSystem/Source/ProjectMotionSystem/Public/Components/SpringSliderComponent.h) | mesh |

### AssetRegistry Tags

`UObjectDefinition` exports capability tags to AssetRegistry for UI filtering without asset loads. See [GetAssetRegistryTags](Source/ProjectObject/Private/Data/ObjectDefinition.cpp).

**Tags exported:**

| Tag | Example Value | Purpose |
|-----|---------------|---------|
| `ALIS.Cap.<Name>` | `"true"` | Boolean per capability (Hinged, Lockable, Pickup, etc.) |
| `ALIS.Section.<Name>` | `"true"` | Boolean per section (Item, Storage, etc.) |
| `ALIS.ItemTag.<Tag>` | `"true"` | Boolean per item tag (e.g., `ALIS.ItemTag.Item.Type.Consumable`) |
| `DisplayName` | `"Water Bottle"` | Tooltip display (from Item section) |
| `Weight` | `"0.5"` | Tooltip display (from Item section) |

**Usage:** UI reads tags via `FAssetData::GetTagValue()` - no asset load required. Enables filtering thousands of objects instantly.

**Scope behavior:**
- `["actor"]` - single component on actor root
- `["panel"]` - component bound to that mesh via interaction target interface
- `["left", "right"]` - spawns component per mesh (same config)

### Placement

**Window > Project Placement > Objects** section:
- Double-click: opens asset editor
- Drag-drop to viewport: spawns actor

### Placement Guardrails (Fail Fast)

Spawn now fails fast instead of silently placing partially-invalid actors.

Error signatures to watch in Output Log:

- `ObjectSpawn: Failed to persist definition host state ...`
- `ObjectSpawn: Capability property apply failed ...`

Meaning:

- Host state error: actor was spawned but definition metadata did not round-trip correctly (`ObjectDefinitionId` and hashes).
- Capability apply error: one or more capability properties from JSON could not be applied (for example wrong property name, bad gameplay tag, unsupported value format).

Expected response:

1. Regenerate the definition from source JSON.
2. Fix the reported failing property in JSON or tag registration.
3. Re-place actor from Project Placement (do not keep partially-configured old instance).

**Architecture:** See [Asset identity](../../Foundation/ProjectCore/docs/architecture/asset_identity.md).

### Definition Update System (Auto-Update When JSON Changes)

When JSON definitions change, placed actors are automatically updated without manual intervention.

**See:** [Data Pipeline Architecture](../../../docs/data/README.md#data-pipeline-architecture) for complete sync/generation/propagation flow.

**Update behavior:**

**Two-tier approach:**

| Change Type | Action | What's Preserved |
|-------------|--------|------------------|
| Property value (OpenPosition, Stiffness...) | **Reapply** | Everything - references, sequencer, attachments |
| Mesh transform | **Reapply** | Everything |
| Mesh asset path | **Reapply** | Everything |
| Mesh material overrides | **Reapply** | Everything |
| Mesh added/removed | **Replace** | Transform, label, folder |
| Capability added/removed | **Replace** | Transform, label, folder |

**Implementation details:**
- `ObjectDefinitionId` on actor links it to source definition
- `DefinitionStructureHash` detects structural changes
- Mesh components tagged with `DefMeshId=<id>` for reliable matching
- Actor update flow is handled by ProjectPlacementEditor and the definition propagation pipeline described in [../../../docs/data/README.md](../../../docs/data/README.md)

**Logging:** Full cycle logging under `LogInteractableActor` and `LogDefinitionGeneratorEditor` categories

---

## Adding New Object Types (C++ Templates)

Follow the pattern:

1. Create header in `Public/Template/<Category>/`
2. Create implementation in `Private/Template/<Category>/`
3. Inherit from `AProjectWorldActor` (provides DataId GUID)
4. Compose capability components as needed
5. Register in [ProjectPlacementEditor](../../Editor/ProjectPlacementEditor/README.md)
6. Add interaction handling in appropriate Features plugin

## References

- [ProjectPlacementEditor](../../Editor/ProjectPlacementEditor/README.md) - Place Actors registration
- [ProjectMotionSystem](../../Systems/ProjectMotionSystem/README.md) - USpringRotatorComponent
- [ProjectObjectCapabilities](../../Gameplay/ProjectObjectCapabilities/README.md) - ULockableComponent
- [ProjectInventory](../../Features/ProjectInventory/README.md) - Interaction handling
- [ProjectWorld](../../World/ProjectWorld/README.md) - Base actor class
