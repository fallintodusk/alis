# ProjectDefinitionGenerator

Integrated JSON-to-DataAsset generator for Project definition types (items, objects, abilities, and capabilities).

Editor-only plugin for turning text-based definitions into generated Unreal assets.

## Integration Boundary

This is not a standalone or drop-in plugin. It is one stage of an integrated Project plugin suite.
To reuse it in another Unreal project, copy this plugin together with every first-party dependency
declared by its [`ProjectDefinitionGenerator.uplugin`](ProjectDefinitionGenerator.uplugin), including
the transitive dependencies declared by those plugins. Enable the listed Unreal Engine plugins,
regenerate project files, and compile the target project before running generation.

For the full three-stage workflow, also install
[ProjectAssetSync](../ProjectAssetSync/README.md) and
[ProjectPlacementEditor](../ProjectPlacementEditor/README.md) with their declared dependencies.
The `.uplugin` descriptors are the dependency source of truth; do not maintain a separate copied
module list. A distribution is ready only after this route compiles and completes a sample
JSON-to-DataAsset generation in a clean project.

## Overview

This editor plugin provides a **data-driven** approach to generating UDataAsset definitions from JSON source files. Resource plugins only provide:
- Runtime definition class (e.g., `UObjectDefinition`)
- Source JSON data files
- JSON Schema with `x-alis-generator` extension block

The generator handles all logic: parsing, field mapping, incremental generation, orphan cleanup.

## Data Pipeline Role

**This plugin handles GENERATION** - one-way transformation with validation (JSON -> DataAsset).

**NOT in scope:**
- **SYNC** (mechanical updates like asset path fixes) -> See [ProjectAssetSync](../ProjectAssetSync/README.md)
- **PROPAGATION** (cascading actor updates) -> See [ProjectPlacementEditor](../ProjectPlacementEditor/README.md)

**How it fits in the pipeline:**
1. **SYNC**: Asset renamed -> JSON paths updated -> Redirectors fixed
2. **GENERATION** (this plugin): JSON changed -> DataAsset regenerated -> Broadcasts `OnDefinitionRegenerated`
3. **PROPAGATION**: Definition changed -> Scene actors updated

