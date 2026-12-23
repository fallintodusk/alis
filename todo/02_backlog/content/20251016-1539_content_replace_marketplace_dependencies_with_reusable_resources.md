# Replace marketplace dependencies with reusable resources at world scale

Status: Backlog. Investigate before changing assets.

Review all Marketplace and Fab dependencies across game content, plugins and
authoring tools. Remove unused content and replace repeated imported textures,
materials and geometry with reusable, data-driven resources. Aim to reproduce a
city from a small library of designs and parameters while preserving visual
quality, physical behavior and the ability to build from a clean checkout.

## Starting evidence

The original duplicate paths under `Content/Packs/AdvancedGlassPack`,
`Content/MaleActionHeroes` and `Content/Personage` are gone. The full checkout
and the 2026-12-14 Windows cook (`Alis/Metadata/AllChunksInfo.csv`) give three
starting candidates. Counts compare tracked Unreal assets with cooked packages.

| Content folder | Tracked | Cooked | First check |
|---|---:|---:|---|
| `TextureNoiseAndPatternPack01` | 668 | 0 | Trace authoring and generator inputs before reclaiming about 2.55 GiB of checkout space. |
| `AdvancedGlassPack` | 120 | 4 | Trace the cooked `_Examples/M_Glass_Acrylic` to its consumers and compare a shared finish. |
| `M_S_House` | 182 | 13 | Trace the balcony frame material and identify which finishes or shapes recur across designs. |

One cook cannot establish that an asset is unused or predict player download
savings. Verify each pack's origin, including assets moved into project plugins.

Include the 22 tracked assets in `ProjectMaterial/Content/TODO/` and three in
`ProjectTexture/Content/ToDo/` (full checkout, 2026-12-21). The folder names
do not establish origin or usage. Trace every consumer. Leave City17-only
assets in place until [map retirement](../../../Plugins/World/City17/docs/architecture/structure.md#invariants).
For resources shared elsewhere, choose a [resource owner](../../../Plugins/Resources/README.md)
by purpose. Resave references in the same migration and verify no redirectors
or broken references remain.

## Audit and migrate one family at a time

1. Inventory source packs, imported copies, generated dependents and required
   tools. Record the owner, origin, distribution constraints, checkout size and
   cooked cost by target. Check hashes for duplicates and trace hard, soft,
   Blueprint, map, material, JSON, config and editor-only references. Include
   dynamic loads and clean generation from source.
2. Decide for each dependency whether to remove it, reuse an existing resource,
   generate a replacement or retain it with a concrete reason. Prioritize
   dependencies blocking clean developer installs and widely repeated assets.
   Route specialist assets and tools to their existing owners.
3. For a live dependency, capture the original in a representative scene.
   Compare the current pipeline with built-in Unreal features on the installed
   version. Recheck [Epic's release notes](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-5-9-release-notes)
   and plugin maturity at implementation time. Prefer a supported native path
   when it meets the same quality, performance and reproducibility requirements.

## Reuse the existing pipeline

| Need | Existing owner and comparison |
|---|---|
| Grain, noise or wear masks | Compare [ProjectTexture patterns](../../../Plugins/Resources/ProjectTexture/README.md#runtime-boundary) with stock Texture Graph baking and the existing opt-in fixture. Check output fidelity, generation cost and cache reuse. |
| Surface variation | Reuse [ProjectMaterial Substrate families](../../../Plugins/Resources/ProjectMaterial/README.md#runtime-boundary). Vary tint, scale and wear through parameters where supported. Check shader permutations and visible repetition. |
| Repeated shapes | Compare the [native mesh builder](../../../Plugins/Resources/ProjectMesh/Source/ProjectMeshEditor/Private/ProjectMeshBuilder.cpp) and Geometry Script on the same [open frame](../../../Plugins/Resources/ProjectMesh/Data/Modules/OpenFrame.json). Preserve dimensions, UVs, pivots, sockets, collision and the usable opening. |
| Composition | Keep private geometry and UV-bound atlases with the [object design](../../../Plugins/Resources/ProjectObject/README.md#design-specific-resources). Let existing placement systems consume shared resources. Compare PCG placement, instancing and Nanite where applicable. |

For example, repeated windows can share a frame mesh, a glass finish and a
surface pattern. Placement supplies transforms and supported variation. Adding
another street of the same designs should create no new mesh packages, texture
sets or shader permutations.

## Acceptance

- Compare fixed near and distant views, collision and interactions before and
  after replacement. Repeat the same designs across streamed cells. Measure
  unique resources, draw calls, frame time, peak RAM and VRAM, streaming stalls
  and memory after unloading. Track checkout, cook and packaged sizes separately.
- Preserve stable recipe IDs. On an identical rerun, verify generated asset
  packages and accepted manifests retain their hashes and modification times,
  as in the [mesh regression](../../../Plugins/Resources/ProjectMesh/Tests/verify_generation.py#L44-L60).
  Allow normal transaction and diagnostic writes. Verify the [generation
  host](../../../scripts/ue/material/run_material_generation.ps1#L383-L402)
  still rotates evidence and writes a fresh receipt. Check selective rebuild
  after one edit and recovery from failed generation.
- Migrate references and retire each old dependency together. Verify clean
  [developer installation](../../../scripts/git/mirror/README.md#developer-project-release),
  Editor load, regeneration, cook and affected packaged routes without that pack.
  Record remaining exceptions and measured results before closing the audit.
