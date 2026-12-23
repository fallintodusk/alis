# Verify meshless trigger definitions

**Done 2026-12-21.** Regeneration on December 9 removed the empty `body`
entry from [GasCloud](../../../Plugins/Resources/ProjectObject/Content/Environment/Hazard/GasCloud.json)
and [SniperZone](../../../Plugins/Resources/ProjectObject/Content/Environment/Hazard/SniperZone.json).
Both define triggers and omit `meshes`, which the
[parser](../../../Plugins/Editor/ProjectDefinitionGenerator/Source/ProjectDefinitionGenerator/Private/DefinitionJsonParser.cpp#L528-L577)
allows.

The saved Unreal exports for both objects showed `Meshes(0)=(Id="body")`
before regeneration. The regenerated and reloaded exports retained the
triggers and contained no mesh entries. Each object's source hash stayed
the same. The current JSON files and generated packages match the
[accepted manifest](../../../Plugins/Resources/ProjectObject/Data/Manifests/public_generated_definitions.json#L14-L33).

## Deferred thumbnail diagnostics

The [object renderer](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/ObjectDefinitionThumbnailRenderer.cpp#L41-L87)
warns on zero entries and returns null. The
[shared renderer](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/DefinitionThumbnailRenderer.cpp#L61-L72)
can then warn again and display a fallback cube. The asset correction
left this code unchanged. The editor UI was not retested.

If warnings or misleading previews interfere with editor use, compare both
triggers with a visible object whose only mesh reference is broken. Check
first draw, hover and [refresh](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/Widgets/SProjectObjectBrowser.cpp#L280-L300)
in the Content Browser and Project Placement. Valid triggers should be quiet.
The broken reference should identify the asset and failed path. Reimport a
visible fixture without meshes and then restore them under the same ID to
check for stale previews.

## Skeletal thumbnail proposal reviewed on 2026-12-21

Retired the proposal to bake skeletal previews during definition generation.
The [preview renderer](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/DefinitionThumbnailRenderer.cpp#L82-L98)
delegates supported meshes to Unreal, and [editor startup](../../../Plugins/Editor/ProjectPlacementEditor/Source/ProjectPlacementEditor/Private/ProjectPlacementEditor.cpp#L36-L80)
clears cached package thumbnails. This review found no UE 5.9 reproduction
of a black preview or GPU hang. If either recurs, compare the skeletal asset
and its definition after regeneration, using a static mesh as a control.
