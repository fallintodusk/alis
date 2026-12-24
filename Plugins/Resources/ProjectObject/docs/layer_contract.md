# Layer Contract: Object Data Architecture

[Object definitions](../README.md#data-driven-objects) compose meshes,
runtime capabilities and data sections.

## Core Definitions

- **ObjectDefinition** is the only definition type.
- **Capabilities** attach behavior to the actor or a specific mesh.
- **Sections** = data for other systems.
- **Item** = ObjectDefinition with `sections.item`.
- **World pickup item** = Item + `Pickup` capability.

## Core Principle

```text
ObjectDefinition (JSON SOT)
  |
  +-- meshes[]           = visual representation
  |
  +-- capabilities[]     = runtime components
  |     - SkeletalAssembly (lifecycle)
  |     - MotionMatching (driver animation)
  |     - Pickup         (PickupTime, InitialQuantity)
  |     - Hinged         (OpenAngle, Speed, TargetMesh)
  |     - Lockable       (LockTag, DefaultLocked)
  |     - Sliding        (OpenOffset, Speed, TargetMesh)
  |
  +-- sections{}         = data for other systems (optional)
        - item           (identity + rules + behavior refs)
        - storage        (container data for world storage and loot places)
        - animation      (locomotionProfile, traversalProfile)
        - view           (defaultMode, cameraParent, relativeOffset, neckOffset)
        - quest          (future)
```

## Skeletal Assembly Extensions

[Mesh schema](../Data/Schemas/object.schema.json) fields on `FObjectMeshEntry`

| Field | Type | Default | Purpose |
|-------|------|---------|---------|
| `kind` | FName | auto-detect | Component type: `SkeletalMesh`, `StaticMesh`, `Groom` |
| `role` | FName | none | Semantic role: `DriverBody`, `WorldBody`, `LocalBody`, `Head`. |
| `visibility` | FName | default | `Hidden`, `OwnerOnly`, `SkipOwner` |

**Validation:** if any mesh has `role`/`visibility` but no `SkeletalAssembly` capability, validation fails.

[ObjectSpawnUtility](../Source/ProjectObject/Private/Spawning/ObjectSpawnUtility.cpp)
creates and attaches the meshes, processes the assembly provider first and
passes it the view configuration. Capabilities targeting a role-tagged mesh
are registered for [managed activation](../../../Systems/ProjectSkeletalAssembly/docs/architecture.md#assembly-component).
Actor-scoped adapters handle readiness themselves.

**Visibility-driven mesh setup** (only when visibility is explicitly set):
- `AlwaysTickPoseAndRefreshBones` on skeletal meshes
- `Hidden` suppresses rendering and shadow casting for the motion driver.
- `OwnerOnly` uses `FirstPerson`. The owner sees the presentation copy.
- `SkipOwner` on WorldBody and Head uses `WorldSpaceRepresentation` for
  external views, the scene shadow and reflections that use the world representation.
  Other SkipOwner meshes keep hidden shadows.
  Head alone implies no special visibility. Meshes without an explicit
  visibility policy retain engine defaults.
- New fixed SkipOwner WorldBody and OwnerOnly LocalBody meshes use a skeletal
  component with a pre-publication pose callback for the [gameplay adapter](../../../Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation).
- `NoCollision` profile (visual-only layers)

For a skeletal mesh populated at runtime, include the required `asset` key
with an empty string and set `kind` to `SkeletalMesh`. A role alone cannot
create the empty component.

### Network character presentation

The server replicates the definition host. Clients use its ID to build visual
components on the existing pawn. The [spawn service](../Source/ProjectObject/Private/Services/ObjectSpawnServiceImpl.cpp)
checks the definition and pawn class, requires an explicit View for this path
and rejects a second assembly. It reuses the spawn builder for meshes with
both role and visibility, SkeletalAssembly, MotionMatching, LocalFirstPerson
and [VisualBodyContact](../../../Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation).
WorldBody can receive a pose callback independently of owner presentation.
Triggers and gameplay capabilities stay on the original spawn path.

[Client preflight](../Source/ProjectObject/Private/Spawning/ObjectSpawnPresentation.cpp)
resolves explicit mesh, animation, material, binding and adapter dependencies
before changing the pawn. An unset skeletal asset with an explicit kind is a
runtime slot. Failure to load a configured path rejects the build. Only the
hidden driver can reuse the unpopulated `CharacterMesh0` that Character
Movement uses for network smoothing.

Start the [assembly lifecycle](../../../Systems/ProjectSkeletalAssembly/docs/architecture.md#assembly-component)
before the client adapters register. They can otherwise observe a premature
Ready state during BeginPlay. Require one coordinator and one view provider,
successful transitions and a final Ready state. On failure remove components
added by this attempt and restore the existing driver. Clearing the mesh
can leave its post-process instance alive in UE 5.9. After pending evaluation
finishes, uninitialize and release the instance installed by the attempt.
The [recovery test](../Source/ProjectObject/Private/Tests/ClientPresentationTest.cpp)
retries on the same pawn and checks that every layer exists exactly once.

The [presentation adapter](../../../Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation)
decides which pose runs locally. Check both players with
[TwoClients](../../../../docs/testing/character_parity.md#network-and-reflection-checks).

### Hero retargeting

The [Hero definition](../Content/Human/Hero/Hero.json) selects
`ABP_WorldBodyRetarget_Hero` for WorldBody. This child of the
[shared retarget graph](../../ProjectAnimation/README.md#world-body-retargeting)
binds the private `RTG_Hero` retargeter.

- Match each `IK_Hero` leg chain to the driver's thigh-to-ankle chain.
  Including the toe shifts the correspondence of joints during forward
  kinematics (FK) and changes the shin bend.
- Keep FK Chains active and Run IK Rig disabled. This profile has no
  preceding foot-goal transfer to drive a second solve. Running it can
  fold the rear knee below the ankle during crouch.

[Asset inspection](../../../../scripts/ue/editor/blueprint/tests/inspect_retarget_assets.py)
checks Hero and GrandPa bindings and applies the leg and operation checks
only to Hero. Use the [crouch and turn matrix](../../../../docs/testing/character_parity.md#crouch-and-turn-matrix)
to verify the resulting motion.

## What Makes Something an "Item"?

An **item** is an ObjectDefinition that has `sections.item`.

A **world pickup item** is an item that also has `Pickup` capability (can be picked up from world).
Give the visible pickup a queryable collision shape that the player's simple overlap can find.
For a static mesh using default collision complexity, author simple collision in the mesh.

**Items without Pickup capability:** Vendor rewards, quest rewards, crafting outputs - they exist in inventory but may never exist as world actors.

A **door** is an ObjectDefinition that:
- Has `Hinged` + `Lockable` capabilities
- No `item` section

**There is no separate ItemDefinition asset type.**

---

## Capabilities

The [shared registry](../../../Systems/ProjectSkeletalAssembly/docs/architecture.md#one-registry-model)
resolves component IDs. Examples include the [skeletal adapters](../../../Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#adapters)
and [object interactions](../../../Gameplay/ProjectObjectCapabilities/README.md).
Keep properties specific to the behavior each component implements.

| Capability | Properties | Purpose |
|------------|------------|---------|
| `Pickup` | PickupTime, InitialQuantity | Can be picked up |
| `LootContainer` | OneTimeUse, interaction mode label | Can be searched/opened as world storage |
| `Hinged` | OpenAngle, Speed, TargetMesh | Rotates on hinge |
| `Lockable` | LockTag, DefaultLocked | Can be locked/unlocked |
| `Sliding` | OpenOffset, Speed, TargetMesh | Slides open/closed |

Generation, spawn and reapply share the same validation rules.

- `FObjectCapabilityPropertyResolver` resolves reflected properties and imports values
- generation rejects unknown capabilities, unknown properties, and invalid values before saving
- spawn and definition reapply return failure for the same defects
- semicolon-delimited soft-object and soft-class arrays remain supported input
- `UpdateAssetBundleData()` derives cook references from data that already passed validation

**Violations:**
- DisplayName in Pickup (that's for UI, not world)
- Weight in Pickup (that's for inventory rules, not world)
- Effects in Pickup (that's for GAS, not world)
- GridSize/MaxWeight/AllowedTags in LootContainer properties (those belong in `sections.storage`)

---

## Sections (Data for Other Systems)

**Location:** `TMap<FName, FInstancedStruct> Sections` in [ObjectDefinition](../Source/ProjectObject/Public/Data/ObjectDefinition.h)

**Rule:** A section answers: "What data do other systems need about this object?"

### Item Section

**Purpose:** Data for inventory, UI, and GAS systems. Contains identity, rules, and behavior refs.

| Field | Type | Purpose |
|-------|------|---------|
| DisplayName | FText | Identity - UI display |
| Description | FText | Identity - tooltip |
| Icon | TSoftObjectPtr | Identity - inventory icon |
| Weight | float | Rules - encumbrance |
| Volume | float | Rules - container capacity |
| MaxStack | int32 | Rules - stacking |
| GridSize | FIntPoint | Rules - grid inventory |
| Tags | FGameplayTagContainer | Identity - categorization |
| bCanBeDropped | bool | Rules |
| bCanBeTraded | bool | Rules |
| bIsQuestItem | bool | Rules |
| Magnitudes | TMap<FGameplayTag, float> | Consumable - SetByCaller values |
| bConsumeOnUse | bool | Consumable - remove on use |
| GrantedAbilities | TArray<FSoftClassPath> | Equipment - C++ ability classes |
| GrantedEffects | TArray<FSoftObjectPath> | Equipment - GameplayEffect assets |
| EquipSlotTag | FGameplayTag | Equipment - slot tag |
| EquipAbilitySet | FSoftObjectPath | Equipment - generated AbilitySet (filled by generator) |

**Hard contract:** Section fields MUST NOT be world-interaction fields.

**The object doesn't "know" inventory tech.** It just contains optional data. Only inventory/GAS code interprets the item section.

### Storage Section

**Purpose:** Data for world storage, nearby loot containers, and persistent container state.

| Field | Type | Purpose |
|-------|------|---------|
| GridSize | FIntPoint | Rules - container footprint in cells |
| MaxWeight | float | Rules - per-container weight limit |
| MaxVolume | float | Rules - per-container volume limit |
| MaxCells | int32 | Rules - optional enabled-cell limit |
| AllowedTags | FGameplayTagContainer | Rules - item filter for specialized storage |
| bAllowRotation | bool | Rules - placement rotation support |
| bPersistent | bool | Persistence policy |
| ContainerSlotId | FName | Stable authored slot/key within object |
| SeedEntries | TArray<FStorageSeedEntry> | Exact authored contents (default) |
| LootProfileId | FPrimaryAssetId | Optional shared randomized fill profile |

**Hard contract:** Storage section fields MUST NOT be world-interaction fields.

The object still does not "know" inventory runtime internals. It only exposes optional
storage data. World-capability and inventory code interpret the section through stable
contracts.

---

## GAS Boundary: Compile-Time vs Runtime

```text
COMPILE-TIME (no GAS dependency)
================================
ProjectCore (tags, base types)
    |
    v
ProjectObject (ObjectDefinition, sections)
  - stores FSoftObjectPath, TMap<FGameplayTag, float>
  - NO #include of GameplayEffect.h
    |
    v
ProjectObjectCapabilities (Pickup, Hinged, Lockable)
  - interaction state
  - NO GAS references

================================
RUNTIME (GAS dependency)
================================
ProjectInventory / ProjectGAS
  - reads item section
  - loads FSoftObjectPath --> UGameplayEffect*
  - applies effects with SetByCaller magnitudes
```

---

## One Editor Panel

**Kill separate Items/Objects panels.** One "Definitions" browser with AssetRegistry tag filters:

| Filter | AssetRegistry Tag |
|--------|-------------------|
| All Objects | (no filter) |
| Pickups | `ALIS.Cap.Pickup = "true"` |
| World storage | `ALIS.Cap.LootContainer = "true"` or `ALIS.Section.Storage = "true"` |
| Items | `ALIS.Section.Item = "true"` OR `ALIS.ItemTag.*` |
| Doors | `ALIS.Cap.Hinged` OR `ALIS.Cap.Lockable` |
| Consumables | `ALIS.ItemTag.Item.Type.Consumable` |
| Equipment | `ALIS.ItemTag.Item.Type.Equipment` |

**No asset loading for filtering.** All filters read AssetRegistry tags only.

---

## JSON Structure

**Canonical form** (matches runtime `TMap<FName, FInstancedStruct> Sections`):

```json
{
  "id": "WaterBottle",
  "meshes": [
    {
      "id": "body",
      "asset": "/ProjectObject/HumanMade/Consumables/Drink/WaterBottle/SM_WaterBottle"
    }
  ],

  "capabilities": [
    {
      "type": "Pickup",
      "scope": ["actor"],
      "properties": {
        "InitialQuantity": "1",
        "PickupTime": "0.5"
      }
    }
  ],

  "sections": {
    "item": {
      "displayName": "Water Bottle",
      "description": "A bottle of water.",
      "icon": "/Game/UI/Icons/Items/T_WaterBottle",
      "weight": 0.5,
      "volume": 0.1,
      "maxStack": 5,
      "gridSize": "1,1",
      "tags": "Item.Type.Consumable,Item.Survival.Hydration",
      "canBeDropped": true,
      "canBeTraded": true,
      "isQuestItem": false,

      "magnitudes": {
        "SetByCaller.Hydration": -30.0
      },
      "consumeOnUse": true
    },
    "storage": {
      "gridSize": "3,3",
      "maxWeight": 12.0,
      "maxVolume": 18.0,
      "maxCells": 9,
      "allowRotation": true,
      "persistent": false,
      "containerSlotId": "Primary",
      "seedEntries": [],
      "lootProfileId": "LootProfileDefinition:Scavenge_SmallConsumables"
    }
  }
}
```

**Schema vs authoring:**
- every object JSON declares `$schema` as its first field
- `object.schema.json` validates **canonical form only** (`sections.item`)
- Generator accepts **sugar** (top-level `"item": {...}`) and maps it to `sections.item`

The JSON file is the authoring source. Generation produces the
`UObjectDefinition` asset consumed at runtime and included in the Shipping cook.
Runtime code does not read source JSON. View configuration, including
`neckOffset`, follows this same path.

---

## GAS Integration

### Consumables (magnitudes)

JSON specifies SetByCaller magnitudes. Runtime applies via `GE_GenericInstant`:

```json
"magnitudes": { "SetByCaller.Hydration": -30.0 },
"consumeOnUse": true
```

Runtime: `UProjectGASLibrary::ApplyMagnitudes(ASC, Magnitudes)`

### Equipment (abilities/effects)

JSON specifies C++ ability classes and effect assets. Generator emits AbilitySet:

```json
"grantedAbilities": ["/Script/ProjectCombat.GA_MeleeAttack"],
"grantedEffects": ["/Script/ProjectGAS.GE_MeleeStats"],
"equipSlotTag": "Item.EquipmentSlot.MainHand"
```

Runtime: `AbilitySet->GiveToAbilitySystem(ASC, &Handles)`

---

## Inventory Flow

Inventory stores **instances** (lightweight):
```cpp
struct FInventoryEntry
{
    FPrimaryAssetId ObjectId;  // "ObjectDefinition:WaterBottle"
    int32 Quantity;
    // Instance-specific data (durability, ammo, etc.)
};
```

Definition data (DisplayName, Weight, Effects) lives in `ObjectDefinition.Sections["Item"]`.

**Pickup flow:**
1. Player interacts with object that has Pickup capability
2. Pickup capability broadcasts `OnPickupAttempted`
3. Inventory system creates `FInventoryEntry` with ObjectId + Quantity
4. World actor destroyed

**Drop flow:**
1. Inventory system calls `ProjectObjectSpawn::SpawnFromDefinition(ObjectId)`
2. World actor spawned with Pickup capability
3. `FInventoryEntry` removed

---

## Deferred: Profile Layer

**Status:** Not implemented. Deferred until reuse appears.

**When to implement:** When N items share exact same behavior (effects + magnitudes). Currently each item has unique magnitudes (35 analyzed, 0 sharing).

---

## See Also

- [ProjectObjectCapabilities README](../../../Gameplay/ProjectObjectCapabilities/README.md) - Capability components
