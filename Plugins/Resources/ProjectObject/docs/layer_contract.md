# Layer Contract: Object Data Architecture

One definition system. Capabilities for world interactions. Sections for other systems.

## Core Definitions

- **ObjectDefinition** is the only definition type.
- **Capabilities** = world interactions only.
- **Sections** = data for other systems.
- **Item** = ObjectDefinition with `sections.item`.
- **World pickup item** = Item + `Pickup` capability.

## Core Principle

```text
ObjectDefinition (JSON SOT)
  |
  +-- meshes[]           = visual representation
  |
  +-- capabilities[]     = world interactions only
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

Optional fields on `FObjectMeshEntry` for skeletal assembly:

| Field | Type | Default | Purpose |
|-------|------|---------|---------|
| `kind` | FName | auto-detect | Component type: `SkeletalMesh`, `StaticMesh` |
| `role` | FName | none | Semantic role: `DriverBody`, `WorldBody`, `LocalBody`, `Head`, etc. |
| `visibility` | FName | default | `Hidden`, `OwnerOnly`, `SkipOwner` |

**Validation:** if any mesh has `role`/`visibility` but no `SkeletalAssembly` capability, validation fails.

**Spawn behavior with `SkeletalAssembly` capability:**
1. Create mesh components (using kind, role, visibility)
2. Attach SkeletalAssembly coordinator first (regardless of JSON order)
3. Defer other skeletal capabilities until assembly reaches Ready
4. Actor-scoped capabilities (not targeting assembly-managed meshes) activate immediately

**Visibility-driven mesh setup** (only when visibility is explicitly set):
- `AlwaysTickPoseAndRefreshBones` on skeletal meshes
- `FirstPersonPrimitiveType=FirstPerson` for OwnerOnly meshes and Head role
- `NoCollision` profile (visual-only layers)

**Empty-mesh creation:** entries with Kind/Role but no asset create empty skeletal mesh components for runtime-owned assembly layers.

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

## Capabilities (World Interactions Only)

**Location:** [ProjectObjectCapabilities](../../../Gameplay/ProjectObjectCapabilities/) module

**Rule:** A capability answers: "What can the player DO to this object in the world?"

| Capability | Properties | Purpose |
|------------|------------|---------|
| `Pickup` | PickupTime, InitialQuantity | Can be picked up |
| `LootContainer` | OneTimeUse, interaction mode label | Can be searched/opened as world storage |
| `Hinged` | OpenAngle, Speed, TargetMesh | Rotates on hinge |
| `Lockable` | LockTag, DefaultLocked | Can be locked/unlocked |
| `Sliding` | OpenOffset, Speed, TargetMesh | Slides open/closed |

**Hard contract:** Capability properties MUST be world-interaction fields.

Capability identity and properties have one validation/application contract:

- provider modules self-register generically; consumers do not hard-code provider names
- `FCapabilityRegistry` is the single identity authority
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
  - world interactions only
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
