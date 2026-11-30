# World Partition Architecture

Current generated-world realization, representation, streaming, and acceptance
policy for ProjectWorld.

## Contents

- Architecture and ownership
- Generated terrain representation
- Unreal native reuse
- World Partition and locality
- Generated authority and transactions
- Runtime and performance acceptance
- Editor workflow and verification
- Scope boundaries

## Architecture and ownership

ProjectWorld owns producer-neutral world realization contracts, generated-layer
registration, transactions, manifests, World Partition policy, and runtime
acceptance. Concrete profiles, canonical bundles, generated packages, and maps
belong to ProjectWorldData.

Generated terrain follows one path:

```text
CanonicalCompilation final terrain surface
    -> ProjectWorld terrain producer contract
    -> ProjectWorldMeshTerrain adapter
    -> Epic MeshPartition authoring and compiled sections
    -> World Partition streaming
```

CanonicalCompilation owns terrain elevation, Water fitting, hydro conditioning,
authored terrain patches, and named surface semantics. Unreal realization does
not reinterpret, clamp, or classify that final surface.

ProjectWorldMeshTerrain is the only component allowed to depend on Epic
MeshPartition. It owns the shared Mesh Partition Definition, private channel
indices, authoring actors, compiled sections, adapter receipts, and the mapping
from canonical semantic names to MeshPartition channels. ProjectWorld does not
depend on ProjectMaterialEditor. Material appearance remains ProjectMaterial
authority and is authenticated through plain data and saved asset identity.

World Partition controls runtime residency. Canonical cells control compilation,
dirty regeneration, and generated ownership. MeshPartition sections control the
terrain representation. These grids have different responsibilities and are not
forced to match.

## Generated terrain representation

Kazan and Manhattan select the registered `project_mesh_terrain:v1` producer.
Their realization profiles own current numeric policy, including section
complexity and runtime mapping. The production profiles use one shared adapter
definition and a fixed producer-owned section bound; they do not split sections
to match the World Partition runtime grid.

Each canonical terrain cell supplies the immutable final height field and named
semantic weights. The adapter emits the platform variants required by the
accepted MeshPartition contract:

- collision sections for gameplay and navigation;
- Nanite render sections where the target supports them;
- full-resolution non-Nanite fallback sections for supported render targets.

Compiled sections are derived output. Their identity includes canonical terrain
input, the normalized producer contract, adapter/compiler fingerprint, shared
definition layout, and build policy. An unchanged Apply and builder run must
reuse unchanged sections and write no geography packages.

Compiled sections are runtime-only, so an Editor world never loads them. It
draws transient MeshPartition preview sections, which the editor builds
asynchronously from the base actors after they load and register with the
partition. Editor tools learn whether terrain is drawn from the adapter's
evidence subject, never by searching for compiled sections or the runtime
terrain role. The role on compiled-section descriptors serves tools that read
descriptors without loading actors.

The adapter suppresses its tagged source actors' Editor-only primitives in Game
worlds, including PIE and Simulate. Native Editor-only flags strip authoring data
from cooked targets but do not alone prevent drawing after PIE duplication. The
partition checks existing sources at BeginPlay and listens to the owning world's
post-registration event for streamed sources; EndPlay removes that listener.
Editor visibility and compiled render/collision components remain unchanged.
This runtime presentation correction does not require new terrain geometry or
canonical compilation.

The terrain channel ABI is semantic at the ProjectWorld boundary and private at
the adapter boundary. Canonical names describe only facts their derivation
proves. The current terrain surface uses `ground` and `hydro_transition`; slope
alone must not be promoted to a factual geological class such as `rock`.

Generated Landscape is not a supported producer, fallback, migration route, or
parallel terrain authority. City17 remains separately authored Landscape
content under its own plugin. Its continued existence does not authorize
Landscape code in the generated-world pipeline.

## Unreal native reuse

ALIS owns geographic policy, deterministic canonical input, identity,
provenance, dirty scope, orchestration, and acceptance. Unreal owns engine
geometry, assets, rendering, partitioning, serialization, and streaming.

