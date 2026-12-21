# Evaluating OSM2World for ALIS

**Question for OSM2World maintainers**

Can a Java consumer read the doors and windows that OSM2World actually placed on a wall, including their dimensions, orientation and parent building part? Which access path and revision would you recommend for a small example?

ALIS is an Unreal Engine project set in a playable city. A distant building can use one mesh. Up close, the door a player sees must line up with the wall opening, collision geometry and ground outside. Reusing the resolved layout would let different engines place the same door without each interpreting the map again.

**Proposal for discussion.** We tested the ALIS planner and inspected the two OSM2World revisions below. A matched Java conversion is pending. We want to try the existing library first. Neither upstream changes nor production adoption have been agreed.

[First comparison](#first-comparison) / [Migration priorities](#migration-priorities) / [Follow-up tests](#follow-up-tests) / [Adoption criteria](#adoption-criteria)

## First comparison

### A known loss in ALIS

Two flat-roofed buildings can have the same height and different numbers of floors. We used the [ALIS building fixtures](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/tools/World/CanonicalCompilation/tests/test_building_volumes.py#L18-L91) to prepare two 10 m by 10 m footprints. We passed each resulting volume height to the portable C++ planner outside Unreal Engine, using a nominal floor height of 3 m and flat support.

| Mapped height | Mapped above-ground levels | Floors planned by ALIS | Required result |
|---|---:|---:|---|
| 10 m | 4 | 3 | 4 floors within 10 m |
| 10 m | 3 | 3 | 3 floors within 10 m |

[ALIS building preparation](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/tools/World/CanonicalCompilation/app/buildings.py#L466-L488) retains the level count on the logical building in these cases. It omits the count on each effective volume. The [assembly code](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L291-L299) passes height alone for vertical layout and the [planner](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Private/ProjectBuildingAssemblyPlan.cpp#L23-L75) rounds the ratio. This loss occurs entirely within ALIS. Matching its output would repeat the mistake.

### What the Java source shows

On the terrain revision, [scene objects](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/scene/Scene.java#L62-L71) expose [building parts](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/Building.java#L162-L165) with a [level structure](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L64-L70) that distinguishes [above-ground, underground and roof levels](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java#L40-L68). [Part entrances](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L539-L556) identify mapped door nodes and their level elevations. Whether a door fits on the wall is a separate question.

During [mesh construction](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L445-L455), the wall code [generates window positions](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java#L496-L517) and [checks which openings fit](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/WallSurface.java#L155-L169). The list of [accepted elements](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/WallSurface.java#L54-L60) is private in `WallSurface`. We have yet to establish whether a public API or export exposes equivalent information.

### How to compare the results

1. **Prepare the same inputs.** Include the two flat-roof controls and a separate `type=building` relation with one outline and two parts. Use positive IDs and complete references in a local OSM PBF. For the [ALIS decoder](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/tools/World/SourceIngestion/app/adapters.py#L332-L379), include exactly one `type=boundary` relation with a closed outer way, `boundary=administrative` and `ref=ALIS_TEST`. Use the selector `r/ref=ALIS_TEST`. Check references, expected IDs and roles, including the parent relation.
2. **Compare building data.** Give ALIS, [master 8a1c17e](https://github.com/tordanik/OSM2World/tree/8a1c17e6a25f5238ca532c9460f69401151b4fd7) and [terrain 32ca9bd](https://github.com/tordanik/OSM2World/tree/32ca9bd23470e7d3b395481185e2a4881aed8ef7) the same file for each variant. Record its hash, projection, settings, style and detail level. On flat ground, compare the raw tags, ALIS records and each Java scene before inspecting exports. For two adjacent parts with two and four levels, swap the counts between IDs and separately reverse the input order. Match results by part ID. [ALIS currently fits a single volume](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L242-L256), so stop the multipart comparison at the data level.
3. **Follow up with a separate facade test.** Use the original wall nodes. The [ALIS feature classifier](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/tools/World/SourceIngestion/app/adapters.py#L262-L281) does not admit ordinary door and window nodes as standalone features. On a rotated wall, place a mapped entrance away from corners. Test repeated generated windows first, then a second variant with two [individually mapped windows](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java#L309-L354) of different [widths](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/WindowParameters.java#L217-L241). Mapped windows can [suppress automatic rows](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java#L380-L386).
4. **Inspect the rendered layout.** Run the wall construction step with exterior walls enabled and verify full window geometry. On terrain, use [LOD4](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java#L455-L480) and record any style overrides. A texture-only pass cannot establish whether individual placements are accessible. Compare what a second consumer can read with the openings accepted in that same pass.

**Success means** a second renderer can place the accepted openings without guessing spacing or extracting it from triangles. Each placement must identify its parent part, wall, level, origin and orientation. Shared definitions may supply dimensions in metres. Verify the opening outline, clear width and height, sill or threshold, inset and frame dimensions. A zero inset is valid. If a required dimension has no value or documented default, identify the missing field, decline that fit and retain the existing building.

If the scene already provides the necessary information, ALIS can implement the mapping locally. If only an export loses it, investigate that exporter. If no public path exposes the accepted placements, discuss a small access change with the maintainers. A useful report would include the smallest input, settings, expected result, observed result and first point of divergence.

## Migration priorities

### 1. Ownership

| Proposed owner | Responsibility |
|---|---|
| ALIS and input adapters | Select permitted sources and revisions. Supply observations, coordinate and height references, constraints and parameters. Preserve original evidence and define acceptance limits. |
| OSM2World | Interpret OSM features and resolve shared geometry, material tags and relationships. ALIS proposes that OSM2World evaluate geographic evidence and apply corrections once for all consumers. |
| ALIS and Unreal Engine | Validate imported data, protect authored content and map the layout to [reusable local assets](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Private/ProjectBuildingProximityComponent.cpp#L124-L147). Manage lighting, rendering, streaming, collision, navigation, interaction and saves. |

The initial integration would run offline. Unreal Engine would consume the prepared result without a Java runtime dependency.

### 2. Modular buildings

ALIS requires reusable, dimensioned components for nearby generated buildings. An OSM building part can describe a whole wing. To assemble it, ALIS needs wall profiles and cutouts, floor boundaries and thicknesses, roof surfaces and foundation contacts. Forty identical windows could share one definition and forty placements. A unique arch still needs an accurate outline.

The facade example covers openings only. The engine chooses assets, batches instances and decides when to switch to a simplified building.

### 3. Geographic accuracy

The [terrain conversion sequence](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/O2WConverterImpl.java#L158-L216) connects surfaces, terrain, attachments and elevations. The [follow-up tests](#follow-up-tests) examine whether they agree at the places where a player crosses between them.

### 4. Provenance

In [ALIS](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/tools/World/CanonicalCompilation/app/adapters.py#L51-L83), a mapped 12 m height and an estimate from four levels can yield the same height. A change to the default floor height should affect only the estimate. Check each part's source, revision, rule and any override. The [glTF metadata options](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/output/gltf/GltfOutput.java#L640-L650) can preserve OSM IDs and tags. Those alone cannot explain how a final height was chosen.

### 5. Incremental regeneration

Move one building between cells and change one elevation sample near a river. Compare each result with a fresh conversion, including the old location, affected neighbors and a distant control. ALIS tests cover [moved features](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/tools/World/CanonicalCompilation/tests/test_canonical_compilation.py#L459-L489) and [water dependencies](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/tools/World/CanonicalCompilation/tests/test_water_terrain_dependencies.py#L42-L117). OSM2World's [CLI scene cache](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/desktop/src/main/java/org/osm2world/console/commands/ConvertCommand.java#L89-L128) is a separate mechanism. Measure work performed, elapsed time, memory and output size before proposing changes.

### 6. Collaboration

ALIS can prepare fixtures and document discrepancies. For larger changes, the [OSM2World contribution guide](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/CONTRIBUTING.md#L41-L44) recommends discussing the use case first.

- Which responsibilities fit OSM2World's direction, and which belong in the consumer?
- Where defaults differ, can existing settings accommodate both policies?
- Which work could ALIS develop independently? Which branch, acceptance tests and maintenance arrangement would work best?

## Follow-up tests

These are proposed comparisons. The examples describe individual code paths and local checks. None establishes a general accuracy or performance advantage.

| Case | Existing evidence | Proposed check |
|---|---|---|
| 3.1 Complete objects | [ALIS selects complete references](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/tools/World/SourceIngestion/app/osm_selection.py#L96-L120) when available. The [Overpass download issue](https://github.com/tordanik/OSM2World/issues/221) concerns a separate reader. | Select two ponds, one with an outer way outside the box. Verify both rings. Remove that way and check that the missing member is reported and the other pond survives. |
| 3.2 Elevation coverage | [ALIS validates raster masks](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/tools/World/SourceIngestion/app/raster_mosaic.py#L71-L86). The [terrain fallback](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/TerrainEleDataSourceWithFallback.java#L29-L75) can stop when summed grid areas reach 95% of the requested area. | Compare a gap at a door with a valid zero. Try an allowed compatible source for missing data, then report any estimate or unresolved gap. |
| 3.3 Physical contact | [ALIS checks the footprint](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L92-L129). The terrain branch [samples the outline](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/ClusterEleCalculator.java#L98-L105) for one contact calculation. | Keep four corners at 100 m and raise the center to 104 m. Check for obstruction. Use measurements appropriate to each surface. Raising a bridge deck should leave the ground below intact. On a known slope, record the active solver and measure lake and river profiles. |
| 3.4 Geographic corrections | The [ALIS terrain replay test](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/tools/World/CanonicalCompilation/tests/test_authored_terrain.py#L54-L73) covers an authored dry patch. The [terrain source interface](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/TerrainEleDataSource.java#L9-L32) supplies elevation data. Neither example demonstrates automatic correction from a survey. | Supply a surveyed elevation beside a door. Check ground contact and report conflicts. Repeating the conversion must preserve the correction without accumulating it. Removing it must restore the baseline. Keep gameplay edits local. |
| 3.5 Tile continuity | [Shared vertices within a single partition](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/surfaces/SurfacePartitionUtil.java#L199-L216) and [ALIS mixed-resolution edges](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/tools/World/CanonicalCompilation/tests/test_ground_resolution.py#L26-L43) cover limited cases. The terrain branch's [partition fallback](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/surfaces/SurfacePartitionUtil.java#L331-L336) lacks the shared-vertex guarantee. | Convert an entrance and bank in two adjacent tiles, then together. Compare edge positions and support at two detail levels. Record which partition path ran. |

## Adoption criteria

Decide separately for each responsibility whether to reuse OSM2World directly, adapt the ALIS consumer, propose a shared change or retain the existing ALIS implementation.

- Identify the calculation ALIS could retire. Check valid, incomplete and conflicting inputs against the mapped facts. Preserve fallback and authored changes on failure.
- Confirm representative Kazan and Manhattan cases for the affected features. The original Kazan source snapshot was unavailable during review. Label newer samples separately and leave historical parity open.
- Approach, enter, leave and revisit the building. Verify that [fallback geometry and collision](https://github.com/fallintodusk/alis/blob/1c7beae450363352967ffaf03dd925ddbe109c3b/Plugins/World/ProjectWorld/Source/ProjectWorld/Private/ProjectWorldBuildingFallback.cpp#L80-L89) hand over only when the matching detail is ready. Test delayed streaming and compare resource costs on the same route.
- Check software, data and asset redistribution rights separately. Use a maintained upstream revision for production and avoid a permanent dependency on an unmerged fork.