**See:** [Data Pipeline Architecture](../../../docs/data/README.md#data-pipeline-architecture) for complete flow documentation.

## Architecture

```
+---------------------------+
|  Resource Plugin          |
|  (ProjectObject, etc.)    |
|                           |
|  Data/                    |
|    Schemas/               |
|      object.schema.json   |  <- x-alis-generator block defines type
|                           |
|  Content/                 |
|    Environment/Hazard/    |
|      GasCloud.json        |  <- Object source
|      GasCloud.uasset      |  <- Generated DataAsset
+---------------------------+
         |
         v
+---------------------------+
| ProjectDefinitionGenerator|
|                           |
| DiscoverAndRegisterManifests()
|   -> Scans *.schema.json  |
|   -> Parses x-alis-generator
|   -> Registers type       |
|                           |
| GenerateAllForType()      |
|   -> Finds JSON files     |
|   -> Hash comparison      |
|   -> Creates/updates assets
|   -> Preserves folder hierarchy
+---------------------------+
```

## Usage

### Schema-Based Registration (Recommended)

A [registered schema](../../Gameplay/ProjectObjectCapabilities/Data/Schemas/audio.schema.json)
declares the reflected class, publishing owner, authoring root, output path and ID property
in its `x-alis-generator` block. For example, the audio capability plugin defines the audio
preset contract. ProjectObject publishes the presets authored alongside its concrete objects.

The editor and commandlet use the same source reader as the offline checks.
See the [shared reader and Python requirements](../ProjectEditorCore/README.md#editor-commands-and-discovery).

Each batch reads the local plugin schemas and walks the registered source roots once. An
instance's relative `$schema` selects its contract. Its configured ID field supplies its
asset name. Choose a descriptive filename and put `$schema` first for readers. Discovery
uses the property name. A filename change within the same folder updates
provenance and preserves the published package. Follow the schema for ID conventions,
including the `AUDIO_` prefix for audio preset IDs. Other recipe writers retain their own schemas.

Interactive editors, including offscreen automation sessions, validate definitions at
startup and watch source and schema directories. Commandlets skip this editor subsystem.
`GenerateDefinitions` discovers and validates its own batch before writing. Other
commandlets can use the generator API explicitly.

Each batch validates current sources and schemas before comparing the stored
source hash and generator version. Increment
`GeneratorVersion` when a change to the mapping alters output. Validation-only edits can
reject an unchanged source or accept it with zero package writes.

An additional publisher declares its locations in its own `.uplugin`. For example, a plugin
named ProjectAudio could publish definitions against the existing Audio contract with this
descriptor member:

```json
{
  "ProjectDefinitionSources": {
    "Audio": {
      "SourceSubDir": "Presets",
      "GeneratedContentPath": "/ProjectAudio/Presets"
    }
  }
}
```

In this example, `Data/Presets` contains the sources. Each source points to the original
schema. The schema controls IDs, class and mappings for every publisher. The generator
validates and generates all publishers of a selected type and emits that same type in
regeneration events. Each publisher owns its output folder. Release selection is separate.

The source reader checks the registered roots, IDs, output ownership and local JSON schemas
in one batch. Unreal imports changed records into a temporary object and checks their
identity, native validation, soft references and capability rules. Before writing, the
generator rechecks the source and contract hashes. Omitting an optional field
restores its class default.

The package writer preserves the loaded definition on a refused save. If a new generated
AbilitySet was needed, it removes that dependency when the parent save fails. The generator emits
the regeneration event only after the parent and dependency have been saved. A failed
watcher request stays available for retry. Dismiss keeps the current pending set quiet
until a source or schema edit adds another outdated definition.

### Triggering Generation

**Editor Menu:** Tools -> Project Definition Generator -> Generate All

**Commandlet:**
```bash
UnrealEditor-Cmd.exe YourProject.uproject -run=GenerateDefinitions -all -nopause
```

Use `-type=<TypeName>` for one type, `-force` for a full regeneration, and
`-cleanup` to remove generated orphans. The project command that also refreshes
the public authority is documented in
[scripts/git/mirror/README.md](../../../scripts/git/mirror/README.md).

**C++ API:**
```cpp
auto* Generator = UDefinitionGeneratorSubsystem::Get();
Generator->DiscoverAndRegisterManifests();
Generator->GenerateAll(bForceRegenerate);
```

## Field Types

| FieldType | JSON Value | UProperty Type |
|-----------|------------|----------------|
| `Auto` | any | Auto-detected from reflection |
| `String` | string | FString |
| `Name` | string | FName |
| `Text` | string | FText (localized) |
| `Int` | number | int32 |
| `Float` | number | float/double |
| `Bool` | boolean | bool |
| `Vector` | `{x,y,z}` | FVector |
| `Rotator` | `{pitch,yaw,roll}` | FRotator |
| `IntPoint` | `{x,y}` | FIntPoint |
| `SoftObject` | string (path) | TSoftObjectPtr |
| `SoftClass` | string (path) | TSoftClassPtr (adds _C suffix) |
| `GameplayTag` | string | FGameplayTag |
| `GameplayTagContainer` | array of strings | FGameplayTagContainer |
| `SoftObjectArray` | array of strings | TArray<TSoftObjectPtr> |
| `SoftClassArray` | array of strings | TArray<TSoftClassPtr> |
| `GameplayTagFloatMap` | `{"Tag.Name": value}` | TMap<FGameplayTag, float> |

## Features

### Incremental Generation

Assets are only regenerated when:
- JSON file hash changes
- Generator version increases
- Recorded `SourceJsonPath` changes (a filename-only rename)
- Force regenerate flag is set

Each generated asset stores:
- `SourceJsonHash` - MD5 of normalized JSON
- `GeneratorVersion` - Version from schema
- `SourceJsonPath` - Relative path for orphan tracking
- `bGenerated` - Flag indicating auto-generation

If the asset registry has yet to discover a definition, the generator checks
its expected package path before creating a replacement. It fully loads an
existing package before reading or updating its definition.
Plain item names and descriptions use stable Unreal text keys built from the
object ID and field in the `ProjectObject.Item` namespace. Keep the source
wording in JSON. Clean builds and wording edits retain each field's key.
Explicit localized text and String Table references retain their own identity.
The [Game localization target](../../../Config/Localization/Game_Gather.ini)
gathers the published ProjectObject assets for translation.

### Folder Hierarchy Preservation

Each publisher defines its roots. The [object schema](../../Resources/ProjectObject/Data/Schemas/object.schema.json)
selects `../Content` relative to the plugin's `Data/` directory and publishes
under `/ProjectObject`. The generated package sits beside its JSON source.

```
ProjectObject/Content/Environment/Hazard/GasCloud.json
    -> /ProjectObject/Environment/Hazard/GasCloud
```

### Orphan Cleanup

When JSON files are moved/renamed/deleted:
```cpp
Generator->CleanupOrphanedAssets(TEXT("Item"));
```

Cleanup requires a complete current scan. Within the selected publisher, it considers
generated assets whose recorded source disappeared and whose ID is absent. Pending changes
to the remaining sources, unreadable packages and unsaved asset edits block deletion.

An accepted package reserves its native primary asset ID across registered publishers even
after its JSON is removed. To transfer an ID, retire the old package before adding the
new publisher's source. A same-folder JSON rename keeps the package and refreshes provenance.

Package relocation and orphan cleanup both check the Unreal Asset Registry for saved
referencers, including unloaded packages. The generator refreshes dependencies for recent
editor saves before querying. If a referencer remains, migrate it explicitly and retry.
An unreferenced move saves the replacement before retiring the old package. Release
authority is a separate operation. See the [release authority guide](../../../scripts/git/mirror/README.md).

### Nested Property Paths

Both JSON paths and property names support dot notation:

```json
{ "JsonPath": "world.staticMesh", "PropertyName": "Data.WorldVisual.StaticMesh" }
```

## x-alis-generator Block Reference

| Field | Required | Default | Description |
|-------|----------|---------|-------------|
| `TypeName` | Yes | - | Unique type name (e.g., "Item") |
| `DefinitionClass` | Yes | - | Full class path |
| `GeneratedContentPath` | Yes | - | Content path for generated assets |
| `PluginName` | No | Inferred | Plugin name for FProjectPaths |
| `SourceSubDir` | No | "" | Path relative to the publisher's `Data/` directory, such as `../Content` for objects |
| `IdPropertyName` | No | "Id" | Property name for asset ID |
| `GeneratorVersion` | No | 1 | Increment for output-affecting changes |
| `HashPropertyName` | No | "SourceJsonHash" | Property for hash storage |
| `VersionPropertyName` | No | "GeneratorVersion" | Property for version storage |
| `GeneratedFlagPropertyName` | No | "bGenerated" | Property for generated flag |
| `SourcePathPropertyName` | No | "SourceJsonPath" | Property for source path |
| `FieldMappings` | No | [] | Array of field mapping objects |
| `EnforceRequiredFields` | No | false | Reject missing or null keys listed in the schema's top-level `required` array before generation or no-op detection |

### FieldMapping Object

| Field | Required | Default | Description |
|-------|----------|---------|-------------|
| `JsonPath` | Yes | - | JSON key path (e.g., "world.staticMesh") |
| `PropertyName` | Yes | - | UProperty name (e.g., "Data.WorldMesh") |
| `FieldType` | No | "Auto" | Type hint for parsing |
| `bRequired` | No | false | Fail if field missing |

## Definition Class Requirements

Your definition class should have these metadata properties:

```cpp
UCLASS(BlueprintType)
class UObjectDefinition : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    // ID field (name configurable via IdPropertyName)
    UPROPERTY(EditAnywhere, AssetRegistrySearchable)
    FName ObjectId;

    // Generator metadata (names configurable)
    UPROPERTY(VisibleAnywhere, Category = "Generator")
    bool bGenerated = false;

    UPROPERTY(VisibleAnywhere, Category = "Generator")
    int32 GeneratorVersion = 0;

    UPROPERTY(VisibleAnywhere, Category = "Generator")
    FString SourceJsonPath;

    UPROPERTY(VisibleAnywhere, Category = "Generator")
    FString SourceJsonHash;

    // Your data fields...
};
```

## Adding a New Definition Type

Reflected definitions can implement Unreal's `IsDataValid` to check
domain rules. Generation validates a transient import before saving or
relocating the definition package.

1. Create definition class in your resource plugin
2. Add generator metadata properties (bGenerated, SourceJsonHash, etc.)
3. Create JSON schema in `Data/Schemas/<type>.schema.json`
4. Add `x-alis-generator` block with field mappings
5. Create source JSON files in `Data/<Type>/`
6. Run generator (menu or commandlet)

## Custom import

Prefer matching JSON fields to reflected properties. For a different property name or
nested path, declare a field mapping. A type can supply a `CustomParser` for domain-specific
conversion after reflected import.

## File Structure

```
ProjectDefinitionGenerator/
  Source/ProjectDefinitionGenerator/
    Public/
      DefinitionTypeInfo.h           <- FDefinitionTypeInfo, EDefinitionFieldType
      DefinitionGeneratorSubsystem.h <- Main generator subsystem
      GenerateDefinitionsCommandlet.h
    Private/
      DefinitionGeneratorSubsystem.cpp
      DefinitionGeneratorMenuExtension.cpp  <- Editor menu integration
      GenerateDefinitionsCommandlet.cpp
  ProjectDefinitionGenerator.uplugin
  README.md
```

## Required ALIS Plugin Dependencies

- `ProjectCore`
- `ProjectEditorCore`
- `ProjectObject`
- `ProjectObjectCapabilities`
- `ProjectGAS`

These are the direct plugin dependencies declared by the descriptor. Their descriptors own the
transitive dependency closure.

## Bundled Unreal Engine Prerequisites

- `GameplayAbilities`

Engine plugins ship with Unreal Engine and only need to be enabled. They are prerequisites, not
separate ALIS downloads.

## See Also

- [../../../docs/data/README.md](../../../docs/data/README.md) - Public data architecture overview
- [../ProjectPlacementEditor/README.md](../ProjectPlacementEditor/README.md) - Propagation stage after generation
- [../../Resources/ProjectObject/README.md](../../Resources/ProjectObject/README.md) - Example consumer of generated object definitions

Note:
- the public Git branch includes schemas and text data outside excluded Content
  trees;
- the developer release includes approved source JSON plus the exact persistent
  generated DataAssets selected by plugin-owned authority;
- generation is the authoring/update path, not a required bootstrap step for
  already accepted assets. After generation, run
  `scripts/git/mirror/refresh_developer_asset_authority.ps1`, review the
  authority diff, and commit source, DataAsset, and authority together.