| Need | Native owner | Project boundary |
|---|---|---|
| Projected coordinates | GeoReferencing | ProjectWorld supplies authenticated CRS and origin data and verifies placement error. |
| Terrain realization | MeshPartition | ProjectWorldMeshTerrain adapts canonical cells and owns the shared definition and channel layout. |
| Polygon and mesh operations | GeometryCore and GeometryAlgorithms | ProjectWorld keeps canonical geometry engine-independent and uses native editor geometry only during realization. |
| Persistent meshes | MeshDescription and StaticMesh | Editor realization builds saved assets; packaged runtime never regenerates them. |
| Spatial residency | World Partition and OFPA | ProjectWorld maps stable generated ownership to spatial actors and audits the result. |
| Repeated vegetation | HISM | The admitted producer keeps deterministic cell-local placement authority. |

Blueprint Geometry Script is not a core dependency. Experimental Water does not
own canonical or realization identity. MeshPartition is isolated behind the
replaceable ProjectWorldMeshTerrain adapter rather than exposed across
ProjectWorld.

PCG is an optional future consumer, not an admitted generated-terrain producer or
MeshPartition deformation authority. Native PCG spatial types and partitioned
generation are capabilities to evaluate at that future boundary. A layout intent
may request a bounded canonical correction against an explicit terrain revision;
final placement must consume the resulting canonical surface. Realized child
meshes must not feed hidden height edits back into Terrain. A single writer alone
does not establish acyclic dependencies. The generic influence adapter is not
implemented by this policy, and Landscape edit tools do not change the selected
Mesh Terrain representation.

## World Partition and locality

Each realized world has one minimal persistent World Partition map plus spatial
generated actors. Runtime partition settings are map-owned and profile-driven.
When a realization profile declares a runtime profile ID, the apply/validate
wrapper requires that exact runtime profile before any content transaction.
Changing only a runtime profile must preserve canonical cells, generated-layer
manifests, terrain producer input, and geography package bytes.

Runtime route actors keep stable grid-and-role identity across accepted runtime
profiles. ProjectWorld may update runtime policy in place, but it removes a
route actor only when runtime realization is absent or the canonical grid no
longer owns that role.

Terrain locality is canonical-cell based:

- a bounded canonical terrain change dirties only affected terrain cells and
  declared dependants;
- a Water geometry or fitted-surface change dirties the intersecting final
  terrain cells and their dependants;
- a same-path material content change dirties ProjectMaterial authority, not
  terrain geography;
- a runtime-grid change does not rebuild MeshPartition sections;
- removal uses the union of current and previously accepted owned units.

Water, roads, building massing, vegetation, and gameplay placement keep their
existing cell- or object-local producers. They depend on the neutral terrain
contract and must not inspect MeshPartition internals.

HLOD is disabled for the generated territories. No generated HLOD layer, actor,
proxy mesh, simplified mesh, or companion package may appear. Nanite is used for
compatible opaque generated meshes. Water remains a persistent non-Nanite
StaticMesh because its admitted shading path is not a Mesh Terrain or HLOD
fallback.

## Generated authority and transactions

The generated map is a serialized projection, never an editable source of
truth. Apply reads an authenticated canonical bundle and realization profile,
preflights the complete layer graph, then mutates through the existing snapshot,
journal, rollback, manifest, and active-set transaction.

Every generated layer owns an exact artifact root and manifest. External actor
or object packages belong to a layer only when the commandlet names each exact
file under the confined map roots. Tags and filename prefixes do not establish
durable ownership.

An unchanged operation preserves map packages, actors, compiled sections,
manifests, and active scope identity. A rejected operation restores the exact
prior files, including prior absence. Authored roots remain byte-identical
across Apply, reconstruction, rollback, and Delete.

Generated-package no-op is decided from deterministic semantic input and output
identity before serialization. Unreal package byte stability is not used as the
semantic no-op definition.

## Runtime and performance acceptance

Native navigation data must conservatively contain the actual standing
character capsule. The project supported-agent configuration is owned by
[DefaultEngine.ini](../../../../Config/DefaultEngine.ini). Crouch clearance is
a separate movement state; a successful native single-agent lookup does not
prove standing clearance. `Runtime.NavigationAgentConfiguration` checks loaded
configuration, an actual capsule and taller-capsule refusal/restoration. The
saved-scene fixture additionally checks the actual possessed character.

`Project.World.Realization.Constructed.NeighborhoodPawnNavigation` isolates
navigation verification from long walking campaigns. It consumes an explicitly
hash-bound grouped fixture, reloads its saved meshes and checks the actual
possessed character and capsule contacts before querying native path-corridor
detail. Paths connect projected source waypoints; this is not coverage of every
source-axis position. Physical support removal and declared connector removal
exercise separate refusal paths, including real lower Ground beneath the decks.
Restoration rebuilds navigation and rechecks the saved physical source. Reuse
walking evidence only while its consumed geometry and character remain unchanged;
city, streaming, rendering and packaged acceptance retain their own boundaries.

