# Data Architecture

This section documents the **External, Text-Based Data Architecture** (JSON, INI) used for game tuning and configuration. It focuses on agent-editable files that do not require binary cooking or editor intervention.

## Core Documents

- **[Agent Workflow](workflow.md)** (The *How* & *Why*)
  - **Audience:** Designers, Agents tuning gameplay.
  - **Topics:** Iteration patterns (INI vs JSON vs CVAR), zero-restart workflows, "hot" reloading.
  - **Use when:** You want to know *how* to balance the game without recompiling.

- **[Data Specs & Layout](structure.md)** (The *Where* & *What*)
  - **Audience:** Engineers, Build System.
  - **Topics:** File paths (`Plugins/.../Data/`), packaging rules (`Build.cs` dependencies), C++ path resolution APIs.
  - **Use when:** You are implementing a new subsystem and need to know *where* to load files from.

## Key Principles

1.  **Keep it Text-Based**: Design data should be JSON/INI, not binary `.uasset`, to allow external tools and agents to edit it.
2.  **Plugin-Centric**: Data lives WITH the plugin that owns it, not in a global `/Game/Data` folder.
3.  **Runtime-Reloadable**: Systems must support `ReloadConfig` or file watchers to apply changes instantly.
4.  **One-Way Authority**: JSON is authoritative; generated definitions and
    serialized Unreal assets are derived representations. A derived asset may
    be required for cook, loading, serialization, replication, or runtime
    queries, but it never becomes a competing editable SOT.

Editor-only generation contracts are intentionally not runtime-reloadable when their
derived assets require cook or shader compilation. ProjectMaterial recipes are one
such contract: the one-shot Editor compiler produces persistent material packages,
and packaged gameplay consumes only their stable soft identities.

Generated does not mean temporary. Accepted derived JSON and Unreal packages
remain persistent, versioned build products when downstream cook or runtime
systems depend on them. They are replaced only by an accepted regeneration;
scratch data and rejected candidates are the disposable outputs.

