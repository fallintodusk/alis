# Review mesh generation for trigger-only objects

Status: Done. Source and tracked asset review completed on 2026-12-21.

The original report attributed an empty `body` row in the definition editor
and thumbnail warnings to the generator adding a mesh when JSON omitted
`meshes`. The current import path provides no evidence of that insertion.

- [ImportCandidate](../../../Plugins/Editor/ProjectDefinitionGenerator/Source/ProjectDefinitionGenerator/Private/DefinitionValidator.cpp#L48-L64)
  creates a fresh definition. Its [mesh array](../../../Plugins/Resources/ProjectObject/Source/ProjectObject/Public/Data/ObjectDefinition.h#L687-L689)
  starts empty. The [parser](../../../Plugins/Editor/ProjectDefinitionGenerator/Source/ProjectDefinitionGenerator/Private/DefinitionJsonParser.cpp#L528-L577)
  adds entries from a populated array and accepts trigger-only objects.
- [Publication](../../../Plugins/Editor/ProjectDefinitionGenerator/Source/ProjectDefinitionGenerator/Private/DefinitionAssetManager.cpp#L199-L204)
  uses that candidate for both new and existing assets.
- [SniperZone](../../../Plugins/Resources/ProjectObject/Content/Environment/Hazard/SniperZone.json)
  and [GasCloud](../../../Plugins/Resources/ProjectObject/Content/Environment/Hazard/GasCloud.json)
  omit `meshes`. A string scan of their tracked UAssets found neither
  `Meshes` nor `body`. This check cannot establish the loaded array length.

The December 9 Unreal exports confirm that regeneration removed
the empty `body` entry from both assets. It stayed absent after reload.
The [thumbnail renderer](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/ObjectDefinitionThumbnailRenderer.cpp#L41-L49)
can warn on a valid empty array. A warning alone does not establish that
the generator inserted a row. The editor UI was not retested.