Changing supported-agent settings invalidates runtime acceptance. Map-owned
navigation also requires the map producer's output revision and ordinary
reconciliation before accepting existing saved maps; a configuration edit alone
does not refresh generated authority. Terrain triangles and materials do not
change merely because the navigation agent changes.
The map verification projection observes the actual navigation agent identity,
dimensions and runtime-generation mode. A stale map with matching class and tile
size must still differ when its clearance or generation behavior changes.
It also observes each native resolution tier and the active contour
approximation settings; deprecated scalar settings are not evidence of their
effective runtime values.

Full map Apply owns explicit navigation reconciliation before configuring its
territory domain. It reuses one exact stock Recast actor only after checking
persistent internal ownership, the live supported agent and the configured
resolution tiers. Accepted cell widths are rematched through the native tile
property event; lawful larger tiles survive. Changed settings require actual
native registration postconditions and invalidation of the old generated field.
An unchanged accepted actor is reused without dirtying the map. Generic data
resolution and gameplay checks remain strict and do not perform this repair.
Conflicting ownership or inconsistent registered-agent bookkeeping refuses;
the surrounding World transaction owns recovery after a failed mutation.
Native map loading may retire failed-registration actors before Apply, so live
repair evidence alone does not establish a serialized migration result.

The acceptance route is product-first:

```text
default game entry
    -> menu experience selection
    -> ProjectLoading travel
    -> production GameMode and possessed character
    -> generated terrain collision and navigation
    -> centre to edge to centre streaming
```

A direct map open, Editor fly-through, or synthetic pawn is diagnostic only.
The packaged route authenticates the selected experience, map, runtime profile,
player, generated terrain owner, collision, interaction, unload, and reload.

Static partition audit and packaged telemetry measure different properties.
Static audit verifies actor bounds, external packages, canonical ownership,
runtime mapping, references, Data Layers, representation policy, and HLOD
absence. Packaged telemetry verifies actual streaming completion, failures,
frame time, memory, and product behavior.

The product performance gate can opt into `-ProjectWorldNativeSteady` in a
packaged Development run. After the accepted product route, it waits for
streaming completion plus 60 settled frames, then collects exactly 600 frames
at the current player location without a screenshot or CSV capture. The
existing native engine performance consumer supplies Frame, Game, Render,
GPU, and RHI timings; the frame p95 is compared with the existing 16.67 ms
budget. GPU timing is engine-reported and can be inferred rather than directly
measured by hardware. Missing or non-discriminating GPU samples reject the measurement.
ProjectTexture prewarm and cache timing remain evidence owned by ProjectTexture,
not dependencies of the World gate.

Topology and runtime-grid tuning reopen only when the same accepted package and
hardware envelope shows a reproducible regression. A material appearance task
does not authorize terrain topology changes. World Streaming Insights and debug
draw commands are diagnostic tools, not acceptance authority.

For a frame-time tail, follow the task or fence that releases each wait,
including work queued in earlier frames. Use Unreal Insights task IDs and
match D3D12 fence values within their queue and submission lifetime. Compare
CPU submission, GPU work timestamps, and interrupt completion to distinguish
queue delay from execution time. Compare with a nearby smooth frame.
For a graphics-queue backlog, use the GPU breadcrumbs to count preceding
frames and compare their per-frame pass costs. Use complete GPU frame scopes
for that comparison so partial frames and nested pass totals do not inflate
the result.
To distinguish CPU work from time spent ready or blocked on Windows, record
WPR CPU scheduling alongside the Unreal trace of the same process. Match by
process, OS thread ID, and the shared performance-counter clock. Verify that
the ETL contains context switches and ready events with zero event loss.
Keep the Windows recording CPU-only when Unreal already captures the queue
and fence dependency. Add a targeted GPU scheduling capture for a specific
unresolved OS-level queue interval.