Apply the [resource ownership rule](../architecture/principles.md#resource-ownership)
to source recipes, authored assets, cooked projections, and accepted manifests.
A concrete definition references published resources and keeps its private inputs
with the definition. Schemas, execution configuration, and tests belong to the
owners of the contracts they describe.

Public transport follows the same ownership. The Git branch carries text that
is inside its mirror boundary; approved persistent binaries and excluded source
JSON travel in the verified developer payload selected by
[the mirror release contract](../../scripts/git/mirror/developer_asset_release.json)
and plugin-owned manifests. A file extension or Content path never grants
distribution permission by itself.

## Data Pipeline Architecture

The project implements a **decentralized data pipeline** with three distinct flows, each owned by specialized plugins.

The three flows form an integrated plugin suite, not three standalone drop-in products. The reuse
boundary and clean-project readiness gate are documented by
[ProjectDefinitionGenerator](../../Plugins/Editor/ProjectDefinitionGenerator/README.md#integration-boundary).

For generated definitions, the relative `$schema` selects the contract and the
configured ID field supplies the asset name. See the [schema authoring workflow](../../Plugins/Editor/ProjectDefinitionGenerator/README.md#schema-based-registration-recommended).

### Flow Terminology

| Term | What It Means | Owner Plugin | Example |
|------|---------------|--------------|---------|
| **SYNC** | Mechanical updates (bidirectional or reactive) | [ProjectAssetSync](../../Plugins/Editor/ProjectAssetSync/README.md) | UE Asset renamed -> JSON path updated, redirectors cleaned |
| **GENERATION** | One-way transformation with validation | [ProjectDefinitionGenerator](../../Plugins/Editor/ProjectDefinitionGenerator/README.md) | JSON file changed -> DataAsset regenerated |
| **PROPAGATION** | Cascading dependency updates | [ProjectPlacementEditor](../../Plugins/Editor/ProjectPlacementEditor/README.md) | Definition regenerated -> Scene actors updated |

**Why SYNC includes auto-fix redirectors:**
Epic's default workflow keeps redirectors indefinitely to protect complex branching scenarios. This project's workflow eliminates that need:
- **World Partition** = isolated actors (no deep cross-package deps)
- **Binary merge** = always "take incoming" on conflict
- **Data-driven** = most refs via JSON (already auto-synced)
- **Result**: Redirectors serve no purpose, auto-cleanup keeps content clean

### Architecture Principle

**"Orchestration where generic, ownership where specific"**

Each plugin owns its business logic. Utilities are extracted to shared plugins only when proven generic (3+ consumers).

```
ProjectAssetSync (cross-cutting sync utilities)
    |
    +-- JsonRefSync: Asset rename -> JSON path fix (GENERIC)
    +-- RedirectorAutoFix: Asset rename -> Auto-cleanup redirectors (GENERIC)
    +-- [Future]: Asset metadata sync, config sync, etc.

ProjectEditorCore (shared editor contracts)
    |
    +-- FDefinitionEvents and FSyncEvents (native multicast notifications)
    +-- ProjectDefinitionCommands (optional synchronous regeneration)
    +-- FDefinitionSourceReader (shared publisher discovery)

ProjectDefinitionGenerator (owns GENERATION logic)
    |
    +-- File watcher (JSON changes)
    +-- JSON -> DataAsset generation
    +-- FDefinitionValidator
    +-- Broadcasts: OnDefinitionRegenerated

ProjectPlacementEditor (owns PROPAGATION logic)
    |
    +-- Subscribes: OnDefinitionRegenerated
    +-- Definition -> Actor updates (Reapply/Replace strategies)
```

### Complete Data Flow Example

**User renames asset in Content Browser:**
1. **SYNC**: [ProjectAssetSync](../../Plugins/Editor/ProjectAssetSync/README.md) detects asset rename:
   - Updates JSON paths (JsonRefSync)
   - Fixes redirectors and saves packages (RedirectorAutoFix)
2. **GENERATION**: [ProjectDefinitionGenerator](../../Plugins/Editor/ProjectDefinitionGenerator/README.md) detects JSON change, regenerates DataAsset
3. **PROPAGATION**: [ProjectPlacementEditor](../../Plugins/Editor/ProjectPlacementEditor/README.md) detects definition change, updates scene actors

### Data-Driven Plugins

| Plugin | Data Type | Schema Location | Purpose |
|--------|-----------|-----------------|---------|
| [ProjectObject](../../Plugins/Resources/ProjectObject/README.md) | Object definitions (JSON) | `ProjectObject/Data/Schemas/` | Composed actors (doors, furniture, interactive elements, inventory items) |
| [ProjectMaterial](../../Plugins/Resources/ProjectMaterial/README.md) | Universal material recipes (JSON) | `ProjectMaterial/Data/Schemas/` | Editor-only closed compilation into persistent reusable material assets |
| [ProjectWorldTestData](../../Plugins/World/ProjectWorldTestData/README.md) | Synthetic world profiles and authored/input fixtures | Contracts stay with interpreting logic; test data lives under `ProjectWorldTestData/Data/` | Generated packages/manifests are ignored transient test output |
| [ProjectWorldData](../../Plugins/World/ProjectWorldData/README.md) | Kazan source, control, accepted canonical JSON, and manifests | Contracts stay with the interpreting logic; Kazan data lives under `ProjectWorldData/Data/` | Persistent world data plus generated and authored Unreal content under its own mount |

World reconstruction follows the same one-way authority pattern. Reusable
realization logic stays in ProjectWorld, while ingestion and canonical
compilation contracts stay with their owning tools. ProjectWorldTestData and
ProjectWorldData contain no custom generator logic; their accepted roots and
regeneration contract are documented in the
[territory contract](../../Plugins/World/ProjectWorld/docs/territory_contract.md#world-data-roots-and-manual-polish-layer).

**See individual plugin READMEs for detailed implementation.**

Note: Inventory items are defined in ObjectDefinition.Item (ProjectObject). There is no separate items plugin in this repo.

## Related Routers

- **[Architecture Router](../architecture/README.md)** - Where data fits in the overall plugin structure.
- **[World Data and Unreal Asset Licensing](../legal/world_data_and_asset_policy.md)** - Source suitability, provenance, `.uasset` publication, and distribution boundaries.
- **[UI Router](../ui/README.md)** - JSON-first UI and descriptor-driven rendering.
