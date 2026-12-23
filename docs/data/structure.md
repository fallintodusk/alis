# Data Layout & JSON Structure

This document outlines the standard project structure for data-driven features using JSON.

## 1. Directory Structure

Each plugin owns its data. Most JSON sources and schemas live under
`Plugins/<Category>/<PluginName>/Data/`. For generated definitions, check the
publisher's schema for its source directory and output mount.

- [Orchestrator](../../Plugins/Boot/Orchestrator/Data/dev_manifest.json) reads a manifest under `Data/`.
- [ProjectObject](../../Plugins/Resources/ProjectObject/Data/Schemas/object.schema.json)
  resolves `../Content` from its data directory. An [object definition](../../Plugins/Resources/ProjectObject/Content/Environment/Hazard/GasCloud.json)
  and its generated package share a folder.
- [ProjectMaterial](../../Plugins/Resources/ProjectMaterial/README.md#generated-surface-flow)
  compiles recipes from `Data/SurfaceRecipes/` into `Content/Surfaces/`.

## 2. Relative Paths in JSON

When referencing other assets or files within JSON, use **standard UE soft paths** or relative paths resolved by helper functions.

### Asset References
Use the mount that owns the asset. This mesh entry comes from the
[Medkit definition](../../Plugins/Resources/ProjectObject/Content/HumanMade/Consumables/Vital/Health/Medical/Medkit/Medkit.json).
```json
{
  "id": "body",
  "asset": "/ProjectObject/HumanMade/Consumables/Vital/Health/Medical/Medkit/SM_MedKit"
}
```

### JSON-to-JSON References

Resolve `$schema` relative to the JSON file containing it. For example,
`Content/Environment/Hazard/GasCloud.json` declares
`../../../Data/Schemas/object.schema.json`. For other paths, follow the
owning loader's contract.

## 3. C++ Path Resolution

Do NOT hardcode paths. Use `FProjectPaths` from `ProjectCore`.

```cpp
#include "ProjectPaths.h"

FString DataDir = FProjectPaths::GetPluginDataDir(TEXT("Orchestrator"));
bool bExists = FProjectPaths::PluginDataFileExists(TEXT("Orchestrator"), TEXT("dev_manifest.json"));
```

[GetPluginDataDir](../../Plugins/Foundation/ProjectCore/Source/ProjectCore/Private/ProjectPaths.cpp)
returns the plugin base directory plus `Data`, or an empty string if plugin
lookup fails.

## 4. Packaging

Plugins reading raw data at runtime must explicitly stage it through their
build rules. See the [staging contract](../agents/canonical.md#85-plugin-runtime-data-staging-mandatory-in-buildcs)
and [Orchestrator example](../../Plugins/Boot/Orchestrator/Source/OrchestratorCore/OrchestratorCore.Build.cs#L42-L51).
Generated Unreal assets follow the asset cooking rules.