In UE 5.8, `BuildHZB` can appear under either primitive occlusion mode.
Check `SubmitHZB` and
`STAT_MapHZBResults` for the HZB primitive path and
`GPUBound_WaitingForGPUForOcclusionQueries_SeeGPUTrack` for hardware-query
waits. Include HZB map/readback time when evaluating the replacement path.
Measure frame percentiles separately on untraced, repeated routes with
the same cooked payload and presentation. Sample host load during each route.
Use [release performance triage](../../../../scripts/ue/package/README.md#triage-a-packaged-performance-miss)
to decide whether a packaged miss warrants a trace.
The current 1440p product-performance route requires offscreen rendering to
avoid monitor-size clamping. Offscreen Slate renders to a texture, while the
visible viewport uses the D3D12 swap chain and its presentation path. Qualify
a visible route with fresh measurements at its required realized resolution.
Keep the complete measured frame durations inside the declared route window.

## Editor workflow and verification

Use the project wrappers; do not repair generated packages manually.

```powershell
# Apply or validate generated authority through the documented world wrapper.
Get-Content scripts/ue/world/README.md

# Build the Editor target.
.\scripts\ue\standalone\build.ps1

# Run one exact automation test during iteration.
.\scripts\ue\test\unit\iterate.ps1 -TestFilter <exact-test-name>
```

The command and receipt owner for realization, recovery, manifest validation,
partition audit, packaged runtime proof, and durable authority audit is
[Canonical World Realization](../../../../scripts/ue/world/README.md). Test
depth and gate escalation are owned by
[World pipeline layers](../../../../docs/testing/world_pipeline_layers.md).

Useful native diagnostics include `wp.Editor.DumpActorDescs`,
`wp.Runtime.DumpStreamingSources`, and the `wp.Runtime.ToggleDraw*` family.
Diagnostic output does not replace the applicable static, commandlet, packaged,
or authority receipt.

For visible pop-in, align the player viewport frames with the effective source
pose, cell load and activation events. HashSet queries the shape and range
against each cell's `GetStreamingBounds()`. The nominal grid box can give a
different entry point. Velocity contribution, when enabled, sorts cells that
intersect the source. For a range comparison, capture residency and frame cost
outside screenshot readback windows as well as the visual arrival.

Extra range can improve aerial arrival while increasing activated cells and
memory on foot. Measure both modes before selecting wider coverage. If the
street view gains nothing, test a native flight-only source for any future
coverage change. Judge haze against the same activation events. It softens
the distant transition while the native cell still owns visibility and
collision. A local fog volume needs to cover the silhouette at the first
visible activation frame to justify testing a timed fade.

The [constructed-surface streaming diagnostic](../Source/ProjectWorldEditor/Private/Tests/ProjectWorldConstructedPawnPIETest.cpp)
uses saved/reopened OFPA geometry, native PIE and the selected project pawn.
Near/unloaded/returned actor and capsule-contact measurements are qualified by
an always-loaded collision control. Its synthetic grid and saved StaticMeshes
establish that scene's streaming lifecycle; production MeshPartition terrain,
experience loading, cooked residency and performance require their own proof.

Disposable map and native external-actor/object package roots must resolve to
scratch before saving. Their physical mount directories stay disjoint to avoid
AssetRegistry aliases. Native PIE shutdown precedes owned map/package teardown.

Cold Editor map loading must restore the partition's MeshPartitionEditorComponent
and produce drawn preview sections. A compiled gameplay readiness result does not
prove that Editor path. If previews are absent, inspect the adapter's PostLoad and
PostActorCreated restoration and owning-world availability before regenerating
terrain. Restoration requires an owning world and excludes Game worlds; the absence of
a world during an earlier callback is not evidence that saved geometry is stale.

## Scope boundaries

- ProjectWorld remains producer-neutral and cannot include MeshPartition or
  ProjectMaterialEditor dependencies.
- ProjectWorldMeshTerrain contains the complete MeshPartition-specific adapter.
- ProjectMaterial owns richer terrain appearance and its generated material
  authority; appearance work is independent of geography regeneration.
- ProjectWorldData owns concrete Kazan and Manhattan profiles and generated
  assets.
- City17 owns its authored Landscape and any City17-specific material repair.
- A future terrain producer replaces the registered tuple and passes the same
  locality, transaction, cook, packaged-runtime, and authority gates. It does
  not coexist as a fallback writer.

Official engine references:
[World Partition](https://dev.epicgames.com/documentation/en-us/unreal-engine/world-partition-in-unreal-engine),
[Mesh Partition Definition](https://dev.epicgames.com/documentation/unreal-engine/mesh-partition-definition-in-unreal-engine), and
[Builder commandlets](https://dev.epicgames.com/documentation/en-us/unreal-engine/world-partition-builder-commandlet-reference).
