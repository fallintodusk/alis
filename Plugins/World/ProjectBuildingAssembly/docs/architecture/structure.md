# Modular building prototype

## Boundary

The runtime module expands an admitted rectangular layout into grouped mesh instances.
The editor qualifies the kit and the site before World publishes the compact fitted inputs.
Wall, window, floor and roof roles reference accepted ProjectMesh resources.
The [standing assembly contract](../decision_record.md) owns the accepted product
direction and production admission requirements.

The Runtime module subscribes through [ProjectMessaging](../../../../Foundation/ProjectMessaging/README.md)
and reconciles available-cell revisions through the public World cell feed.
It reads the snapshot after subscription and periodically revisits it to
recover missed notices. The cell feed is the input boundary for building
planning and realization.

## Parts

| Part | Owner |
|---|---|
| Portable layout and near realization | [Runtime planner](../../Source/ProjectBuildingAssembly/Public/ProjectBuildingAssemblyPlan.h) and [near component](../../Source/ProjectBuildingAssembly/Private/ProjectBuildingProximityComponent.cpp) |
| Kit qualification and isolated preview | [Editor module](../../Source/ProjectBuildingAssemblyEditor/README.md) |
| Original procedural test kit and schema | [Data](../../Data/README.md) |
| Portable and source-bound native verification | [Tests](../../Tests/README.md) |

The [consumption view](diagrams/main.md) owns the relationship graph. The World
adapter uses public canonical types and the physical triangle surface. Assembly
does not depend on ProjectWorld. Concrete editor composition follows the project
[dependency rules](../../../../../docs/architecture/plugin_rules.md).

## Invariants

Runtime, editor and host tests use the same layout implementation.
Its closed dimensions and capacities refuse without a partial
plan. Floors meet adjacent walls; a bounded foundation spans the admitted Terrain
extrema. The shell stays within the supplied volume. World checks the full entrance
approach against mapped obstacles, protected content and final ground. Assembly
keeps the existing doorway when its measured rise fits the 45 cm walking step.
For a higher threshold it sizes two treads from the shared floor module if ground,
grade and instance limits allow. The World producer excludes only admitted sites
from its massing. A known obstruction keeps that site's massing. Missing required
evidence stops the operation before publication. Window modules are open frames.

World qualifies a complete inscribed rectangle against the source volume and
physical Terrain triangles, including total coverage and height extrema. It
refuses unsupported shapes, missing support, excessive support span, explicit
civil grades, authored selection and unresolved Water overlap. It performs no
Terrain edits. Building overlap classification precedes selected massing exclusion;
the selection and kit identities stay separate.

Native reuse compares the admitted mesh references, instance/component transforms,
material, collision configuration and generated ownership. A stale tag cannot establish a
no-op. A replacement is staged and checked before the previous owned actor is
removed. An unowned feature-associated actor refuses replacement.

The World buildings producer can consume this component through its opt-in
selection contract. World owns selected external actors and remaining blockouts in one layer
transaction. Each enrolled site exposes a World-owned visual prism and compact
fitting parameters through the cell feed. Native PCG requests detail at 35 m
and cleans up past 52.5 m from the site bounds. Assembly loads shared meshes
on demand and registers transient ISMs. The visible World prism guards entry
from activation until Assembly confirms the matching revision, render resources
and query shapes. Occupied detail supplies a footprint-sized activation source
to World Partition. Once the last pawn leaves, normal proximity cleanup and
spatial unloading can proceed. ProjectMesh owns the shared mesh packages.
Concrete city/package admission, general footprint decomposition,
multivolume buildings and Terrain grading require their own bounded work.

The current kit reader deliberately qualifies the original test kit against a
small 10 x 10 x 6 m probe. It is not general asset intake: a kit that only fits a
different building can refuse there. General kit admission remains a separate
extension. The World selection document is bounded to five supported buildings;
the registered lifecycle fixture exercises one, then three.
Kit-only preparation reclassifies remaining massing to verify its unchanged
identity. Actual assembly writes follow the existing per-cell dirty plan and
unchanged shared module packages are reused. This does not claim sparse total
validation I/O or a general incremental compiler.

## Terrain influence boundary

Epic's [PCG city example](https://dev.epicgames.com/documentation/unreal-engine/city-sample-pcg-for-unreal-engine)
demonstrates staged mesh terrain and object generation. Its
[Landscape Patch system](https://dev.epicgames.com/documentation/en-us/unreal-engine/landscape-patch-system)
modifies Landscape heightmaps, which is a different realization backend.
Neither is an alternate Mesh Terrain writer here. A future generator needing
Terrain adaptation must submit qualified intent to the existing canonical owner,
then consume the resulting final support. This prototype instead reports a bounded
support refusal; it provides no influence API or hidden correction loop.
The [UE 5.9 facade comparison](../../Tests/README.md#native-pcg-facade-comparison)
qualifies native PCG shape grammar against the planner's occupied facade runs.
Persistent editor realization uses the direct instancing path.
