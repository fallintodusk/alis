# Territory Generation

## Contents

- [Route by task](#route-by-task)
- [Material assignment](#material-assignment)

## Route by task

| Task | Single source of truth |
|---|---|
| Cross-system ownership, tools and verification | [World composition](../../../../docs/world/README.md) |
| Unreal realization and runtime boundaries | [ProjectWorld architecture](architecture/README.md) |
| Mapped features, elevation limits and source records by territory | [Geographic data sources](../../ProjectWorldData/README.md#geographic-data-sources) |
| Generation order, identity, geospatial authority, error budget | [Territory contract](territory_contract.md#purpose) |
| Logic/data ownership and persistent canonical authority | [Territory contract](territory_contract.md#ownership-layers) |
| Ground authority, separate feature representations and authored Terrain adjustment | [Terrain and feature separation](territory_contract.md#terrain-and-feature-separation) |
| Layer add/remove/order and precise dirty regeneration | [Territory contract](territory_contract.md#layered-regeneration-contract-scale-out-precondition) |
| Authored anchors and protected overlays | [Territory contract](territory_contract.md#authored-anchor-semantics-byte-equality-is-not-enough) |
| Place authored Level Instances in a saved map | [Actor placement](../../../../scripts/ue/world/README.md#actor-placement) |
| Generated manifests, transactions, enrollment, retirement | [Territory contract](territory_contract.md#generated-artifact-manifest-and-drift-validation) |
| World-data roots and proof split | [Territory contract](territory_contract.md#world-data-roots-and-manual-polish-layer) |
| Kazan v1 envelope, grid, margins, and ceilings | [Territory contract](territory_contract.md#territory-envelope-v1-operator-decision-2026-08-10) |
| Delivery stages and final acceptance | [Territory contract](territory_contract.md#delivery-stages) |
| World Partition design and measurement | [World Partition](world_partition.md) |
| Generated environment, gameplay exposure and deterministic captures | [Render configuration owners](../../../../docs/config/render/render.md#current-configuration) |
| Cooked environmental time and exact-world daylight binding | [Daylight composition](daylight_composition.md) |
| Native reuse gate and excluded experimental systems | [World Partition](world_partition.md#unreal-native-reuse) |
| Realization, enrollment, recovery, and audit commands | [Canonical World Realization](../../../../scripts/ue/world/README.md) |
| Verified implementation traps | [Pitfalls](pitfalls.md) |

## Material assignment

[ProjectMaterial](../../../Resources/ProjectMaterial/README.md) owns material
graphs, instances, recipe schemas, generated assets and the Editor compiler.
[ProjectWorldMeshTerrain](../../ProjectWorldMeshTerrain/README.md) owns
MeshPartition integration and compiled terrain sections.

World material assignment is semantic and soft-reference based. ProjectWorld
authenticates the `terrain.default` ProjectMaterial identity and saved asset; it
does not compile material graphs. ProjectWorldMeshTerrain owns the shared MPD
binding and the private mapping from canonical surface names to MeshPartition
channels. Same-path material tuning changes ProjectMaterial authority without
changing canonical geography or rebuilding unchanged Mesh Terrain sections.

The presentation profile declares each road/building material once: an Engine
reference or a logical ProjectMaterial binding for that surface role. Optional
water presentation uses the same consumer. A requested binding authenticates
accepted package/parent bytes, loaded-file origins and clean loaded state. Missing
or incompatible bindings refuse without a diagnostic fallback. The resolved
references reach both realization and saved/effective layer inspection.

Prepared water presentation does not invoke the generator-local diagnostic graph.
Existing diagnostic packages remain enrolled until an explicit referencer census
and retirement transaction. Changing a serialized reference on existing meshes
requires the reference-only rollout boundary; ordinary geometric Apply is not a
material-debugging route.

ProjectWorld has no dependency on ProjectMaterialEditor. The adapter communicates
its channel layout and build policy through a schema-validated plain-data receipt,
so richer terrain appearance can evolve without importing material-editor code into
World realization.

Packaged Water appearance remains a separate product-acceptance concern. Water is
realized from canonical geometry and fitted elevation as cell-local non-Nanite
StaticMeshes. Its diagnostic BaseColor capture proves Water geometry and occlusion;
its FinalColor capture proves lit product presentation. Neither capture creates a
second terrain authority or changes the canonical surface.
