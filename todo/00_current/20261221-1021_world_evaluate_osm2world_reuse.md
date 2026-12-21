# ALIS migration to OSM2World

**Status:** REVIEW REQUIRED

**Scope.** This task records the ALIS migration investigation and outstanding decisions. The [maintainer proposal](../../tools/World/osm2world_migration.md) gives the public comparison, technical questions and adoption criteria. Current production ownership remains unchanged.

**What we know.** In a [local ALIS test](#building-input-and-height-controls), a four-level building lost one floor before any OSM2World integration. We inspected [master and the experimental terrain branch](#branches-and-scope) separately. We ran ALIS checks but have not run a matched Java conversion. No upstream change or production migration has been agreed.

## Contents

- [1. Ownership](#1-ownership) / [2. Building contract](#2-building-contract) / [3. Accuracy](#3-accuracy)
- [4. Provenance](#4-provenance) / [5. Incremental regeneration](#5-incremental-regeneration) / [6. Collaboration](#6-collaboration)
- [Transfer decisions](#proposed-transfer-decisions), [retirement rule](#proposed-sequence-and-retirement-rule) and [examples](#examples-and-success-criteria)
- [Scope and decisions](#authority-register), [source evidence](#verified-evidence), [pipeline comparison](#current-architecture-and-source-of-truth) and [Kazan sample](#selected-kazan-data)
- [Module dimensions](#modular-building-layout), [building controls](#building-input-and-height-controls), [water solver](#water-solver-evidence) and [accuracy limits](#source-choice-tolerances-and-corrections)
- [Evaluation plan](#implementation-tasks), [verification](#test-first-and-verification-plan), [documentation](#documentation-plan) and [review record](#review-record)

## Migration priorities and evidence

**First comparison, pending approval.** Use the [same complete local file](#building-input-and-height-controls) for both projects. Compare source tags, the ALIS result and each [Java scene](#java-scene-access) before checking exports. Check which step first loses information. Test a flat site first. Terrain, water and changes across tiles belong to a later comparison. Keep each working ALIS calculation until its replacement passes the [retirement checks](#proposed-sequence-and-retirement-rule).

### 1. Ownership

Today [ALIS prepares buildings and water](../../tools/World/CanonicalCompilation/app/features.py#L137-L183) and [Unreal fits local assets](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L242-L301). On the terrain branch [OSM2World resolves surfaces, attachments and elevations](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/O2WConverterImpl.java#L158-L216) before delivering a scene to outputs. If every engine interprets tags and infers geometry again, two consumers can put the same door at different heights.

**Proposed division of work**

```mermaid
flowchart TD
    A["Adapters supply OSM data, measurements and source references"] --> C
    B["Project supplies allowed sources, constraints and parameters"] --> C
    C["OSM2World checks evidence and applies geographic corrections"]
    C --> D["OSM2World resolves terrain, objects and their relationships"]
    D --> E["Shared scene with dimensions, placements and provenance"]
    E --> F["ALIS uses local assets, streaming, collision and interaction"]
    E --> G["Other consumers use the same resolved layout"]
```

Start with the existing [JVM library](https://osm2world.org/docs/library-jvm/). ALIS retains source admission, local gameplay changes and acceptance checks. Compare one entrance in two consumers. Both should recover the same opening and supporting surface without repeating geographic calculations.

### 2. Building contract

**Required for nearby buildings.** [ALIS groups reusable components](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Private/ProjectBuildingProximityComponent.cpp#L124-L147) on supported rectangular sites. The [planner](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Private/ProjectBuildingAssemblyPlan.cpp#L23-L75) currently infers floor count from height. In the [10 m test](#building-input-and-height-controls), it planned three floors for both three and four mapped levels. The [Kazan sample](#selected-kazan-data) has 30,117 of 30,191 building heights based on levels or defaults. The number of incorrect buildings is unknown.

OSM2World already has [per-part levels](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java#L40-L68) and [places windows](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java#L496-L517). The [accepted wall elements](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/WallSurface.java#L54-L60) are private in the inspected terrain path. Whether the public scene or an export exposes equivalent data remains open.

**Possible contribution after the building comparison.** Compare [generated and mapped openings](#modular-building-layout) on a rotated wall. Recover each [module's shape, dimensions and placement](#modular-building-layout), including the parent part and level. If only access is missing, discuss access to the accepted placements before they become triangles. If the scene already suffices, fix the ALIS mapping. A whole-building mesh alone cannot replace modular assembly up close. Other capabilities can migrate independently.

### 3. Accuracy

#### 3.1 Complete geographic objects

[ALIS selection](../../tools/World/SourceIngestion/app/osm_selection.py#L96-L120) retained a pond's far bank outside the requested box when it existed in the local file. With a missing outer way, [one of two ponds disappeared](#geographic-object-evidence). [GeoDesk follows outside members](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/main/java/org/osm2world/osm/creation/GeodeskReader.java#L118-L144) for [selected multipolygons](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/main/java/org/osm2world/osm/creation/GeodeskReader.java#L195-L198), with a limit on nesting. [Issue 221](https://github.com/tordanik/OSM2World/issues/221) concerns the Overpass downloader.

**Preserve** the full members of selected objects and check parent building roles separately. Offer the [two-pond test](#geographic-object-evidence) for Overpass. An unavailable member should be reported. The local file comparison can proceed independently.

#### 3.2 Elevation coverage and fallback

[ALIS checks valid pixels](../../tools/World/SourceIngestion/app/raster_mosaic.py#L71-L86) and [conflicting overlaps](../../tools/World/SourceIngestion/app/raster_mosaic.py#L171-L195) across configured rasters. In a synthetic test it accepted 50 valid zero-valued pixels and rejected a [two-pixel gap](#two-concrete-upstream-checks). The mosaic step uses only the configured inputs. OSM2World's [existing fallback](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/TerrainEleDataSourceWithFallback.java#L29-L75) can stop at 95 percent coverage by bounds. That percentage says nothing about accuracy at a particular entrance.

**Test** a missing sample under a doorway, then a valid zero at the same point. Try an allowed, compatible second source for missing data. Identify estimates or unresolved gaps if none works. Propose a stricter coverage option only if current inputs and settings cannot meet that need.

#### 3.3 Physical relationships and source reliability

- **Foundations.** [ALIS tests the fitted footprint](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L92-L129). [Terrain outline sampling](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/ClusterEleCalculator.java#L98-L105) can miss a high point inside it. Hold four corners at 100 m and raise the center to 104 m. Check if [resolved surface triangles](#java-scene-access) already let a consumer detect the obstruction.
- **Water.** [ALIS fits supported river reaches](../../tools/World/CanonicalCompilation/app/water.py#L34-L65) to suppress noisy uphill steps. OSM2World [declares water constraints](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/WaterModule.java#L111-L120), but the [default terrain calculation](#water-solver-evidence) reads a different interface. Compare lake and river elevations on a known slope before attributing a visible defect to that path.
- **Roads.** The [ALIS bridge calculation](../../tools/World/CanonicalCompilation/refinement/app/road_elevation.py#L128-L144) requires evidence that a crossing is raised. Use [OSM2World attachment cases](#examples-and-success-criteria) to check that raising the deck leaves the ground underneath intact. A roof measurement can establish roof height and still be unsuitable for the ground at the door. [Choose evidence by property](#source-choice-tolerances-and-corrections) before ranking compatible sources. We have no calibrated rule for ranking all sources or setting one tolerance for all surfaces.

#### 3.4 Geographic corrections

[ALIS admits supplementary ground data](../../tools/World/SourceIngestion/supplemental/app/ground.py#L163-L201) with its coordinate system, vertical datum and processing history. Separately, [ALIS dry terrain patches](../../tools/World/CanonicalCompilation/refinement/app/authored_terrain.py#L25-L82) apply an authored height change within a radius and require a provenance reference. The [replay test](../../tools/World/CanonicalCompilation/tests/test_authored_terrain.py#L54-L73) changed four nodes, left the base grid and water records intact and reproduced the result. Losing the correction or applying it twice can move the ground under an entrance.

**Required ownership.** Adapters supply measurements, references, constraints and parameters. OSM2World should resolve conflicting evidence, apply geographic corrections once and recompute affected relationships. Gameplay edits stay local. The [terrain source interface](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/TerrainEleDataSource.java#L9-L32) supplies elevation data. We have not verified automatic reconciliation of measurements in either pipeline.

**Test** a surveyed change beside a doorway. Repeating the conversion must preserve the corrected ground and entrance height. Removing the observation must restore the baseline. Trace the chosen value and leave unrelated ground unchanged. If support would become invalid, report the conflict. ALIS already [rejects conflicting road support](../../tools/World/CanonicalCompilation/refinement/app/authored_terrain.py#L84-L94). General correction of arbitrary coordinates exceeds the demonstrated ALIS patch behavior.

#### 3.5 Continuity across tiles and levels of detail

[ALIS checks neighboring heights and masks](../../tools/World/CanonicalCompilation/app/validation.py#L10-L34). Its [ground refinement](../../tools/World/CanonicalCompilation/refinement/ground_resolution.py#L26-L41) shared all 16 edge vertices in a [fine and coarse pair](../../tools/World/CanonicalCompilation/tests/test_ground_resolution.py#L26-L43). This covers adjacent terrain patches at different sampling densities. Runtime switching remains unverified.

OSM2World's [normal partition](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/surfaces/SurfacePartitionUtil.java#L199-L216) shares boundary vertices within a surface. If that fails, the [logged fallback](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/surfaces/SurfacePartitionUtil.java#L122-L130) uses [subtraction without that guarantee](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/surfaces/SurfacePartitionUtil.java#L331-L336). Neither path proves continuity between separate conversions. The [terrain roadmap](https://osm2world.org/blog/2026/06/03/ptf-roadmap-2026-osm-3d-terrain/) identifies continuity as a goal.

**Test** an entrance and a bank across two neighboring tiles, then convert the combined area. Record which partition path ran. Compare edge positions, heights and support at two detail levels. A crack or moving threshold would block adoption for that use. Neither project has demonstrated this entire case.

### 4. Provenance

[ALIS height rules](../../tools/World/CanonicalCompilation/app/adapters.py#L51-L83) distinguish mapped heights, estimates from levels and defaults. An [authored height](../../tools/World/CanonicalCompilation/app/buildings.py#L259-L275) has a separate basis for a single volume. OSM2World can [export IDs and tags](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/output/gltf/GltfOutput.java#L640-L650). Those fields alone cannot explain which estimate or correction produced a final value.

**Test** a mapped 12 m height beside an inferred 12 m height. Apply a local height override and remove it. Verify the source, rule and part identity at each step. Otherwise a later import can treat a default as measured or lose an authored decision. Ask for missing information only after checking the scene.

### 5. Incremental regeneration

[ALIS tracks changed sources and groups](../../tools/World/CanonicalCompilation/app/pipeline.py#L439-L467). Given a changed feature ID, a [two-cell test](../../tools/World/CanonicalCompilation/tests/test_canonical_compilation.py#L459-L489) rebuilt the old and new feature cells and processed no terrain cells. [Water dependencies](../../tools/World/CanonicalCompilation/app/water_terrain_dependencies.py#L5-L33) identify samples used in fitting. A [terrain edit](../../tools/World/CanonicalCompilation/tests/test_water_terrain_dependencies.py#L42-L117) refitted affected water while preserving a remote lake. [Shared water preparation](#alternatives-considered) still runs. The OSM2World CLI [caches scenes](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/desktop/src/main/java/org/osm2world/console/commands/ConvertCommand.java#L89-L128). We found no equivalent cross-run change operation in the inspected paths.

**Preserve** local reuse until the same edit matches a clean build, including the old location, neighboring cells and unchanged features. Measure actual work and time separately. A stale river or a duplicate building fails the comparison even if generation is faster. A universal scheduler is outside the initial proposal.

### 6. Collaboration

[ALIS already separates site data from asset assembly](../../Plugins/World/ProjectBuildingAssembly/docs/decision_record.md#L7-L30). We want to avoid maintaining a second geographic solver or depending on an unmerged fork. The [OSM2World contribution guide](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/CONTRIBUTING.md#L41-L44) asks for early discussion of larger changes. The following questions concern a possible partnership. They are separate from the technical trial.

#### Upstream alignment

Use the [collaboration questions](../../tools/World/osm2world_migration.md#6-collaboration) to establish scope, ownership of generic decomposition, handling of different defaults, branch, acceptance tests and maintenance. Record what the maintainers accept, decline or leave open before substantial joint development. Keep local policies in ALIS and production independent of unmerged forks. The [building comparison](#building-input-and-height-controls) can proceed independently under Q1.

## Proposed transfer decisions

**For ALIS.** Track one decision for each [migration check](#migration-priorities-and-evidence). Identify what can move unchanged, what needs adaptation and what still requires the existing ALIS owner. A useful upstream contribution can be independent of migration.

| Group | Proposed disposition | Responsibility and limit |
|---|---|---|
| A. Adopt upstream | Compare existing capabilities before adding local rules. | OSM interpretation, building parts, roof and facade geometry, material tags, road networks and vegetation. Retire only equivalent local work. For a solver ALIS lacks, count avoided future work separately. |
| B. Improve shared reconstruction | Isolate a failing case against an existing ALIS capability. | Propose the smallest shared change that closes the demonstrated gap. Keep territory-specific values, asset references and product thresholds outside generic algorithms. |
| C. Investigate together | Neither inspected path establishes the full result. | Coherent terrain, foundation, entrance, pavement and bank geometry across tiles. Check whether the [modular building layout](#modular-building-layout) can be reused across renderers. Inferred rooms for unmapped buildings need separate demand and explicit provenance. |
| D. Keep with the consumer | Preserve platform execution and local choices. | Unreal asset manufacture, cooking, streaming, collision registration, navigation, interaction, saves and replication. ALIS selects source pins, authored changes and acceptance limits. The platform should be able to consume physical geometry without reinterpreting OSM. |

### Proposed sequence and retirement rule

1. **Inventory.** Use A-D per responsibility. Separate the reusable calculation, local policy and native behavior even when they share one source file.
2. **Demonstrate.** Pair one small failure with a valid control. A connected building, sloping approach and riverbank should reveal which component first loses alignment. Preserve the same source evidence for each comparison.
3. **If an upstream change is needed.** Use the [alignment questions](#upstream-alignment) before committing to shared work. Offer original portable tests first. Check redistribution rights before sharing any code or data. No external action is authorized here.
4. **Verify the shared result.** Prefer the existing scene and output paths. Check whether two independent consumers can identify the same objects, relationships, supporting surfaces, provenance and unresolved gaps. Consider an interface extension only for demonstrated missing information.
5. **Retire one duplicate at a time after separate approval.** Require a pinned upstream revision, equivalent or better behavior on positive and negative controls, representative Kazan and Manhattan evidence for affected roles, and the applicable Unreal acceptance checks. Name the exact local calculation to delete and its remaining consumers. Remove it with the verified migration. If parity, rights or adoption fails, retain the current owner. Do not maintain a permanent second solver.

## Ideas beyond migration

Preserve the working behaviors in [points 1-6](#migration-priorities-and-evidence) first. General provider catalogs, calibrated trust scores, arbitrary coordinate edits, property histories for the entire scene and a cross-project change scheduler would expand the scope. [Local tag experiments](https://osm2world.org/docs/mapping/) and [interactive preview](https://osm2world.org/blog/2025/09/24/ptf-roadmap-2025-osm-3d-edit/) provide existing ways to explore a concrete need.

The [Overpass case](#geographic-object-evidence) is a separate, optional contribution. It does not block ALIS migration.

## Examples and success criteria

These are proposed comparisons. The linked upstream tests show the starting behavior their assertions cover. They have not been executed in this investigation.

| Change or use case | Evidence today | What would demonstrate an improvement |
|---|---|---|
| Raise a roof with a lamp and sign attached. Compare with an isolated roof. | [Roof, lamp and sign fixture](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/test/resources/recursiveAttachmentTest.osm). The [recursive attachment test](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/test/java/org/osm2world/O2WConverterImplTest.java) checks sign height. The converter orders attachments within a run. | The supported objects follow the roof where appropriate. A detached object stays put. Compare with a fresh conversion, including which surface each object chose. A building-only update can miss dependent objects. |
| Move a doorway connected to a bridge or footway. | The same suite checks level alignment in `testBridgeBetweenBuildings` and `testRoadBetweenEntrances`. | Check old and new endpoints, path grade, clearance and attached furniture. Preserve unrelated geometry. Report an impossible connection instead of treating every visually plausible join as traversable. |
| Change the ground inside a foundation while keeping all outline vertices fixed. | [Cluster elevation](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/ClusterEleCalculator.java#L98) samples ring vertices for lowest contact. [ALIS support checks](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L93-L129) intersect the whole fitted footprint with final terrain triangles. | A physical consumer can discover a hollow, high spot or missing coverage even when the building's base remains unchanged. A visual consumer may accept an approximation. Test a flat control and a blocked entrance too. |
| Add indoor mapping, then hide the detailed building. | [BuildingPart](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java) requests ground removal for a grounded part with an interior. [Surface tests](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/test/java/org/osm2world/world/modules/SurfaceAreaModuleTest.java) check road subtraction at segment centers. | Identify which surface replaces the removed ground. A game must keep support or block access while the replacement is unavailable. Test both directions. This is a risk scenario, not a reproduced hole. |
| Edit one terrain sample next to water across a tile edge. | [ALIS dependency tests](../../tools/World/CanonicalCompilation/tests/test_water_terrain_dependencies.py) distinguish samples used for fitting water from later terrain changes. | Recompute affected water and shoreline geometry across the seam. Preserve a remote lake and changes below consumed precision. Compare both tiles with the same area converted together. |
| Change only a texture, then change a material property that affects geometry. | [Scene](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/scene/Scene.java) can serve multiple outputs. A mesh cache alone cannot establish what an edit affects. | The first edit preserves geography. The second follows actual geometry dependencies. Compare output correctness and time separately. |

## Goal

Migrate existing geographic reconstruction one responsibility at a time, preserving the behavior ALIS depends on. Identify verified OSM2World gaps separately from opportunities to add new functionality.

## Authority register

D3-D5 describe the ALIS use case. D12 sets the order of work. D13-D14 define the building requirements. D15 assigns geographic corrections. The [broader ideas](#ideas-beyond-migration) remain hypotheses. Neither the migration priority nor the comparisons commit upstream to a design.

### Operator decisions

- **D1** Investigate the existing pipeline and OSM2World, including terrain, buildings, texture tags, other map features, relative strengths, integration and possible upstream work. Produce one evidence-backed todo before implementation. Reason: reduce duplicate development and assess a broader refocus. Source: operator, 2026-12-21.
- **D2** Compare the pipelines before deciding whether a universal interface is needed. Reason: not stated. Source: operator, 2026-12-21.
- **D3** Target one OSM2World interface for supported reconstruction data across platforms. Platforms focus on rendering and interaction. Reason: avoid repeating reconstruction in each project. Source: operator, 2026-12-21.
- **D4** Recheck upstream, record evidence and propose improvements at architecture level with examples before detailed code changes. Reason: understand the full picture first. Source: operator, 2026-12-21.
- **D5** Aim to move reusable ALIS reconstruction work into OSM2World so platforms can consume a well-aligned reconstructed world. Separate what ALIS has from what upstream needs. Reason: avoid repeated reconstruction work across projects. Source: operator, 2026-12-21.
- **D12** Prioritize migration of existing ALIS functionality. Evaluate improvements beyond current ALIS capabilities afterwards. Keep the comparison near the top of this task, separate from a short upstream message. Reason: avoid overloading the initial discussion. Source: operator, 2026-12-21.
- **D13** Target reusable building components with complete dimensions and placements from OSM2World so platforms can render repeated elements at city scale. Reason: avoid reconstructing each facade independently in each engine. Source: operator, 2026-12-21.
- **D14** Require modular assembly for nearby generated buildings. Engines control how they render and optimize those components. A simplified whole building is an option at distance. Reason: allow engines to reuse components at city scale. Source: operator, 2026-12-21.
- **D15** OSM2World should evaluate and apply geographic corrections. External adapters supply observations, constraints and parameters. Reason: not stated. Source: operator, 2026-12-21.

### Operator gates

- **Q1 [OPEN - BLOCKING]** Approve the isolated comparison in A1? Gates execution only. The paused building work has its own explicit GO.
- **Q2 [OPEN - NON-BLOCKING]** If the historical input stays unavailable, should a separately identified contemporary Kazan sample be commissioned? Default to A2.
- **Q3 [OPEN - BLOCKING]** Should a future comparison include the connected entrance, terrain and water cases beyond A1? Gates the expanded trial only. This discussion requires no execution decision.

### Working assumptions

- **A1 [ACTIVE]** Compare direct tags, the ALIS canonical result and the stock public Java scene on one complete positive-ID fixture. Compare exports separately to localize any lost information. No production changes.
- **A2 [ACTIVE]** Use paired fixtures first. Limit city claims to authenticated inputs.
- **A3 [REJECTED by evidence]** An OSM export alone supplies all terrain heights, textures and building interiors. See the elevation, style and indoor paths below.

## Non-goals

No change to the paused building plan or production authority. No detailed implementation design, external communication or assumption that upstream accepts the target. Q1 and Q3 govern later experiments.

## Verified evidence

### Branches and scope

Rechecked upstream on 2026-12-21. [Master](https://github.com/tordanik/OSM2World/tree/8a1c17e6a25f5238ca532c9460f69401151b4fd7) and [terrain](https://github.com/tordanik/OSM2World/tree/32ca9bd23470e7d3b395481185e2a4881aed8ef7) are complete parallel revisions of one repository. OSM-3D-Terrain is the funded project name. Branch layout does not define component ownership.

- In an upstream checkout, `git merge-base 8a1c17e 32ca9bd` gives `342e386` (May 22). `git rev-list --left-right --count 8a1c17e...32ca9bd` gives 90 master-only and 122 terrain-only commits. `git diff --shortstat 8a1c17e...32ca9bd` gives 267 changed files from the common ancestor. The earlier 373-file tip comparison included divergence on both sides.
- The [first terrain-only change](https://github.com/tordanik/OSM2World/commit/5e9bbf853bf816d3e1921825061cd72a0dba14d9) decouples elevation data from projection. Its date matches the roadmap announcement. Isolating a large rewrite is a plausible explanation. No maintainer statement establishing the branching motive, merge date or permanent split was found.
- [Fractional roof levels](https://github.com/tordanik/OSM2World/commit/d33e27e340c711d38058e227c3e0a3fe1c727e6f) illustrate the risk of assuming parity. [Terrain's height estimate](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java#L172) still parses integer levels there. The master-only export-level experiment below also cannot be transferred unchanged. [Terrain config](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/conversion/O2WConfig.java) exposes ID and tag export but lacks master's `exportLevels` setting.
- The [December 14 CI run](https://github.com/tordanik/OSM2World/actions/runs/49267437069) failed at the Maven build step. This does not identify a terrain defect. Use separate pinned comparisons. No assumption of merge readiness.

### What the terrain branch already owns

| Stage | Verified mechanism | Boundary still worth testing |
|---|---|---|
| Selection and conversion | [JVM converter](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/main/java/org/osm2world/O2WConverter.java) accepts an OSM reader or MapData. [Conversion](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/O2WConverterImpl.java) selects an ordered list with `excludeWorldModule`. [WorldCreator](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/creation/WorldCreator.java) applies modules to shared MapData and then calculates network information. | Modules already exist. Their [contract](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/creation/WorldModule.java) adds representations to shared elements. Exclusion alone cannot guarantee an independently valid subset. |
| Terrain controls | [SurfaceAreaModule](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/SurfaceAreaModule.java#L61) checks `createTerrain` for empty surface areas. [Elevation sources](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/TerrainEleDataUtil.java) select HGT or Terrarium tiles including PMTiles. | Hiding empty terrain and disabling elevation are distinct. Verify whether building-only consumers still get the ground context they requested. |
| Joint resolution | [Conversion order](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/O2WConverterImpl.java#L165) assigns surface claims, partitions overlaps, interpolates terrain, attaches connectors and solves elevations. [Partitioning](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/surfaces/SurfacePartitionUtil.java) normally shares boundary vertices and resolves priority. The [fallback](#35-continuity-across-tiles-and-levels-of-detail) loses that guarantee. Equal priority and area can depend on order. | Test reordered inputs and neighboring tiles. A shared boundary in one run does not establish a seam guarantee between runs. |
| Dependencies and conflicts | [Building](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/Building.java#L130) ties the base to entrance levels. Attachment ordering waits on compatible objects and can warn and proceed during a cycle. [Cluster logic](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/ConnectorCluster.java) can warn and ignore contradictory relationships. | Distinguish a valid result from a best-effort resolution. A simple directed acyclic graph cannot express every mutual physical constraint without grouping the coupled solve. |
| Consumers | [Scene](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/scene/Scene.java) exposes projection, map data, typed objects and meshes. [Output](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/output/Output.java) consumes a scene. [ProgressListener](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/conversion/ProgressListener.java) reports phases and estimated progress. | Start with the [existing library path](https://osm2world.org/docs/library/). Progress reports do not identify changed features or guarantee a consistent revision. Do not equate library access with portable export fidelity. |
| Reuse | [CLI](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/desktop/src/main/java/org/osm2world/console/commands/ConvertCommand.java#L89) caches scenes by reader view, config files and options. Scene caches meshes by config. [Procedural objects](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/data/CachingProceduralWorldObject.java) cache results with LOD checks. | Found no public cross-run operation in the inspected JVM converter and core scene that accepts a changed feature set and returns its affected results. These caches and in-run attachment ordering solve narrower problems. No performance shortfall measured. |

### Upstream issues and ALIS controls

**Missing river.** In [the Baltimore investigation](https://github.com/tordanik/OSM2World/issues/217#issuecomment-2056070615), the maintainer restored the Patapsco River by supplying missing members of relation 6403751. The separate [desktop download report](https://github.com/tordanik/OSM2World/issues/221) was open on 2026-12-21 and gives the exact bounds. The [desktop action](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/desktop/src/main/java/org/osm2world/viewer/control/actions/DownloadOverpassAction.java#L38) uses the bounding-box query. Both [master reader](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/osm/creation/OverpassReader.java#L29-L32) and [terrain reader](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/osm/creation/OverpassReader.java#L29-L32) find relations from selected ways without fetching every way belonging to those relations. This establishes a selection gap before water geometry is built.

**Existing upstream precedent.** The [GeoDesk reader](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/main/java/org/osm2world/osm/creation/GeodeskReader.java#L118-L144) expands selected relations and retrieves the nodes of their ways. Its [selection rule](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/main/java/org/osm2world/osm/creation/GeodeskReader.java#L195-L198) uses the [relevant tags](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/osm/ruleset/HardcodedRuleset.java#L115-L132), including `natural=water`. This is a local database lookup. A remote query has a different cost. The [Overpass bounding-box test](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/test/java/org/osm2world/osm/creation/OverpassReaderTest.java#L13-L28) skips its live request and checks only nonempty collections. An offline test should distinguish a complete response from one missing the far way, even when both contain nodes, ways and relations. Checking a canned response alone cannot prove what the server returns for a query. Verify retrieval separately before claiming a fix.

**Local reproduction of the boundary case.** Select `r/natural=water` within longitude and latitude 0.999 to 1.005 from a complete PBF. Relation 20 is a square from 1.000 to 1.010 on each axis. Way 10 forms three sides. Way 11 forms the northern edge entirely outside the selection. ALIS retained both ways, four nodes and one closed multipolygon. Removing way 11 from the source produced one missing way in `osmium check-refs -r` and `empty_osm_membership` from selection. The selector can lose an incomplete candidate before reference validation. This test used local data and did not replay the live Baltimore download.

**Buildings on slopes.** [Issue 235](https://github.com/tordanik/OSM2World/issues/235) reports overlapping buildings. The [foundation comparison](#examples-and-success-criteria) isolates a narrower question. With four 100 m corners and a 104 m interior terrain vertex, the outline minimum stays at 100 m. Triangle intersections can reveal the 104 m maximum within a supported rectangle. This is a geometric distinction. The cause of the reported overlap remains unverified.

### Geographic object evidence

**What is duplicated?** OSM2World already has the [GeoDesk policy for out-of-bounds members](https://github.com/tordanik/OSM2World/commit/db48b0dc7fe90b43ce95c0114c3f5ac039ce3544). ALIS uses existing Osmium and GDAL tools for a similar purpose on a local PBF. The [ALIS adapter](../../tools/World/SourceIngestion/app/adapters.py#L318-L357) also records source identity, applies project filters and prepares building relationships. Replacing those responsibilities with GeoDesk has not been demonstrated. A general object loader would duplicate work. The valuable contribution is one testable guarantee for the built-in Overpass download.

**Why a pond can vanish.** The [Overpass manual](https://dev.overpass-api.de/overpass-doc/en/full_data/osm_types.html) distinguishes finding parent relations from fetching their members. The [query](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/osm/creation/OverpassReader.java#L29-L32) can find a relation via an in-box way without asking for the other ways of that relation. The [ring builder](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_data/creation/MultipolygonAreaBuilder.java#L154-L179) needs those ways. The [converter](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_data/creation/OSMToMapDataConverter.java#L185-L219) skips the area on a missing entity. A [later warning](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_data/creation/OSMToMapDataConverter.java#L367-L377) can identify missing members but cannot restore the area. This is a source trace, without a new Java or live Baltimore run.

**Affected paths.** The [CLI](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/desktop/src/main/java/org/osm2world/console/commands/mixins/InputOptions.java#L50-L66) and desktop can both use the same reader. [Reader dispatch](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/osm/creation/OSMDataReaderView.java#L55-L67) passes an explicit query through separately. The [tile overload](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/osm/creation/OSMDataReader.java#L23-L29) delegates to bounds. Check both automatic routes and preserve caller-supplied queries. On 2026-12-21 the pinned branch tips still matched upstream. Issue 221 was open with no comments. Neither the three open pull requests nor a targeted search for Overpass, multipolygon or 221 revealed a pending fix. Unpublished work remains unknown.

**ALIS counterexample.** Repeated the local [selection](../../tools/World/SourceIngestion/app/osm_selection.py#L80-L125) check with two water relations using the previous square and selection box. Insert node 5 at longitude 1.005, latitude 1.010 exclusively on way 11. Add a separate rectangular pond 21 with closed way 12 inside the box at longitudes 0.9992 to 0.9996 and latitudes 1.001 to 1.002. Select `r/natural=water`. These are one-off tests of the selector, separate from final ingestion or rendering.

| Source case | Observed selection | What to check upstream |
|---|---|---|
| Both ponds complete | Both polygons, three ways and nine nodes including the outside-only node | Assert the IDs, roles and closed water areas. Counts of nonempty collections cannot catch the loss. |
| Remove way 11, leave the reference | The source reference check found one missing way. ALIS selection succeeded with pond 21 alone. The absent candidate never reached validation of selected IDs. | Track relation 20 from discovery. Recover way 11 and its nodes when available, otherwise identify the missing member and preserve pond 21. |
| Remove node 5 only | Source check found one missing node. Selection failed at `close_selected_references`. | Checking way IDs alone misses missing coordinates. |
| Complete input, box entirely inside pond 20 from 1.002 to 1.004 on each axis | ALIS found pond 20 using its assembled geometry. | Handle discovery separately. Fetching members cannot help if the initial query never found the relation. |

**Optional contribution for issue 221**

1. Offer the two-pond test on issue 221. Confirm whether anyone is working on it. Use complete input as the expected result. The offline test must exercise the reader's requests and output, since feeding a completed response directly to a parser would hide a faulty query.
2. If useful, offer a focused fix for selected, relevant multipolygons. Compare selective expansion in the initial query with a bounded request for missing IDs. Track extra bytes and requests. Avoid expanding route and administrative relations indiscriminately. Keep the original display bounds. Exercise an unavailable member and a failed request separately because the [current I/O handler](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/osm/creation/OverpassReader.java#L58-L72) can return empty data after logging an error.
3. Before claiming a fix, compare the Baltimore example with complete data for the same revision and verify both area construction and visible water. Record the version, bounds, returned IDs and transfer cost. Leave objects with no discoverable boundary, broader reader changes and ALIS migration outside this initial offer.

### Two concrete upstream checks

1. **Elevation coordinates.** The [USGS guide, pp. 10-11](https://lpdaac.usgs.gov/documents/179/SRTM_User_Guide_V3.pdf#page=10) places 1,201 posts over 1,200 intervals with shared edges. Both [master](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_elevation/creation/SRTMData.java) and [terrain](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/SRTMDataSource.java#L135) use `(index + 0.5) / 1201`. The implied offset at index zero is 1.499 arcseconds, zero at index 600. Adjacent [test tiles](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/test/resources/srtm) contain the same 1,433 m sample on their shared southern corner, verified by reading big-endian signed shorts. [Existing assertions](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/test/java/org/osm2world/map_elevation/creation/SRTMDataSourceTest.java) check nonempty results. Reproduce coordinates at a corner, center and seam before proposing a correction. This is arithmetic and fixture evidence, not a measured scene displacement.
2. **Partial coverage.** [Fallback selection](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/TerrainEleDataSourceWithFallback.java#L39-L46) can accept summed grid bounds at 95 percent. A gap at a doorway can survive that criterion. [Interpolation](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/O2WConverterImpl.java#L510) can use zero when a source is absent or empty. In an ALIS control, two adjacent zero-valued rasters covered 25 by 2 cells. [Mask validation](../../tools/World/SourceIngestion/app/raster_mosaic.py#L71-L86) accepted all 50 cells. Moving the right raster's western edge from column 12 to 13 while keeping the resolution and outer bounds fixed left 48 valid cells and raised `raster_coverage_gap`. A 96 percent share of requested area can pass the upstream threshold. Grid bounds and valid pixel counts are different measures. The code proves that the threshold alone cannot guarantee coverage. The effect on an actual upstream scene remains unmeasured.

### Source choice, tolerances and corrections

These are proposed responsibilities for discussion. The following limits belong to distinct decisions.

**Who fills a gap?** The project chooses the area, allowed sources in priority order and required fidelity. A reader returns samples, locations, height reference and missing values. OSM2World can request the extra area needed by a feature, check compatibility and choose among the allowed sources. Its [terrain URL list](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/TerrainEleDataUtil.java#L24-L43) already chains fallbacks. A preview could keep the 95 percent shortcut. For a required foundation or bank, check every needed location even when the shortcut passes. Try compatible alternatives for gaps, then report any estimate or unresolved location. The [Kazan inputs](../../Plugins/World/ProjectWorldData/Data/Profiles/SourceIngestion/kazan_territory_v1.source.json#L87-L150) are adjacent Copernicus tiles. [ALIS joins the configured tiles](../../tools/World/SourceIngestion/app/raster_mosaic.py#L224-L267) and rejects internal gaps. It does not search for another provider.

**Which height is trustworthy?** [Copernicus GLO-30](https://dataspace.copernicus.eu/explore-data/data-collections/copernicus-contributing-missions/collections-description/COP-DEM) includes structures and vegetation. Its published 90 percent errors are below 4 m vertically and 6 m horizontally in absolute terms. Relative vertical error is below 2 m on slopes up to 20 percent and below 4 m on steeper ground. These statistics cannot certify bare ground at a door. The [original test kit](../../Plugins/World/ProjectBuildingAssembly/Data/Kits/original_test_v1.json#L12) allows 0.5 m from minimum to maximum modeled support height. The [Kazan census test](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/Tests/ProjectWorldBuildingKazanProfile.cpp#L57) expects a 1 m kit. Neither is a satellite accuracy limit. Before choosing local tolerances, compare independent ground measurements at entrances and over footprints, grouped by source, slope and urban cover. Record errors in absolute height and local height differences separately. Keep accuracy unknown where no reference exists.

**When should the generator smooth water?** [Kazan's settings](../../Plugins/World/ProjectWorldData/Data/Profiles/CanonicalCompilation/kazan_territory_v1.compile.json#L106-L125) sample every 30 m, filter up to five samples and prevent downstream rises. [USGS surface treatment guidance](https://www.usgs.gov/ngp-standards-and-specifications/lidar-base-specification-digital-elevation-model-surface) supports such cartographic treatment. [Hydraulic jumps](https://www.usbr.gov/tsc/techreferences/hydraulics_lab/pubs/PAP/PAP-0116.pdf#page=10) can produce real local rises. Copernicus already edits water. Keep repeatable smoothing in shared reconstruction, respect known structures and retain the original values and correction sizes. Use separate dated observations for local exceptions. Test an isolated spike and a real spillway before setting any numeric correction limit. Photographs can help identify structures. Surveyed levels or gauges with a known height reference are better evidence for elevation.

**Why was a value chosen?** The [terrain glTF exporter](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/output/gltf/GltfOutput.java#L640-L650) can include OSM IDs and tags. Those alone cannot identify the rule or external measurement that determined a final height. Check whether the scene already exposes this. For unresolved cases, propose keeping the value, its source reference and revision, the rule or override and any uncertainty. Store shared input references once.

**Which results changed?** The [CLI scene cache](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/desktop/src/main/java/org/osm2world/console/commands/ConvertCommand.java#L89-L128) reuses scenes. In the inspected paths no general operation was found that compares revisions and identifies affected features. First compare sources, rules and overrides, then trace which results used them, including old and new neighbors of moved or deleted objects. Compare a partial rebuild with a fresh conversion before proposing broader infrastructure. The ALIS water example below still requires shared preparation.

**Source selection requires a working elevation calculation.** The terrain branch already has a [source interface](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/TerrainEleDataSource.java) and [configuration-based selection](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/O2WConverterImpl.java#L180). The [default interpolator](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/conversion/O2WConfig.java#L572-L580) returns zero. The [converter](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/O2WConverterImpl.java#L507-L529) skips reading sites when that interpolator is active. Check the slope under flat and elevation-enabled settings. A configured URL alone cannot establish that its data reached the scene.

**How to rank evidence.** Prefer suitable measurements for the property in question. A surveyed road height can establish the road level. A satellite surface can include the roof. An accurate roof observation is still unsuitable for ground under a house. Keep the [ground and deck distinction](../../tools/World/CanonicalCompilation/terrain_refinement.md#raster-ground-construction). Apply a confidence ranking only among compatible observations. Protect known facts, adjust estimates within stated limits, and report conflicts that cannot be resolved. No universal trust score or adjustment radius has been calibrated.

**What ALIS already supports.** Its [correction selection policy](../../tools/World/CanonicalCompilation/terrain_refinement.md#correction-selection-policy) scopes adjustments to a demonstrated need. [Authored terrain](../../tools/World/CanonicalCompilation/terrain_refinement.md#authored-dry-terrain) accepts bounded height patches and rejects feature overrides in that operation. A [bridge candidate](../../tools/World/CanonicalCompilation/terrain_refinement.md#road-elevation-candidates) models deck endpoints using assumptions. Separately, a [building height override](../../tools/World/CanonicalCompilation/tests/test_canonical_compilation.py#L344-L396) targets a single effective volume. General trust rules and coordinate overrides would extend beyond those cases. Keep an observation separate from a design choice. A designer moving an entrance for gameplay must not change the geographic reference shared with other consumers.

### Water solver evidence

**Terrain revision 32ca9bd.** [Waterway](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/WaterModule.java#L111-L120) requests a nonpositive incline when no incline tag is present. [Water](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/WaterModule.java#L285-L292) requests equal elevations. Both use `defineEleConstraints`. The [converter](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/O2WConverterImpl.java#L187-L205) invokes the [configured calculator](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/conversion/O2WConfig.java#L374-L382), which defaults to [ClusterEleCalculator](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/ClusterEleCalculator.java#L37-L47). [ConnectorCluster](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/ConnectorCluster.java#L65-L80) reads `getEleRelations`. The [default implementation](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/data/WorldObject.java#L82-L95) returns an empty collection. Neither water class supplies relations, and no caller dispatching the old constraint hook was found in the default path. Selecting the old constraint calculator by name falls back to the cluster calculator. The effect on water geometry remains unmeasured.

**Master revision 8a1c17e.** [The default](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/conversion/O2WConfig.java#L385-L392) is BridgeTunnelEleCalculator. With the optional [constraint calculator](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_elevation/creation/ConstraintEleCalculator.java#L41-L56) the converter calls the hook. Its simple enforcer implements [equal elevation](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_elevation/creation/SimpleEleConstraintEnforcer.java#L59-L83) and leaves [incline enforcement empty](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_elevation/creation/SimpleEleConstraintEnforcer.java#L135-L138). Record the actual calculator per run.

**Q3 controls.** Verify a known nonzero terrain slope first. Then measure a lake on uneven ground, a downhill stream without an incline tag and with one uphill elevation spike, and a [Bulak-style polygon and flow axis](../../Plugins/World/ProjectWorldData/Data/Profiles/CanonicalCompilation/kazan_territory_v1.compile.json#L89-L125). The terrain branch [can omit a contained line's Waterway representation](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/WaterModule.java#L55-L94). Record the surviving objects, lake height range, signed differences along the stream and the polygon surface at axis stations. Compare with the ALIS profile and a flat control. A flat input or missing line cannot establish enforcement. These upstream runs remain pending.

### What is actually running

At ALIS `4b20d395fcfeb9c0ca61002abcc13ecf4c6ca4e1` the tree was clean. The current task `20261112-1332_world_extend_building_assembly.md` is paused before packaged Insights attribution. Its early planner description is historical. The [runtime architecture](../../Plugins/World/ProjectBuildingAssembly/docs/architecture/structure.md) and [detail component](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Private/ProjectBuildingProximityComponent.cpp) already have PCG demand, transient instances and revision-specific readiness including physics bodies.

The [packaged comparison](../../Plugins/World/ProjectBuildingAssembly/Tests/README.md#december-2026-packaged-comparison) reports both massing and detail meeting the resident target on four of six visits. This is inherited Development evidence. It does not isolate a cause or establish city or Shipping capacity. The [Kazan bank overlap](../../docs/testing/world_iteration_benchmarks.md#ue-59-baseline) and Terrain adaptation also remain separate. A different mesh generator has no demonstrated effect on those gates.

### Selected Kazan data

Recounted the [selected refinement](../../Plugins/World/ProjectWorldData/Data/Canonical/kazan_territory_v1/active.json) after checking ZIP SHA-256 `542cbfcda76ec86ac416ca865f69c5096d0e6fb0cb3d0eb4f4df6ab66af9ea15`. Read all 210 `canonical/features/` JSON shards, asserted unique building feature IDs and counted logical attributes once per ID. Other feature records numbered 32,973 roads, 1,899 land cover, 1,475 foliage points, 478 vegetation areas and 115 water.

| Question | Count out of 30,191 logical buildings | Interpretation |
|---|---:|---|
| What supplied the top height? | 74 source-derived, 13,294 inferred from levels, 16,823 procedural defaults | A different default can improve appearance without adding observations. Individual volumes have 99 source-derived tops. |
| Which geometry survived? | 29,520 outline only, 231 complete parts, 440 outline fallbacks | Prioritize the 440 for disagreement analysis. The fallback includes invalid vertical ranges. It does not identify 440 errors. |
| Where could a scene import lose structure? | 1,681 intersect multiple cells. 68 logical buildings contain 69 effective volumes with holes. | All 30,766 selected volumes are MultiPolygon. Count each building once even if multiple volumes have holes. |
| What survives as attributes? | 13,330 with levels, zero with logical roof shape or facade material keys | Canonical coverage cannot measure raw OSM tag prevalence. |

Count rings within each polygon. The old expression counted vertices of a solid Polygon as rings. It failed on the [10 m square fixture](../../tools/World/CanonicalCompilation/tests/test_building_volumes.py#L90-L97). The [compiler handles both shapes](../../tools/World/CanonicalCompilation/app/buildings.py#L24-L33), so this correction belongs in the census. The selected bundle's count is unchanged.

<details>
<summary>Reproduce the Kazan counts from the selected ALIS archive</summary>

Run from the repository root with Python 3.11 or later and assertions enabled. This checks the pinned selection and reads one JSON shard at a time.

```python
from collections import Counter
import hashlib, json, pathlib, zipfile

def has_hole(geometry):
    shape, coords = geometry["type"], geometry["coordinates"]
    if shape == "Polygon":
        return len(coords) > 1
    if shape == "MultiPolygon":
        return any(len(polygon) > 1 for polygon in coords)
    raise ValueError(f"Unexpected effective volume geometry: {shape}")

outer = [[0, 0], [10, 0], [10, 10], [0, 10], [0, 0]]
inner = [[2, 2], [2, 4], [4, 4], [4, 2], [2, 2]]
other = [[20, 0], [30, 0], [30, 10], [20, 10], [20, 0]]
for rings, expected in (([outer], False), ([outer, inner], True)):
    assert has_hole({"type": "Polygon", "coordinates": rings}) == expected
    assert has_hole({"type": "MultiPolygon", "coordinates": [[other], rings]}) == expected

p = pathlib.Path("Plugins/World/ProjectWorldData/Data/Canonical/kazan_territory_v1")
b = json.loads((p / "active.json").read_bytes())["selected_refinement"]["bundle"]
with (p / b["path"]).open("rb") as source:
    digest = hashlib.file_digest(source, "sha256").hexdigest()
assert digest == b["sha256"] == "542cbfcda76ec86ac416ca865f69c5096d0e6fb0cb3d0eb4f4df6ab66af9ea15"
classes, keys, selections, heights = Counter(), Counter(), Counter(), Counter()
types, volume_heights, ids = Counter(), Counter(), set()
crossing = holed_sites = holed_volumes = 0
with zipfile.ZipFile(p / b["path"]) as z:
    names = [n for n in z.namelist() if n.startswith("canonical/features/") and n.endswith(".json")]
    for name in names:
        for x in json.loads(z.read(name))["features"]:
            classes[x["feature_class"]] += 1
            if x["feature_class"] != "building":
                continue
            assert x["feature_id"] not in ids
            ids.add(x["feature_id"])
            crossing += len(x["intersecting_cell_ids"]) > 1
            a = x["attributes"]
            keys.update(a.keys())
            selections[a["volume_selection"]] += 1
            heights[a["height_basis"]] += 1
            count = 0
            for v in a["effective_volumes"]:
                types[v["geometry"]["type"]] += 1
                volume_heights[v["height_basis"]] += 1
                count += has_hole(v["geometry"])
            holed_volumes += count
            holed_sites += count > 0
print(len(names), classes, keys, selections, heights)
print(types, volume_heights, crossing, holed_sites, holed_volumes)
assert (len(names), len(ids), crossing, holed_sites, holed_volumes) == (210, 30191, 1681, 68, 69)
assert types == {"MultiPolygon": 30766}
assert heights == {"source-derived": 74, "inferred_from_levels": 13294, "procedural_default": 16823}
```

</details>

The [source profile](../../Plugins/World/ProjectWorldData/Data/Profiles/SourceIngestion/kazan_territory_v1.source.json) pins Geofabrik Volga 2026-08-02. On 2026-12-21 the PBF was absent at the expected cache location and a filename search in both configured archives found no copy. HEAD and a bounded range GET following the pinned redirect ended in HTTP 404. This limits historical replay. Follow [existing retention](../../tools/World/SourceIngestion/retention/README.md) for recovery. No change of date or reconstruction from triangles can prove historical tag coverage.

### Direct comparison at the attribute boundary

Inspected [OSM2World commit 8a1c17e](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/README.md) ([0.5.0-SNAPSHOT](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/pom.xml)). The [numbered download](https://osm2world.org/download/) lists 0.4.0. Do not assume feature parity.

- Parsed the relation tags of [mp_two_outer_roof.osm](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/test/resources/mp_two_outer_roof.osm) and called ALIS [`_building_attributes`](../../tools/World/CanonicalCompilation/app/adapters.py). Its output equaled the output for just `building=yes` and `height=15`. The 7 m hipped roof disappeared. Adding brick facade and red roof tags changed nothing. Changing height to 16 changed the output. This isolates what the adapter discards.
- Upstream [`testMultipleOuters`](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/test/java/org/osm2world/world/modules/building/BuildingModuleTest.java) checks one building and roof material presence, without checking exact ridge geometry. [Level tests](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/test/java/org/osm2world/world/modules/building/LevelAndHeightDataTest.java) cover raised levels and indoor numbering. Source inspection only. No upstream build, render, ingest or performance comparison was run.
- Ran `python -B -m unittest tools.World.CanonicalCompilation.tests.test_building_volumes`. All ten [ALIS tests](../../tools/World/CanonicalCompilation/tests/test_building_volumes.py) passed, including incomplete coverage, explicit precedence, raised parts, input order and cross-cell identity. These tests do not measure facade fidelity.

### Building input and height controls

**One complete source for A1.** The upstream roof example above is a tag-only probe. Its `relation/-218` fails the [ALIS identity check](../../tools/World/CanonicalCompilation/app/adapters.py#L11-L48) with `source_identity_invalid`. Create one local synthetic PBF with positive IDs for all primitives. Include the five plain buildings below, a hipped roof with a hole, and a separate outline split into two adjacent ground-level parts with two and four levels. Keep all way nodes, relation members, roles, and the parent `type=building` relation. Give the same full file and hash to ALIS and both pinned readers. Run `osmium check-refs -r <fixture.osm.pbf>` and check the expected IDs and roles separately. A missing parent can leave valid child references. For each variant, record a separate hash and compare the same bytes across readers. Change only one variable at a time. Reverse the normalized input order separately from swapping levels between part IDs.

**ALIS decoder scope.** Feed that file to [decode_sources](../../tools/World/SourceIngestion/app/adapters.py#L468-L482) with local fixture metadata. Match the source ID across the profile, file map and snapshot ledger. Supply a fixture snapshot ID. Use the `geofabrik_osm` adapter, filters `nwr/building` and `nwr/building:part`, and an EPSG:4326 longitude-latitude bounding box covering the cases. Let [resolved_area](../../tools/World/SourceIngestion/app/profiles.py#L21-L32) compute its fingerprint. Include one closed administrative boundary relation with a complete outer way, `type=boundary`, `boundary=administrative` and `ref=ALIS_TEST`. Set `area.demonstration_boundary` to an area ID and `osm_filter=r/ref=ALIS_TEST`. Check the expected boundary ID before building compilation. This exercises local decoding and building preparation. It excludes provider acquisition, full profile and ledger admission, terrain and Unreal.

**Decoder control.** Three disposable PBF variants of the [crossing fixture](../../Plugins/World/ProjectWorldTestData/Data/Fixtures/Provider/synthetic_multipolygon/crossing_building.osm) passed reference checks. Zero matching boundaries gave `empty_decode`, one produced feature and boundary shards, and two gave `ambiguous_boundary` in the [decoder](../../tools/World/SourceIngestion/app/adapters.py#L363-L379). The [selection-only test](../../tools/World/SourceIngestion/tests/test_source_ingestion_integration.py#L90-L115) bypasses this requirement.

**Why the selected PBF is insufficient.** The [ingestion adapter](../../tools/World/SourceIngestion/app/adapters.py#L332-L358) obtains [building roles](../../tools/World/SourceIngestion/app/osm_building_relations.py#L39-L66) separately from the original source. In an isolated local check using the Kazan filters, relation 90 identified way 10 as outline and ways 11 and 12 as parts. All three ways survived selection. Reading roles from the original PBF returned all three memberships. Reading them from the selected PBF returned none. If inputs diverge, stop the comparison before attributing a difference to reconstruction.

**Height comparison.** Use isolated `building=yes` rectangles with flat roofs, no raised base, no parts and no other height tags. [OSM levels](https://wiki.openstreetmap.org/wiki/Key:building:levels) count above-ground floors excluding roof levels. Preserve the count independently of height. The [ALIS adapter](../../tools/World/CanonicalCompilation/app/adapters.py#L51-L83) was executed. Both pinned revisions have the same generic defaults in [master](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/world/modules/building/BuildingDefaults.java#L43-L49) and [terrain](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingDefaults.java#L43-L49). The [height calculation](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java#L126-L202) adds zero roof height for this case. Java values are predictions from source.

| Additional tags | ALIS top and basis | ALIS logical levels | ALIS planned floors | OSM2World predicted top |
|---|---|---|---|---|
| `building:levels=4` | 12 m inferred | 4 | 4 | 10 m |
| `height=10`, `building:levels=4` | 10 m explicit | 4 | **3** | 10 m |
| `height=10`, `building:levels=3` | 10 m explicit | 3 | 3 | 10 m |
| None | 9 m default | Absent | 3 | 7.5 m |
| `height=12` | 12 m explicit | Absent | 4 | 12 m |

Report height above base separately from ground elevation. Compare each part, then the [tallest selected ALIS volume](../../tools/World/CanonicalCompilation/app/buildings.py#L462-L486). Record differences by basis and effect on [modular fitting](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L289-L301). A changed default is a policy difference. Preserve the existing policy until an alternative is justified. Never report a computed value as mapped.

**Existing ALIS loss.** [Building preparation](../../tools/World/CanonicalCompilation/app/buildings.py#L466-L488) retains levels on the logical record for a single part but omits them from effective volumes. The [native reader](../../Plugins/World/ProjectWorld/Source/ProjectWorldEditor/Private/ProjectWorldCanonicalBundle.cpp#L824-L859) reads volume heights. [Assembly](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L291-L299) passes height alone for vertical layout. The [ALIS planner](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Private/ProjectBuildingAssemblyPlan.cpp#L23-L75) rounds height divided by kit floor height. Both 10 m cases therefore give three floors. This loss occurs without OSM2World.

```mermaid
flowchart TD
    A["Building A, 10 m and 4 mapped levels"] --> C["Volume A, 10 m, no level count"]
    B["Building B, 10 m and 3 mapped levels"] --> D["Volume B, 10 m, no level count"]
    C --> E["ALIS planner rounds 10 m divided by 3 m"]
    D --> E
    E --> F["A loses one floor and ends up with 3"]
    E --> G["B keeps its 3 floors"]
```

**Diagnostic scope.** A local probe used [normalized fixture helpers](../../tools/World/CanonicalCompilation/tests/test_building_volumes.py#L18-L91) to prepare the five cases. It passed each volume height directly to the production C++ planner for a 10 m square, zero support span and the [3 m kit setting](../../Plugins/World/ProjectBuildingAssembly/Data/Kits/original_test_v1.json#L5-L15). The 12 m and 10 m cases produced 84 and 63 instances respectively. A separate 7.5 m input produced three floors. These probes bypassed Unreal.

**Mixed parts.** The normalized control used relation 90, outline way 1 and two 5 m by 10 m halves. With two levels on way 2 and four on way 3, preparation selected both parts at 6 m and 12 m. The logical record paired two levels with 12 m. [Sorted part IDs](../../tools/World/CanonicalCompilation/app/buildings.py#L435-L456) determine the first attributes, while maximum height determines the top. Reversing input order changed nothing. Swapping the counts between IDs yielded four logical levels at the same top. Match levels, height and their sources by part ID. Never copy the logical count to all volumes. Stop this control at canonical data, scene and export because [ALIS fitting](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L242-L256) refuses multiple volumes.

For both four-level controls, trace the raw count, [resolved above-ground levels](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java#L40-L68), height basis and final floor count separately. Check where the count first changes or disappears. Require four planned floors for each and three for the 10 m three-level control. Preserve the mapped 10 m in both explicit cases. If the scene provides both values, address any later loss in the consumer mapping before requesting an upstream change.

### Java scene access

Use the existing offline library before designing any new format. On terrain, follow [Scene.getWorldObjects](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/scene/Scene.java#L62-L71) to [Building.getParts](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/Building.java#L162-L165). Inspect [part polygon, source element and entrances](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L497-L555) and [levelStructure](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L64-L70) with [height accessors](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java#L403-L436). Compare the same objects in the export to distinguish interpretation from export loss. Record availability separately for master.

Under Q3, inspect [world object surface claims](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/data/WorldObject.java#L150-L158) and [SurfaceClaim.getTriangulationXYZ](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/surfaces/SurfaceClaim.java#L255-L264) after partitioning and elevation assignment. Check that the selected triangles belong to the supporting surface in the correct frame and cover the full footprint. Ground can be removed under [indoor parts](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L505-L512). Retain ALIS coverage and entrance validation until proven equivalent. No JVM is needed in Unreal for this comparison.

## Current architecture and source of truth

ALIS flows from [admission](../../tools/World/SourceIngestion/README.md) through [canonical compilation](../../tools/World/CanonicalCompilation/README.md) to [World realization](../../scripts/ue/world/README.md) and the [site and Assembly split](../../Plugins/World/ProjectWorld/docs/territory_contract.md#building-geometry-authority-split). OSM2World flows from [OSM input](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/main/java/org/osm2world/osm/creation/OSMFileReader.java) through [map conversion](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_data/creation/OSMToMapDataConverter.java), [modules, elevation and attachment](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/O2WConverterImpl.java) to a [Scene](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/scene/Scene.java) and exporters. The overlap is largest between map interpretation and visual geometry.

**The following table compares ALIS with master at 8a1c17e.** Read it with the [terrain branch changes](#what-the-terrain-branch-already-owns). Retention here describes the current baseline until a replacement is proven. It does not assign permanent ownership.

| Responsibility | ALIS today | OSM2World at the inspected revision | Architectural judgment |
|---|---|---|---|
| Input and context | [Selection](../../tools/World/SourceIngestion/app/osm_selection.py) and [relations](../../tools/World/SourceIngestion/app/osm_building_relations.py) retain references and roles. [Normalization](../../tools/World/SourceIngestion/app/adapters.py) keeps properties for admitted records. Profile filters omit dedicated indoor, railway and furniture selection. | Builds connected map elements and overlaps. Its modules can only see supplied context. | Share the same original OSM slice for diagnostics. A normalized polygon list cannot stand in for every node, way and relation. Keep source checks, rights and identity with ALIS. |
| Terrain | [Elevation sources](../../tools/World/SourceIngestion/elevation_sources.md) distinguish Copernicus DSM from ground. [Final surface](../../tools/World/CanonicalCompilation/app/terrain_surface.py) accounts for water and patches. UE support depends on actual triangles. | [Config](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/conversion/O2WConfig.java) defaults to ZeroInterpolator. The converter can read separate SRTM tiles with projection and interpolation configured. Missing data or no sites can lead to zero interpolation before further elevation calculations. [Building](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/world/modules/building/Building.java) uses minimum outline connector elevation. | ALIS owns ground and support. OSM2World can illustrate relative placement. Never substitute connector minima for foundation coverage or treat zero as a measurement. |
| Footprints, parts and height | [Logical compiler](../../tools/World/CanonicalCompilation/app/buildings.py) uses relation roles, unique containment, coverage tolerance and vertical validity. Incomplete parts give way to a valid outline. Top basis follows tallest volume. Other attributes can describe the first selected part. | Building uses relation or geometric association. In one MapArea branch a part-area sum below 90% and residual area above 10% can add the outline alongside parts. [LevelAndHeightData](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java) resolves richer level and roof cases. | Compare disagreements, especially partial coverage and stacked parts. Keep ALIS ownership and fallback. Test upstream level logic before writing more inference. |
| Roofs, openings and interiors | [Native reader](../../Plugins/World/ProjectWorld/Source/ProjectWorldEditor/Private/ProjectWorldCanonicalBundle.cpp) reads volume geometry, source IDs and heights but omits class, level and basis fields there. [Planner](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Public/ProjectBuildingAssemblyPlan.h) exposes four part roles for rectangular fits. | [BuildingPart](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java), [roof selection](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/world/modules/building/roof/Roof.java) and [ExteriorBuildingWall](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java) interpret shape, windows and defaults. [Indoor construction](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/world/modules/building/indoor/BuildingPartInterior.java) consumes mapped rooms, walls, areas and corridors. | Upstream has broader mapped detail. Use roof geometry as a visual control. No evidence that it infers playable apartments for untagged footprints or aligns a generated route with ALIS collision. |
| Materials and textures | [Resource ownership](../../Plugins/World/ProjectWorldData/README.md) separates semantic facts and ProjectMaterial. [Assembly direction](../../Plugins/World/ProjectBuildingAssembly/docs/decision_record.md) keeps concrete designs and shared kit resources separate. | BuildingPart inherits tags and resolves wall and roof material and colour. [Pinned style](https://github.com/tordanik/OSM2World-default-style/blob/3d82b2e97ae924b8e6599ed6664e407e9fe5ed30/standard.properties) maps e.g. BRICK to tiled imagery and dimensions. [Style provenance](https://github.com/tordanik/OSM2World-default-style/blob/3d82b2e97ae924b8e6599ed6664e407e9fe5ed30/README.md) describes the texture sources. | Read literal tags directly when sufficient. Compare resolved style as an interpretation. A facade tag, inherited default, texture pixels and a cooked material are four different things. |
| Roads, water, vegetation and other features | [Adapters](../../tools/World/CanonicalCompilation/app/adapters.py) infer width by highway class, carry cover surface and tree attributes. [Surface context](../../tools/World/CanonicalCompilation/README.md#surface-context-and-metric-resolution) separates crossing evidence from metric resolution. | [Roads](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/world/modules/RoadModule.java) interpret directional lanes and surfaces. [Trees](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/world/modules/TreeModule.java) use leaf and species information. [Water](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/world/modules/WaterModule.java), bridges, tunnels, railways, barriers, signs and street furniture have modules. | Compare lane appearance and missing scenery next if relevant. Retain ALIS hydro, crossing and terrain constraints. Check raw selection before attributing missing objects to a renderer. |
| Output and runtime | [World](../../Plugins/World/ProjectWorld/docs/territory_generation.md) owns cell identity, authored protection, regeneration and delivery. Assembly switches a guarded site to ready detail. | [glTF](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/output/gltf/GltfOutput.java) filters LOD and can merge elements. [Frontend PBF](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/main/java/org/osm2world/output/frontend_pbf/frontend.proto) encodes scene geometry, instances, materials and optional primary IDs. [Tiles](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/output/tileset/TilesetOutput.java) offer spatial presentation. | Useful preview routes. None inspected establishes ALIS ownership, revision handoff, walkability, drift checks or rollback. Do not import a second city into World Partition. |

### What ALIS can contribute

**Reuse existing reconstruction first.** [OSM2World](https://osm2world.org/) advertises over 250 OSM keys and tags, physically based materials, multiple detail levels and several export formats. The terrain revision includes [road junctions and connectors](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/RoadModule.java#L592-L646), [normal and ORM textures](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/output/gltf/GltfOutput.java#L323-L340) and [detail filtering](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/output/gltf/GltfOutput.java#L425-L436). This establishes coverage. Accuracy and the information retained by each export still need matched tests.

**Offer small, reproducible cases.** The [terrain roadmap](https://osm2world.org/blog/2026/06/03/ptf-roadmap-2026-osm-3d-terrain/) identifies entrances, water slopes and tile continuity. ALIS can supply checks for support under a whole footprint, a river that rises downstream and a seam between neighboring tiles. First isolate any disagreement in the [active solver](#water-solver-evidence) or the consumer. A shared problem justifies discussing a shared fix.

### Modular building layout

**Required output (D13-D14).** OSM2World supplies the layout. ALIS binds shared meshes and decides when to draw them. An OSM [building part](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L49-L54) describes a volume such as a wing. Within each volume, consumers also need wall spans, levels, openings and roof geometry. For example, 40 identical windows could share one definition with 40 placements.

**Acceptance rule.** Every supported module must resolve to a complete physical shape and placement in metres. Shared definitions may hold common dimensions once. Each occurrence must identify its definition, parent building part, relevant wall or level, local origin, axes, orientation and any size overrides. Applying the placement once must yield the final dimensions in the building frame. The renderer must be able to fit a replacement asset without guessing a size or measuring a preview mesh.

| Module | Required information for fitting |
|---|---|
| Wall or panel | Endpoints or path, bottom and top profile, thickness, outward side and cutouts in the wall frame. |
| Window or door | Opening outline, clear width and height, sill or threshold elevation, inset, frame depth and fitted outer dimensions. Keep clear space distinct from the frame. |
| Floor or ceiling | Boundary with holes, reference face elevation and slab thickness. |
| Roof | Face boundaries and elevations, ridge and eave geometry where present, overhangs and thickness for solid panels. |
| Foundation | Support footprint and top and bottom profiles, including any steps. |

For irregular modules, provide the actual profiles or surfaces needed to fit adjoining parts. A bounding box alone cannot describe an arch or a pitched roof. For each dimension distinguish mapped, derived and defaulted values. Identify the source or rule. If a required value cannot be resolved, report the module and field, mark the fit unsupported and retain the existing fallback. Never silently substitute zero. A valid zero inset remains valid.

**Where to check.** The terrain branch [places windows](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java#L496-L517) and [filters them against the wall and prior openings](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/WallSurface.java#L155-L169). The [accepted elements](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/WallSurface.java#L54-L60) are private. Detailed [windows emit triangles](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/GeometryWindow.java#L270-L316). The [Frontend PBF writer](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/main/java/org/osm2world/output/frontend_pbf/FrontendPbfOutput.java#L271-L284) supports model instances, but this window path does not call it with a reusable window model.

**Existing evidence.** OSM2World already resolves [window sizes and sill heights](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/WindowParameters.java#L217-L241) and [door dimensions and inset](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/DoorParameters.java#L85-L103). Its [generic instance parameters](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/scene/model/InstanceParameters.java#L12-L23) include position, direction and optional height. Width and depth may come from the model. Check the combined result against [ALIS instance dimensions](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Public/ProjectBuildingAssemblyPlan.h#L34-L46) before proposing extra fields.

**Facade comparison after A1.** Keep this separate from the single-volume floor controls. Read the original PBF. Ordinary entrance and window nodes do not become standalone ALIS features in the [classifier](../../tools/World/SourceIngestion/app/adapters.py#L262-L281) or [admission list](../../tools/World/SourceIngestion/app/adapters.py#L340-L351). Put a mapped entrance away from corners on a rotated wall. Compare generated rows with a separate case containing two mapped windows of different widths. [Mapped windows](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java#L309-L354) can [suppress automatic placement](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java#L380-L386).

**Avoid a false negative.** On terrain, [entrance lookup](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L539-L556) reads boundary nodes and level elevations. [Wall rendering](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L445-L455) constructs the facade. Verify exterior walls, [LOD4 and full window geometry](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java#L455-L480) before comparing the accepted openings with public scene access and export. Record the settings and actual path separately for master. A texture-only pass cannot establish missing API access. Preserve ALIS assembly if the consumer cannot reproduce the accepted layout or a required dimension remains unknown.

**Engine responsibility.** [ALIS already loads nearby detail on demand](../../Plugins/World/ProjectBuildingAssembly/docs/architecture/structure.md#L55-L67) and [groups instances by component role](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Private/ProjectBuildingProximityComponent.cpp#L124-L147) for each [supported rectangular site](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L242-L301). Engines may batch or instance compatible pieces without allocating a separate actor or draw call per piece. They choose the distance thresholds and may use a simplified whole building farther away.

**Later runtime check.** Approach a building, enter, leave and return. Verify that the near view uses the supplied components, repeats share resources and the [fallback](../../Plugins/World/ProjectWorld/Source/ProjectWorld/Private/ProjectWorldBuildingFallback.cpp#L80-L89) stops drawing and blocking once [matching detail is ready](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Private/ProjectBuildingProximityComponent.cpp#L152-L171). Delay or refuse detail and verify safe fallback. Record that case as unavailable for modular rendering. Compare draw calls, frame time, memory and streaming stalls on the same route at matched detail before claiming a speedup.

### Reconstruction reliability

**Measure reliability separately.** Replaying a plan checks repeatability. Tracing a height to a tag or default checks provenance. Matching a [selective water refit to a fresh build](../../tools/World/CanonicalCompilation/tests/test_water_terrain_dependencies.py#L42-L117) checks reuse for that edit. None establishes a city-wide speedup or a need for a new scheduler.

## Problem and root cause

A common scene already exists. The open question is which consumers can reuse the resolved relationships without repeating inference or accepting hidden approximations. Detail can disappear at input selection, canonical interpretation, native projection or export. A renderer cannot recover a missing observation from triangles. Likewise a cached scene cannot by itself say which neighboring features depend on an edit.

## Decision

**Recommendation under D3-D5 and D12-D15.** Follow the [transfer sequence](#proposed-sequence-and-retirement-rule) for each capability. Check input completeness before evaluating alignment at a connected site. Treat master as a compatibility reference and terrain as a research candidate. Seek one maintained upstream line for consumption. Branch policy belongs to the maintainers.

### Premise / KISS gate

The converter owns resolution and already supplies a scene to multiple consumers. First compare a clean conversion with a single changed input using the existing library. This adds one offline comparison process, no service, broker, port or runtime dependency. It gives up live updates during the first evaluation. Remove an ALIS calculation only when an upstream result covers the same inputs, failure cases and fidelity. No production deletion is established.

### Alternatives considered

| Proposal | Benefit and cost | Decision trigger |
|---|---|---|
| Share resolved results through the current library | Could retire duplicate tag, roof, support and surface interpretation. Adds a versioned offline dependency and consumer mapping. | Preferred starting point. Identify exactly which facts a second consumer still has to rederive. |
| Separate terrain evaluation behind a clear contract | Can support flat previews and elevation-aware worlds from one codebase. Requires agreement on source quality, output and effects on neighboring surfaces. | Build on existing providers and joint resolution. Preserve context even when a layer is hidden. |
| Dependency-driven recomputation | Could avoid repeated full conversion. Requires tracking old and new extents, inputs, neighbors, coupled groups and invalidation on rule changes. | Only pursue after measuring edit costs. Demand equivalence to a fresh conversion. Keep mutually constrained features together. |
| Notifications or message bus | Can inform multiple live consumers after a result is ready. Adds ordering, missed updates, recovery and lifecycle costs. | No demonstrated need in batch conversion. A consumer must be able to read current state independently of notices. Never make event order the geographic solver. |
| Whole-scene import or a permanent fork | A visual import may save preview work. A fork adds synchronization and release costs. Neither demonstrates semantic reuse. | Use exports as controls. Avoid parallel permanent authorities. |

The [ALIS water example](../../tools/World/CanonicalCompilation/README.md#profiles-and-incremental-compilation) illustrates the distinction between changed outputs and work performed. Even with selective output reuse, an incremental feature run retains a full relevant water prepass. The [runtime cell feed](../../Plugins/World/ProjectWorld/docs/territory_contract.md#runtime-building-site-feed) illustrates a different need, notifying live consumers about a revision they can query. Neither establishes that OSM2World needs a global scheduler or bus.

## Required invariants

1. **I1** Trace observations, defaults, inferences, conflicts and missing information to the correct feature, part, input and revision. Never promote an estimate to a measurement.
2. **I2** Respect coordinate and height references, coverage, voids, seams and shared contacts. Preserve authored protection and fallback. A visual approximation cannot establish physical support.
3. **I3** Reuse must reproduce fresh results for the same inputs. Detect stale, omitted or duplicated features. Preserve existing authority on failure and success.
4. **I4** Identify a consumer benefit, responsibility saved, cost and rights for each proposed transfer. Never infer runtime performance or traversal from a still image.

## Implementation tasks

**Future evaluation only.** Q1 and Q3 remain open. No code change list or interface specification is selected.

- **Owning black box:** OSM2World conversion for shared reconstruction. ALIS SourceIngestion owns local source admission and CanonicalCompilation supplies the comparison baseline.
- **Public contract:** [OSM2World library](https://osm2world.org/docs/library/), [accepted source API](../../tools/World/SourceIngestion/api.py) and [canonical contracts](../../tools/World/CanonicalCompilation/contracts/README.md).
- **Expected CHANGED:** this task and, only after approval, disposable evidence under `tmp/world/osm2world/<run>/`.
- **Expected UNTOUCHED:** tracked producers, tests, dependencies, profiles, schemas, stable documents, UE packages and manifests. Stop for review if that changes.

1. [ ] Use the [migration checks](#migration-priorities-and-evidence) to identify the current owner and a comparable upstream result for each responsibility. Record which consumers and fidelity are in scope. Follow [upstream guidance](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/CONTRIBUTING.md) for any later discussion. Posting requires separate authorization.
2. [ ] After approval, freeze both revisions, toolchain, dependencies, style, settings, projections, bounds, inputs, rights and resource budgets. Use the same raw OSM and independently checked elevation controls. Record actual data supplied to each arm and stop claims of equivalence where it differs.
3. [ ] Under Q1, run the [building controls](#building-input-and-height-controls) and compare the [Java scene](#java-scene-access) with canonical data before checking exports. Under Q3, run the [water controls](#water-solver-evidence) and the [support and seam cases](#examples-and-success-criteria). Keep Overpass separate from the local file comparison.
4. [ ] Measure full runs and isolated edits separately. Record changed results, work actually performed, time, peak memory and output size. If there is no incremental path, report a full-run baseline only. Avoid proposing a framework to solve an unmeasured cost.
5. [ ] For each discrepancy identify its earliest owner. Recommend existing usage, a focused upstream improvement, a consumer policy or further evidence. For an upstream candidate prepare a public-safe minimal example, expected and actual result, version and reproduction. Review [software notices](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/LICENSE.txt), dependency and asset origins, [OSM terms](https://www.openstreetmap.org/copyright), elevation inputs and [ALIS policy](../../docs/legal/world_data_and_asset_policy.md) separately.
6. [ ] Stop for review with the findings and a list of ALIS responsibilities that could be retired. Keep unsupported cases explicit. No adoption, fork, contribution or production migration follows automatically.

## Test-first and verification plan

### Evidence already checked

**Checks for the six discussion points.** At ALIS `55c32f6c55`, 37 focused Python tests passed. These include the [23 earlier checks](#2026-12-21---review-corrections) and the 14 below. Some also appear in earlier runs. These are local results. They establish no upstream failure or performance advantage.

| Evidence | What the check showed |
|---|---|
| [Raster gap and overlap](../../tools/World/SourceIngestion/tests/test_source_ingestion_integration.py#L140-L184) | Missing coverage and conflicting overlap samples were refused. |
| [Supplementary raster](../../tools/World/SourceIngestion/tests/test_derived_ground.py#L101-L112) and [invalid evidence](../../tools/World/SourceIngestion/tests/test_derived_ground.py#L297-L316) | A raster model kept its own basis. The reader refused an unknown vertical datum and missing qualification before publication. |
| [Dry terrain](../../tools/World/CanonicalCompilation/tests/test_authored_terrain.py#L54-L101) and [neighbor protection](../../tools/World/CanonicalCompilation/tests/test_authored_terrain.py#L145-L150) | The patch replayed. A [support conflict](../../tools/World/CanonicalCompilation/tests/test_authored_terrain.py#L154-L169) stopped publication. Water intersection, unsupported weights, missing provenance and a changed outer edge without its neighbor were refused. |
| [Ground edges](../../tools/World/CanonicalCompilation/tests/test_ground_surface.py#L35-L67) and [mixed resolution](../../tools/World/CanonicalCompilation/tests/test_ground_resolution.py#L26-L43) | Shared vertices matched. Missing neighbors and extrapolation were refused. Coarser sampling kept the fine edge. |
| [Building height override](../../tools/World/CanonicalCompilation/tests/test_canonical_compilation.py#L344-L396) | A change from 12 to 13 m retained the authored basis and overlay ID. Incremental and fresh features agreed. Removing the override restored the 6 m default. |
| [Moving a feature](../../tools/World/CanonicalCompilation/tests/test_canonical_compilation.py#L459-L489) | In a two-cell fixture with a supplied changed ID, the compiler processed one feature and rebuilt both feature cells without processing terrain. |

<details>
<summary>Repeat the 37 focused checks in PowerShell with the project World tools available</summary>

```powershell
$env:PYTHONPATH = "tools"
python -B -m unittest -v `
    World.CanonicalCompilation.tests.test_building_volumes `
    World.SourceIngestion.tests.test_source_ingestion.SourceIngestionTests.test_building_relation_memberships_preserve_only_selected_outline_and_parts `
    World.SourceIngestion.tests.test_source_ingestion_integration.SourceIngestionIntegrationTests.test_complete_geometry_selection_keeps_crossing_objects `
    World.CanonicalCompilation.tests.test_water_terrain_dependencies `
    World.CanonicalCompilation.tests.test_water_coverage `
    World.CanonicalCompilation.tests.test_water_semantics.WaterSemanticsTests.test_estimators_pin_interpolation_endpoints_and_l1_ties `
    World.CanonicalCompilation.tests.test_water_semantics.WaterSemanticsTests.test_estimators_are_robust_to_positive_negative_and_mixed_contamination `
    World.SourceIngestion.tests.test_source_ingestion.SourceIngestionTests.test_demonstration_boundary_is_selected_by_profile_not_one_region_literal `
    World.CanonicalCompilation.tests.test_canonical_compilation.CanonicalCompilationTests.test_prepared_height_overlay_clean_and_incremental `
    World.CanonicalCompilation.tests.test_canonical_compilation.CanonicalCompilationTests.test_feature_change_rebuilds_old_and_new_owner_cells_only `
    World.SourceIngestion.tests.test_source_ingestion_integration.SourceIngestionIntegrationTests.test_multi_raster_mosaic_rejects_actual_alpha_gap `
    World.SourceIngestion.tests.test_source_ingestion_integration.SourceIngestionIntegrationTests.test_multi_raster_mosaic_rejects_conflicting_overlap `
    World.CanonicalCompilation.tests.test_authored_terrain.AuthoredTerrainTests.test_authenticated_dry_patch_preserves_base_and_water_and_replays `
    World.CanonicalCompilation.tests.test_authored_terrain.AuthoredTerrainTests.test_water_intersection_refuses_without_hiding_the_feature `
    World.CanonicalCompilation.tests.test_authored_terrain.AuthoredTerrainTests.test_surface_weights_and_unresolved_provenance_refuse `
    World.CanonicalCompilation.tests.test_authored_terrain.AuthoredTerrainTests.test_missing_neighbor_cannot_publish_a_changed_outer_edge `
    World.CanonicalCompilation.tests.test_ground_resolution.GroundResolutionTests.test_coarse_neighbor_consumes_shared_fine_edge_without_full_refinement `
    World.CanonicalCompilation.tests.test_ground_surface.GroundSurfaceTests.test_open_edge_missing_neighbor_and_no_extrapolation_refuse `
    World.CanonicalCompilation.tests.test_ground_surface.GroundSurfaceTests.test_source_nodes_exact_seams_weights_and_determinism `
    World.SourceIngestion.tests.test_derived_ground.DerivedGroundTests.test_raster_model_admits_without_claiming_las_ground `
    World.SourceIngestion.tests.test_derived_ground.DerivedGroundTests.test_unknown_class_frame_nonfinite_missing_evidence_and_path_escape_refuse_before_writes `
    World.CanonicalCompilation.tests.test_authored_terrain.AuthoredTerrainTests.test_late_terrain_bound_support_is_rechecked_before_publication
```

Check for skipped tools or cases before comparing counts.

</details>

**Earlier checks and their scope**

- Source review of both pinned revisions and upstream assertions. No Java build or scene conversion was run.
- Eleven ALIS ingestion tests passed. From the repository root in PowerShell, run the following in a fresh shell with the [World tools environment](../../tools/World/ExecutionEnvironment/README.md). Check for skips if tools are missing. The two synthetic controls above were separate one-off checks.

```powershell
$env:PYTHONPATH = "tools"
python -B -m unittest -v `
    World.SourceIngestion.tests.test_osm_multipolygon_context `
    World.SourceIngestion.tests.test_source_ingestion_integration.SourceIngestionIntegrationTests.test_complete_geometry_selection_keeps_crossing_objects `
    World.SourceIngestion.tests.test_source_ingestion_integration.SourceIngestionIntegrationTests.test_multi_raster_mosaic_rejects_actual_alpha_gap
```

- `python -B -m unittest tools.World.CanonicalCompilation.tests.test_water_terrain_dependencies` passed all three cases. A synthetic raster edit changed two lake functions and a river function while the remote lake stayed equal. The test compared incremental and cold features and selected terrain fields. An equivalent quantized edit required no feature refit.
- Seven further ALIS cases passed. Run `python -B -m unittest tools.World.CanonicalCompilation.tests.test_water_coverage` and the two [estimator cases](../../tools/World/CanonicalCompilation/tests/test_water_semantics.py#L218-L258) under `tools.World.CanonicalCompilation.tests.test_water_semantics.WaterSemanticsTests`, named `test_estimators_pin_interpolation_endpoints_and_l1_ties` and `test_estimators_are_robust_to_positive_negative_and_mixed_contamination`. The latter injects positive and negative 20 m sample errors and checks the fitted profile against a clean control. These synthetic checks establish ALIS behavior only.
- The ten building tests and the selected bundle census above establish separate local baselines. They do not prove upstream performance or ALIS geographic accuracy.

### Red and green evidence for a later trial

Use the [example matrix](#examples-and-success-criteria) as paired controls for I1-I4. These checks are diagnostic for production. No permanent tests are proposed in this task.

| Case | Counterexample to detect | Evidence required |
|---|---|---|
| Download boundary, I1 | An intersecting water polygon loses an outer way outside the requested box. | Compare downloaded member IDs, nodes and closed area with a complete snapshot at the same revision. Include an entirely local polygon and a deliberately unavailable member. Distinguish incomplete input from an empty area. |
| Source to scene, I1 | An admitted roof tag disappears, an inherited colour is reported as observed, or an indoor element was never selected. | Trace the same raw IDs and relation roles through [selection and decoding](../../tools/World/SourceIngestion/app/adapters.py), [feature compilation](../../tools/World/CanonicalCompilation/app/features.py), upstream scene and export. Use the [complete positive-ID fixture](#building-input-and-height-controls). A selected subset alone cannot prove parent membership. |
| [Levels and height](#building-input-and-height-controls), I1-I2 | Two 10 m buildings with different mapped counts both yield three floors. A logical record mixes attributes from two parts. | Verify the distinct counts at equal height. Swap counts between parts and reverse input order. Trace each part through the scene and export. Attribute any loss to the first failing stage. |
| [Module dimensions](#modular-building-layout), I1-I2 | Two windows share a definition, one is wider, and the wall is rotated. A missing depth is mistaken for zero. | Reconstruct both openings from shared data and placements alone. Check each final size, orientation and contact with the wall against the fixture within its declared precision. A zero inset must pass. Remove the only source of a required depth with no applicable default and verify explicit refusal without replacing the prior building. |
| Partial coverage, I1-I2 | A 100 square metre outline with one valid 95 square metre part, then overlapping parts and a hole. | Compare actual union difference, selected volumes and reasons using production projection and the [Kazan tolerance](../../Plugins/World/ProjectWorldData/Data/Profiles/CanonicalCompilation/kazan_territory_v1.compile.json). The fixture shortcut sums areas. Expect possible disagreement with upstream's area heuristic. |
| Water, I1-I2 | The profile looks flat because the terrain input is zero, or a contained axis never becomes a waterway. | Run [nonzero terrain controls](#water-solver-evidence) and record actual objects, heights and solver configuration for each revision. |
| Elevation and attachments, I1-I2 | Axis flip, missing tile, gap at an entrance, conflicting connectors or absent replacement floor. | Check [geographic controls](../../Plugins/World/ProjectWorld/docs/territory_contract.md#geospatial-authority), final support and reported uncertainty. Test the same site with and without valid evidence. |
| Export, I1-I3 | Loss of source identity when merged. On master only, level extras may be overwritten when the mapped parent and single mesh share one node. | Compare one vs multiple mesh nodes and raw scene metadata. Reproduce before claiming a defect. The [master exporter](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/output/gltf/GltfOutput.java) uses separate assignments for mesh and parent extras. |
| Incremental reuse, I3-I4 | Miss a dependent object, retain deleted geometry, or claim speed from fewer output writes. | Compare two clean runs, reordered equivalent inputs and each proposed edit against a fresh result. Inspect the old and new neighborhoods, unchanged controls, logs and pre/post authority hashes. Report timings separately. |

If exact source bytes are recovered, include complete parts (relation 15071811), fallback (way 69707387), hole (relation 17502679), cross-cell (way 295741179) and runtime cohort (way 954005754) with full context. Hold out additional sites in each category. Otherwise keep historical parity unverified under A2.

Reviewer judgment covers the value to multiple consumers and whether any existing calculation can be removed. Later production work requires independent [World review and proof selection](../../docs/testing/world_pipeline_layers.md) and, where applicable, [real traversal and unload/return checks](../../Plugins/World/ProjectWorld/docs/pitfalls.md). No durable promotion or release here.

## Documentation plan

Keep experimental results here. [World tools](../../tools/World/README.md) routes accepted changes to the owning stage. The [compiler](../../tools/World/CanonicalCompilation/README.md#osm-feature-interpretation) owns inference, the [execution environment](../../tools/World/ExecutionEnvironment/README.md) owns tool pins, and the territory contract owns consumed geographic guarantees. Existing routes suffice. No stable link back.

## Rollout and rollback

There is no production rollout. Discard only the isolated run after review. Refuse promotion if replay, rights, identity or resource completeness is unresolved. A failed trial leaves the existing producer in place.

## Completion criteria

The present review requires a sourced comparison, concrete examples, and a distinction between existing behavior and proposed improvements. For any subsequent approved trial, each selected matrix case needs a reproducible result or an explicit blocked scope. No blocked capability can qualify for replacement. Attach the comparison and cost rows, review the final diff independently and record a decision per layer. Close the fixture assessment separately from any city conclusion. Material scope changes require renewed review.

## Review record

### 2026-12-21 - Initial investigation

- D1 and D2 recorded. Q1 remains open. Reviewed source, counted selected records, exercised the attribute adapter and ran the focused ALIS tests. No production implementation approved.

### 2026-12-21 - Independent plan review

- PATCH addressed. Corrected the help invocation against [RootCommand](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/desktop/src/main/java/org/osm2world/console/commands/RootCommand.java) and specified a paired raw-input comparison because the ALIS volume tests start after normalization. Commands for the future trial remain unexecuted.

### 2026-12-21 - System-wide review

- D3 and D4 added. The terrain branch, upstream roadmap and cross-feature tests broadened the proposal beyond the initial roof comparison. Branch history corrected the scope of the file count. Q1 and Q2 remain open. Q3 added for the wider experiment. No upstream submission or trial has begun.
- Independent review found no material architectural contradiction in the D3-D4 proposal. That judgment covers the discussion only. Physical parity and performance remain unverified.

### 2026-12-21 - Transfer priorities

- D5 added. Classified current capabilities by proposed destination and separated roadmap relevance from unconfirmed upstream demand. Added local water controls and a retirement rule. Q1 and Q3 still gate future experiments. No transfer or external communication took place.

### 2026-12-21 - Public issue audit

- Reordered the six candidates after matching the download report to both readers and running local controls. The recommended first contribution is a boundary regression case. The water and foundation proposals still need a scene comparison. Q1 and Q3 remain open.

### 2026-12-21 - Critical assessment

- Corrected the mistaken classification of discussion points as operator decisions. The operator asked whether the ideas were sound enough to suggest upstream. The earlier review of the proposed plan did not establish operator approval. The GeoDesk comparison narrows the first suggestion to the Overpass reader. No new experiment or implementation is authorized by this assessment.

### 2026-12-21 - Migration priority

- D12 separates preservation of current capabilities from future features. The local input path allows the building comparison to proceed independently of issue 221 once approved. No comparison run, migration or external communication took place in this update.

### 2026-12-21 - Review corrections

- Recounted the pinned bundle with both geometry types covered. Reproduced the negative identity rejection and loss of parent roles in the selected subset. Compared the height rules and traced water dispatch in both revisions. The building comparison remains first. Issue 221 remains optional.
- The 22 focused ALIS tests passed, including the building, water and dependency cases above and two ingestion checks. Add the [building membership case](../../tools/World/SourceIngestion/tests/test_source_ingestion.py#L595-L616) and the crossing geometry case above to the ten building and ten water cases to repeat this set. Q1 and Q3 remain open. No OSM2World conversion or production migration was performed.
- The [portable planner tests](../../Plugins/World/ProjectBuildingAssembly/Tests/run.py) passed. The [manual height controls](#building-input-and-height-controls) exercised the production planner without Unreal. The [contribution assessment](#what-alis-can-contribute) separates current capabilities from proposed upstream work.
- Reproduced the [existing ALIS level loss and decoder boundary cases](#building-input-and-height-controls). The proposed [alignment questions](#upstream-alignment) leave joint ownership open. No upstream change is required to diagnose the local loss. The 22 tests above and the [boundary selection test](../../tools/World/SourceIngestion/tests/test_source_ingestion.py#L483-L519) passed.

### 2026-12-21 - Migration evidence for points 1-6

- Linked each discussion point to the current behavior, risk and proposed comparison. D15 assigns the correction algorithms to OSM2World and keeps input parameters with adapters. Added [terrain and incremental checks](#evidence-already-checked). The [ALIS height loss](#building-input-and-height-controls) and [OSM2World partition fallback](#35-continuity-across-tiles-and-levels-of-detail) have different owners. The matched scene trial remains open.
