# OSM2World reconstruction contract and migration plan

**Status** Bounded comparison measured. Migration remains open.

**Scope** One offline comparison before any migration decision

**Stable documentation owner** [OSM2World reconstruction contract](../../docs/world/reconstruction/osm2world/contract.md)

## Contents

- [Goal](#goal) and [authority](#authority-register)
- [Evidence](#verified-evidence), [decision](#decision) and [tasks](#implementation-tasks)
- [Verification](#test-first-and-verification-plan), [documentation](#documentation-plan) and [completion](#completion-criteria)
- [Background and ownership](#1-ownership), [building comparisons](#2-contract-for-reusable-components-and-terrain), [accuracy](#3-accuracy-and-consistency), [provenance](#4-data-provenance), [incremental work](#5-incremental-reconstruction-and-caching), [priorities](#6-collaboration-and-contribution-priorities) and [migration](#alis-migration-checks)

## Goal

Determine which building properties ALIS can reuse from O2W. Use the real site and mapped controls to isolate the first loss, if any. Produce a reproducible case for reuse, exposure or extension, including any loss on the ALIS side.

## Authority register

### Operator decisions

- **D1** Compare current ALIS with O2W master `ac4473c` and terrain `32ca9bd` using identical input for `way/250440683` plus small synthetic controls. Reason: establish what ALIS can reuse and what is missing before discussing upstream work.
- **D2** Keep experimental artifacts under repository `tmp/`. Allow disposable upstream instrumentation only if necessary. Exclude production integration, full Manhattan generation and Unreal. Reason: keep the comparison bounded.
- **D3** Record findings here and update affected stable owners only where evidence warrants a correction. Reason: distinguish demonstrated behavior from proposed requirements.
- **D4** Keep the contract reusable across applications with ALIS as the first application. Reason: support other engines and renderers without repeating geographic reconstruction.

### Operator gates

No open technical decisions. The bounded comparison is authorized.

### Working assumptions

- **A1 [ACTIVE]** A shared, version-checked OSM extract can test object behavior even if historical provider bytes are unavailable. Historical intake parity stays unverified in that case.
- **A2 [ACTIVE]** Start with Frontend PBF as the export control because it supports models and instances. Use glTF only to test a specific alternative path for a missing field.

## Non-goals

D2 applies. The broader investigations in sections 1-6 and the migration checklist remain outside this run. No snapshot implementation, city-scale performance claim, upstream submission or new exchange API.

## Verified evidence

**Revision scope.** Compare [master ac4473c](https://github.com/tordanik/OSM2World/tree/ac4473ce0c107c4ab42385bff8fb23fc0169445c) and [terrain 32ca9bd](https://github.com/tordanik/OSM2World/tree/32ca9bd23470e7d3b395481185e2a4881aed8ef7) independently. Earlier probes and links pinned to [8a1c17e](https://github.com/tordanik/OSM2World/tree/8a1c17e6a25f5238ca532c9460f69401151b4fd7) document the original baseline. The level comparison below uses the newer master revision. City-scale performance gains and upstream adoption remain unverified.

- **ALIS input.** The [retained case](../../Plugins/World/ProjectBuildingAssembly/Tests/README.md#source-bound-native-case) identifies bundle `84b0b6be76427baf31b0087d91e5f88c66cf9237a776acbf59cb92587e032067`. Its materialized `canonical/features/cell_x7_y-5.json` contains one outline volume, 7.5 m source height and source reference `geofabrik_new_york_2026_08_31:eb09a7e4a8e98d36`. No file matching the [pinned 495841955 bytes](../../Plugins/World/ProjectWorldData/Data/Profiles/SourceIngestion/manhattan_showcase_v1.source.json#L41-L53) was found in the acquisition cache or either configured archive. The bundle is a comparison output, insufficient to recover raw tags.
- **OSM input.** [Way history](https://api.openstreetmap.org/api/0.6/way/250440683/history.json) showed v1 with height and no level count. The four referenced nodes at the source date were v1 with no opening tags. The [example](../../docs/world/reconstruction/osm2world/contract.md#one-building) uses illustrative openings and ground. Its three-level layout cannot establish how either Java revision handles mapped openings.
- **Build and delivery.** See the [matched comparison](#2026-12-24---matched-building-comparison) for measured results, input identities and upstream suite failures.

## Current architecture and source of truth

[World ownership](../../docs/world/architecture/structure.md) separates source intake, compilation and engine realization. Compare the [ALIS building preparation](../../tools/World/CanonicalCompilation/app/buildings.py#L278) and [portable planner](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Private/ProjectBuildingAssemblyPlan.cpp) with the [existing Java converter and outputs](../../docs/world/reconstruction/osm2world/diagrams/main.md). The draft schema describes requested data. It cannot certify any implementation.

## Problem and root cause

The [level controls](#first-comparison---levels-and-height) demonstrate ALIS rounding loss. For [openings](#second-comparison---openings-that-fit-the-wall), a private accepted list suggests an access problem. Missing output can also arise from filtering, style, detail level, rejection or export. Only comparisons at each boundary can distinguish them.

## Decision

**Premise / KISS.** Let each existing converter own reconstruction. Use one disposable Java probe compiled separately per revision and one local ALIS driver using the existing planner. Compare saved records offline. This adds no service, ports, new production adapter or persistent dependency. It gives up live engine inspection. An export-only comparison hides the first loss. A full integration adds an unrelated realization path.

## Required invariants

1. Match input bytes per case before comparing any output. Record actual decoded IDs, tags and node order. Different inputs invalidate the comparison.
2. Keep mapped, inferred, generated, rejected, inaccessible and unobserved values distinct. Missing evidence is never a measured zero.
3. Preserve D2 and D4. A diagnostic-only observation cannot count as public API support. Never overwrite accepted bundles or change tracked source inputs.

## Implementation tasks

- [X] **Preflight.** Use a fresh `tmp/world/osm2world/comparison/<run>/` with inputs, two isolated source trees, dependencies, probes and per-case results. Record ALIS HEAD and relevant diffs. Verify both full revisions above with `git rev-parse HEAD`. Check Java, Maven, compiler and effective POM requirements. Resolve a local Maven distribution if needed. From each scratch checkout build `mvn -Dmaven.repo.local=<run>/dependencies -pl core-jvm -am package` using an absolute scratch path. Capture test results and build failures separately. Keep an unavailable branch explicitly blocked while testing other paths.
- [X] **Freeze inputs.** Check [provider identity](../../tools/World/SourceIngestion/retention/README.md) by byte count and hash. If available, extract the way with its node dependencies using `osmium getid -r <source> w250440683 -o <way.osm.pbf>`. Otherwise use A1 with [way and nodes](https://api.openstreetmap.org/api/0.6/way/250440683/full.json) verified against their histories at the release date. Preserve original IDs, tags and coordinates. Add the same [synthetic administrative boundary](#alis-migration-checks) to every shared fixture including the real way. Use one enclosing closed outer way with separate positive IDs and one matching relation. Verify `r/ref=ALIS_TEST` selects exactly one boundary and exclude it from building measurements. Run `osmium check-refs -r <case.osm.pbf>` on the final file, hash it and pass those bytes to all three paths. Label normalized-only probes separately.
- [X] **Controls.** Run all five [height and level cases](#first-comparison---levels-and-height), including both 10 m controls and the untagged default. Set `building=yes`, `building:levels=3`, `roof:shape=flat` and `building:material=brick` only on the synthetic facade controls. Leave the real way unchanged. On the same rotated facade, run three separate cases with a mapped entrance: no mapped windows for generation, two mapped windows of different widths, then the mapped pair plus a candidate overlapping an earlier opening. Keep node order, wall shape and style fixed. Preserve the unmodified real case. Use the same flat ground reference for all three and repeat the entrance on a known nonzero slope only where equivalent inputs are supported.
- [X] **ALIS.** Check the [decoder](../../tools/World/SourceIngestion/app/adapters.py#L262-L281) before and after selection. Exercise the [volume fixture route](../../tools/World/CanonicalCompilation/tests/test_building_volumes.py#L18-L91) on the decoded geometry. Compare the retained feature separately. Use the [fit calculation](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L257-L276) and [portable build inputs](../../Plugins/World/ProjectBuildingAssembly/Tests/run.py#L17-L32) for a scratch driver calling production `Build` and `FitEntrance`. Record the fitted rectangle separately. The [facade printer](../../Plugins/World/ProjectBuildingAssembly/Tests/plan_test.cpp#L11-L29) omits other instance types.
- [X] **O2W.** Run each case through the same reader, bounds and projection per revision. Pin matching style, exterior settings, LOD4 and elevation inputs, then repeat each facade case at LOD2. Record intentional detail suppression separately from fit rejection and delivery loss. Inspect public scene objects, capture the same conversion at output and decode A2 independently. Record config differences, warnings and exact commands. If public paths leave a gap, trace candidates and accepted elements in a disposable copy. Capture source or generated origin, parent wall and occurrence IDs, level, local cutout coordinates, dimensions, inset, pose, acceptance and the actual failed predicate where applicable. Mark unavailable fields explicitly. Distinguish skipped generation from rejection. Compare with the clean run and preserve the minimal diagnostic diff.
- [X] **Compare.** For each case record input hash, implementation, stage, field, units, value, origin, tolerance, discrepancy and first differing symbol. Keep raw artifacts in scratch. Summarize measured values, reproducible commands, missing evidence and the smallest confirmed intervention here.

## Test-first and verification plan

### Red evidence

| Case | Counterexample the comparison must detect | Required observation |
|---|---|---|
| Real way | Substituting the fitted rectangle for the mapped polygon | Compare vertices, area, side lengths, yaw and height in EPSG:32618. Distinguish 85.0452 from 83.7766 square metres. |
| Five level controls | Equal height masking different counts or coincident defaults | Compare both heights and counts against each prediction. Match relative elevations, finished floors and clearances separately. |
| Generated windows | Mistaking suppressed generation for an empty layout | Verify the generation branch ran on the target wall with no mapped windows and report its accepted count separately per LOD. |
| Mapped and overlapping openings | Counting generated or rejected windows as mapped placements | Trace wall, cutout, width, height, inset, sill, pose and acceptance for each ID. Record the actual rejection rule. |
| Materials and instances | Duplicating meshes while reporting shared instances | Compare material roles, inherited tags, overrides, unique definitions, placements and references at each stage. |
| Ground contact | A flat default hiding inactive elevation input | Verify sampled heights, support, threshold offset and slope response. Report a missing common datum or unsupported terrain path explicitly. |
| Scene to export | Treating a visible mesh as accessible semantic data | Remove one known field from a comparison copy. Require the report to identify that field and stage. Check an unchanged copy has no differences. |

### Green evidence

Replay each case from the recorded commands. Compare IDs and counts exactly. Normalize axis directions, origins, units and vertical references first. Declare numeric tolerances before comparison from source rounding and export precision. Separate deterministic repeatability from agreement between implementations. A reproducible difference is a valid finding.

From the repository root, use the [World Python environment](../../tools/World/ExecutionEnvironment/README.md) for the following checks.

```powershell
$env:PYTHONPATH = "tools"
python -B -m unittest World.CanonicalCompilation.tests.test_building_volumes
python -B -m unittest discover -s tools/World/tests -p test_osm2world_contract.py
python -B Plugins/World/ProjectBuildingAssembly/Tests/run.py
```

These check ALIS controls, draft examples and portable assembly respectively. Only the matched probes establish cross-implementation behavior.

## Documentation plan

Apply D3 after comparing results. Update the [contract reuse table](../../docs/world/reconstruction/osm2world/contract.md#reconstruction-requirements-and-reuse) only for demonstrated capability changes. Correct the [Java call reference](../../docs/world/reconstruction/osm2world/diagrams/main.md) only for verified API differences and the [assembly fixture notes](../../Plugins/World/ProjectBuildingAssembly/Tests/README.md) only for reproducible ALIS corrections. Keep experiments here. No router, schema or test changes are planned. Verify links, ASCII, examples and `git diff --check`.

## Completion criteria

- [X] Every matrix row has stage-specific evidence for all three paths or a named limitation. Unmatched inputs or a blocked branch leave three-way parity open.
- [X] Identify the first reproducible loss and classify it as adapter, output access or missing shared calculation. If none appears, state which fields survived and the limits of that evidence.
- [X] Check the final diff against D2-D4. Leave the wider migration unapproved and keep replay instructions independent of disposable paths.

## Review record

### 2026-12-24 - Matched building comparison

**Evidence for the [integration and contribution priorities](../../docs/world/reconstruction/osm2world/contract.md#proposed-integration-and-contribution-priorities).** P0 follows from the [level controls](#first-comparison---levels-and-height) and material inheritance checks. The rotated facade below isolates P1 opening acceptance. The [follow-up](#follow-up---access-geometry-and-contact) covers P1 component access and P2 terrain alignment and defaults. P3 remains open, including [incremental reconstruction](#5-incremental-reconstruction-and-caching).

**Real way.** The shared v1 extract reproduced the retained centimetre-rounded UTM ring. Inverse-projecting both Java rings gave a maximum vertex difference of 0.00474 m or less (0.01 m tolerance). Compare in EPSG:32618. The local Java projection alone gives 85.156507 m2. The mapped UTM footprint measures 15.8306 by 5.3722 m at -37.3766 degrees, area 85.0452 m2. The 0.03 m ALIS inset gives 15.7706 by 5.3122 m and 83.7766 m2.

Both Java scenes reported 7.5 m, three 2.5 m levels starting at 0, 2.5 and 5 m, and no opening candidates. The default window heuristic was off on all four walls. The ALIS plan placed 30 walls, 35 window panels, three floors and one roof (69 placements, 11 distinct part/size combinations). Finished floors were at 0.15, 2.65 and 5.15 m. These panels are procedural. The source supplies no window positions. All five [level controls](#first-comparison---levels-and-height) matched the table below.

**Rotated facade.** Counts cover only the wall from n10 to n15. Group repeated mesh builds by wall, level and cutout. Values are master / terrain. The mapped door was accepted in every row.

| Window input | LOD4 | LOD2 |
|---|---|---|
| None | Full geometry. 17 / 22 accepted (5+6+6 / 6+8+8), 1 / 2 conflicts with the door | Flat textures. No automatic candidates or fit rejections |
| n12 and n14 | Both accepted, automatic rows disabled | Both accepted, automatic rows disabled |
| Add n13 | Only n13 rejected for intersection with n12 | Same rejection |

**Why the counts differ.** Without a column override, [placement](https://github.com/tordanik/OSM2World/blob/ac4473ce0c107c4ab42385bff8fb23fc0169445c/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java#L509-L525) rounds wall length divided by twice the window width. On the 15.498 m wall, [master defaults](https://github.com/tordanik/OSM2World/blob/ac4473ce0c107c4ab42385bff8fb23fc0169445c/core/src/main/java/org/osm2world/world/modules/building/WindowParameters.java#L168-L170) give 6 columns at 1.2 m and [terrain defaults](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/WindowParameters.java#L168-L170) give 8 at 1 m. Across three levels the door blocks one or two candidates respectively. Both revisions use 30% of level height for the default sill and 50% for window height.

**Equal parameters.** Repeat the no-mapped-window case at LOD4. On way 50 keep three levels and set `height`, `window:width` and `window:height` in metres. Leave the sill at its default. Both revisions produced the same wall-local outlines, insets and acceptance decisions for each row.

| Height | Level | Window width x height | Sill | Accepted on each revision | Input SHA-256 prefix |
|---|---|---|---|---|---|
| 9 | 3 | 1.2 x 1.5 | 0.90 | 18 - 1 = 17 | `450c0d0e7357` |
| 9 | 3 | 1 x 1.5 | 0.90 | 24 - 2 = 22 | `84ba65b3c2d5` |
| 7.5 | 2.5 | 1.2 x 1.25 | 0.75 | 18 - 1 = 17 | `763b1fd58fe6` |
| 7.5 | 2.5 | 1 x 1.25 | 0.75 | 24 - 2 = 22 | `e27b1035aa7f` |

Width explained the count difference on this wall. For each row the exported building vertex sets and per-material triangle counts matched across revisions, but the oriented triangle sets differed. Check how to configure and record fallback dimensions when tags are absent. Explicit tags alone do not prove global configuration support.

**Mapped openings.** At level 0, wall-local horizontal intervals in metres were n11 [1.437, 2.437], n12 [5.311, 6.311], n13 [5.796, 6.796] and n14 [10.823, 12.423]. The door rose 2.1 m from zero with inset 0.10 m at LOD4 and zero at LOD2. Windows were 1.2 m high with 0.05 m inset at both details. Sills differed by revision (0.90 / 0.75 m). The wall baseline and local outlines locate the cuts. Trace ordinals are local to a build. Stable occurrence IDs, frame dimensions and finished clearances remain open.

- **ALIS intake.** The profile selected one building per case. The decoded way kept node references and brick tags but no separate door or window properties. The eight-node facade exceeds the four-corner editor fit. A planner-only control using the four original corners gave byte-identical placement rows for all three variants. This does not demonstrate editor acceptance.
- **Contact.** Both Java bases were zero. Terrain exposed n11 at relative elevation zero and no entrance on the real way. The ALIS flat control used direct access with a 0.15 m threshold. The [follow-up](#follow-up---access-geometry-and-contact) compares both Java revisions on a synthetic slope. Foundation support and approach clearance remain unverified.
- **Delivery.** Both branches resolved the brick wall to RGB #ff8040. The mapped part used five mesh materials and the tile contained six materials. No building submodels or exported building instances appeared. Frontend PBF retained the building ID and geometry (mapped LOD4 1055 / 1416 triangles, LOD2 97 / 98), without structured levels or a wall-to-cutout list. The accepted list was visible in the diagnostic overlay.
- **Checks.** All 24 initial clean and traced pairs matched by building ID, oriented triangle coordinates in integer millimetres and resolved material bytes after sorting and cyclic vertex rotation. Vertex indexing differed. Adding the rejected candidate left the same building geometry and materials. A comparison copy missing the scene level list flagged only that field and stage. The unchanged copy had no differences.

### Follow-up - access, geometry and contact

**Reuse.** The part API exposes the original map element and effective tags. In both revisions, way 50 as a part of way 51 inherited brick and #884422 from the parent. Setting concrete and #224488 on the part changed the effective tags and mesh colour. Comparing the two tag sets identifies this simple override. An application still needs the rule history to distinguish all defaults, style changes and inferred properties. Master with `exportLevels=true` added level metadata to meshes. Terrain mesh metadata identifies the map element and model class.

**Expose.** In both pinned building modules, `ExteriorBuildingWall.renderTo` creates local surfaces. [WallSurface](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/WallSurface.java#L147-L169) keeps the accepted elements private and returns no disposition from its add methods. `WallElement` is package-private. Individual door and window classes expose outlines and insets if the caller already has the instance. Inspection of the public scene, part, mesh metadata, model and Frontend PBF paths found no accessor linking accepted instances to their wall and level. The nine follow-up cases yielded zero building or part submodels and zero building instances in PBF. This finding is specific to those assemblies. Request access at the fitting boundary before proposing new placement logic.

**Configure.** On the unchanged generated facade, setting both `implicitWindowImplementation` and `explicitWindowImplementation` to `FLAT_TEXTURES` at LOD4 stopped automatic geometry. The [numeric defaults](https://github.com/tordanik/OSM2World/blob/ac4473ce0c107c4ab42385bff8fb23fc0169445c/core/src/main/java/org/osm2world/world/modules/building/WindowParameters.java#L217-L230) come from tags, constants and level height. Supplying candidate configuration keys `window:width`, `window:height`, `windowWidth`, `heightPerLevel` and `defaultLevelHeight` left heights and all traced cutouts unchanged. These are negative controls, not documented settings. No supported numeric override was found in the inspected configuration and building code. Investigate configurable fallbacks with provenance while preserving mapped values.

**Triangle differences.** Decode integer millimetre positions and group changed triangles by material, dominant normal axis and facing. Cancel oppositely directed edges within each group. All four equal-parameter comparisons had identical remaining directed boundaries. Interior diagonals differed. In the table's row order, 40, 46, 56 and 44 triangles per revision differed. At projected edge crossings, the maximum sampled separation along the dropped axis was 0, 0, 0.598 and 0.412 mm respectively (rounded up, ignoring floating-point noise below 1e-8 mm). The two 7.5 m cases therefore include small non-coplanar differences at export precision. These checks do not certify every surface point, UVs or collision.

**Slope control.** Both revisions read the same synthetic `N40W074.hgt` using a local file URI and `LinearInterpolator`. Each north-first row contains 1201 big-endian signed samples of `100 + (column - 97) * step` metres, for 1201 rows. Use the generated facade at LOD4. Compare the final n11 cutout base at local (X,Z) = (-6.076, 1.024) m with barycentric interpolation of the covering Frontend PBF `SurfaceArea` triangle. Exclude the background rectangle. Positive differences put ground above the threshold.

| Step (m per column) | Threshold (m) | Ground (m) | Ground minus threshold (m) |
|---|---|---|---|
| 0 | 100.000 | 100.000 | 0.000 |
| +5 | 97.043 | 97.152 | +0.108 |
| -5 | 101.840 | 102.848 | +1.009 |

Differences use unrounded values, identical across revisions within 0.002 m. Both sloped surfaces also covered points 0.1 and 1 m outward. On terrain, the entrance connector followed the building base while its sampled terrain elevation remained distinct. Use the final geometry after elevation assignment. An entrance connector alone does not ensure a clear approach. This test covers a synthetic grid and one output path. It does not establish a surveyed datum, a general foundation solution or the cause of issue #235.

<details>
<summary>ALIS support limit, build diagnostics and replay scope</summary>

The [ALIS fitter](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L287-L299) uses the support range of its fitted rectangle and anchors assembly at the maximum. As an isolated limit check, call the portable planner's `Build` on the generated four-corner control (15.4291 x 5.7219 x 9 m). Default kit spans of 0 and 0.50 m each yielded 69 placements. Supplying the Java outline range of 1.11693 m failed before entrance fitting with zero placements. This separate check uses the outline range as a test input. It does not measure Unreal's fitted terrain or demonstrate alignment.

Fresh local checkouts at the two pins, using the existing Maven dependency cache offline, reproduced the suite totals below. Isolated JUnit runs used only scratch classes ahead of the compiled classpath.

- Master passed 10/10 tests in the affected classes with file URIs for logging and texture configuration and slash-separated glTF resource names. Backslashes in resource names had been encoded as `%5C`.
- On terrain, five of eight configuration and metadata tests failed in isolation with unregistered URI and JSON implementations. Running the converter tests first triggered JVM registration and removed all five failures. The separate logging failure remained.
- With converter initialization and corrected test URI inputs, four of 26 terrain tests still failed in [PMTilesTileSet.buildReader](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/util/tiles/PMTilesTileSet.java#L92). Passing a URI path string with a leading slash before the Windows drive letter broke local file opening. Converting the local URI with `Path.of(uri).toString()` in a disposable copy yielded 26/26. Treat this as a separate portability issue. Neither clean Maven suite passed.

The original archive reproduced the 32 pairs and all nine planner outputs in a fresh extraction. The follow-up adds nine cases per revision (baseline, numeric settings, texture mode, level metadata, inheritance, override, flat and two slopes), each clean and traced. All 18 additional pairs matched by oriented building geometry and material. A full replay now runs 50 pairs or 100 Java conversions. The geometry check reuses the equal-parameter exports. This is same-host replay with fresh builds, not third-party replication.

</details>

<details>
<summary>Reproduction inputs and build limits</summary>

The disposable replay archive `site01-verified.zip` (SHA-256 `c4053bcfca355150e859cbd85d42f021a403452184a0e50a0f9421d946af65df`) contains the probes, diagnostic overlay generator, frozen inputs, original receipts and build commands. From the extracted directory run `python -B run.py <checkout-parent>` then `python -B cross.py <checkout-parent> <printed-run-directory>`. Run `python -B follow.py <checkout-parent> <printed-run-directory>` for the additional controls and diagnostic JUnit runs. The parent contains compiled checkouts named `master` and `terrain`. To include ALIS, use the World Python for the first command and append the absolute ALIS checkout path. The following recipe describes the inputs independently.

The local run used `697b2a1102`. The [public ALIS reference](https://github.com/fallintodusk/alis/tree/ccafef3a4d2a6979b077716e666bb0377189bb05) matches the Git blobs of the ingestion adapter, canonical adapter, building preparation, planner header and planner implementation. This comparison covers those five files only.

**Initial experiment.** Nine inputs at LOD4 plus three facade repeats at LOD2 gave 12 cases per revision. Two revisions and two passes (clean and traced) gave 24 pairs or 48 Java conversions. The four additional LOD4 inputs added eight pairs or 16 conversions. Total before the follow-up was 32 pairs or 64 conversions, excluding setup attempts and verification reruns.

Use A1 and A2. Add the same rectangular outer way 5 around each case (west, south, east, north = -73.920, 40.705, -73.918, 40.7065), relation 6 with `type=boundary`, `boundary=administrative`, `admin_level=8` and `ref=ALIS_TEST`. Set the file bounds to that rectangle. Use `osmium cat <case.osm> -o <case.osm.pbf>` and `osmium check-refs -r <case.osm.pbf>`. Feed identical files to both Java readers and the Manhattan decoder with boundary filter `r/ref=ALIS_TEST`. SHA-256 prefixes in run order were `1e6908b33492` (real), `15fc8c00a919 aa6cd2a3ea65 0930e72b4536 36b1358b011a 20ca04e1c7a1` (level table) and `b8826594c6e8 f297b8156f65 eaa3cb976497` (facade table).

For synthetic way 50, use n10 through n17 then close at n10. Map (a,b) = (0,0), (2,0), (6,0), (6.5,0), (12,0), (16,0), (16,6), (0,6) to longitude -73.91931 + 0.000009a + 0.000007b and latitude 40.70577 - 0.0000054a + 0.00000685b rounded to seven decimals. Omit n11-n14 for the five level cases. For the facade controls above set n11 to `entrance=yes door=yes width=1 height=2.1 level=0`. Tag only the listed windows with `window=yes level=0 window:height=1.2 window:width=1`, using width 1.6 for n14.

Use `OSMFileReader`, bounds (-73.9196, 40.7054, -73.9189, 40.7061) in west/south/east/north order, `MetricMapProjection` at (40.70575, -73.91922) latitude/longitude and default configuration except `lod`. Pass a +/-30 m `FrontendPbfOutput` to `convert`. Read the scene and parse the tile with `FrontendPbf.Tile.parseFrom`. Repeat with diagnostic classes first on the classpath. Trace the implementation and candidate origin in `ExteriorBuildingWall` and the containment/intersection decision in `WallSurface.addElementsIfSpaceFree`.

On Windows with JDK 25.0.1 and Maven 3.9.11, both package attempts stopped in Surefire. Master ran 401 tests (1 failure, 4 errors, 10 skipped), terrain 432 (3 failures, 13 errors, 9 skipped). Failures included logging and resource loading. The building module, level and Frontend PBF test classes passed on both. Probes used the compiled classes and Surefire classpath. Protobuf emitted a deprecated Unsafe warning. Neither package is certified.

</details>

## 1. Ownership

The O2W [terrain converter](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/O2WConverterImpl.java#L158-L216) already builds representations, assigns surfaces, resolves overlaps, calculates elevations and passes a scene to outputs. ALIS also [prepares geographic features](../../tools/World/CanonicalCompilation/app/features.py#L137-L183) before the engine runs. Start with the existing [Java converter](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/main/java/org/osm2world/O2WConverter.java), [configuration](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/conversion/O2WConfig.java) and [output interface](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/output/Output.java). Reuse O2W interpretation of buildings, roads, water, vegetation and materials wherever the result satisfies the consumer.

Compare the [OSM2World request and delivery flow](../../docs/world/reconstruction/osm2world/diagrams/main.md) with the [current ALIS pipeline](../../docs/world/architecture/diagrams/main.md).

- **Input adapters** read permitted source revisions and supply observations, identifiers, units, coordinate systems, height references and missing values. Projects configure priorities, constraints, tolerances and allowed estimates.
- **O2W core** interprets the map, reconciles geographic evidence, applies corrections once and resolves geometry and physical relationships. Expose configurable rules and extension points where a second consumer needs the same calculation.
- **Output adapters** preserve the resolved layout while translating it for each destination. O2W already uses the scene in its [desktop viewer](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/desktop/src/main/java/org/osm2world/viewer/view/debug/WorldObjectView.java#L21-L29) and [glTF exporter](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/desktop/src/main/java/org/osm2world/viewer/control/actions/ExportGltfAction.java#L43-L52). Unreal Engine and Blender illustrate proposed integrations.

For example, O2W determines a door's dimensions, position and contact with the pavement. An Unreal adapter could place an interactive door with matching collision. A Blender adapter could create an editable object at the same opening. O2W's own viewer could display it and an exporter could write it to a file. Each destination chooses its assets and presentation. Game engines also manage batching, streaming, navigation, interaction and persistence. Project-specific creative edits stay local.

- [ ] Have two independent consumers read the same conversion. Match object identities, dimensions, materials, contacts and unresolved fields in a common coordinate frame. If the scene already suffices, implement the mapping in the adapter. If an exporter drops a value, fix that exporter. Propose a core change only for information or behavior missing from the shared reconstruction.

<details>
<summary>What each pipeline already does and where to compare results</summary>

| Stage | Existing behavior | Migration decision |
|---|---|---|
| Input and context | ALIS [admits a source snapshot](../../tools/World/SourceIngestion/README.md) and [extracts relation roles](../../tools/World/SourceIngestion/app/osm_building_relations.py). The O2W [JVM converter](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/main/java/org/osm2world/O2WConverter.java) accepts a reader or map data. | Keep permissions and source identity at intake. Compare identical original nodes, ways, relations and elevation inputs. A polygon list loses context such as entrance nodes. |
| Interpretation | ALIS [normalizes features](../../tools/World/CanonicalCompilation/app/features.py). O2W [runs modules on shared map data](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/creation/WorldCreator.java) and computes network information. It already resolves [road junctions](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/RoadModule.java#L592-L646), [tree characteristics](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/world/modules/TreeModule.java), [roof forms](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/world/modules/building/roof/Roof.java) and [mapped interiors](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/world/modules/building/indoor/BuildingPartInterior.java). | Try these implementations first. Check that indoor, railway and furniture features reached the reader before attributing an omission to a module. Mapped rooms alone establish no ability to infer an unmapped apartment. |
| Terrain and physical contacts | The terrain branch assigns surface claims, partitions overlaps, interpolates terrain, attaches connectors and solves elevations. ALIS checks [the final terrain](../../tools/World/CanonicalCompilation/app/terrain_surface.py) after processing water and patches. | Compare the actual supporting surfaces. [Excluding a module](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/O2WConverterImpl.java#L221-L242) or [hiding empty terrain](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/SurfaceAreaModule.java#L61) does not demonstrate that a buildings-only conversion has retained the ground it needs. |
| Delivery | The [O2W scene](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/scene/Scene.java) exposes projection, typed objects and meshes. [Frontend PBF](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/main/java/org/osm2world/output/frontend_pbf/frontend.proto), [glTF](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/output/gltf/GltfOutput.java) and [tiles](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/output/tileset/TilesetOutput.java) serve different consumers. ALIS [realizes and streams a territory](../../Plugins/World/ProjectWorld/docs/territory_generation.md). | Compare scene data before export, then measure losses from merging or detail filtering. Keep asset manufacture, revision handoff and protection of authored state with the platform. |

**Comparison method.** Use the offline Java library first. A mesh export can establish visual coverage. A dimensioned scene can also support interchangeable assets. Only extend the existing scene or output interface after locating a field that a second consumer cannot recover. This avoids a parallel interpreter, a new runtime service and a second copy of the city.

**Revision controls.** In an O2W checkout, `git merge-base ac4473c 32ca9bd` gives `342e386`. `git rev-list --left-right --count ac4473c...32ca9bd` gives 99 master-only and 122 terrain-only commits. For example, the roof height estimate parses fractional `roof:levels` on [master](https://github.com/tordanik/OSM2World/blob/ac4473ce0c107c4ab42385bff8fb23fc0169445c/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java#L170-L178) and an integer on [terrain](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java#L170-L178). Compare a fractional value and an integer control. Record the actual source revision, Java toolchain, dependencies, configuration, style revision, projection, bounds, inputs, warnings and resources for each run. The original master [build manifest](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/pom.xml#L5-L9) identifies 0.5.0-SNAPSHOT. The [numbered download](https://osm2world.org/download/) listed 0.4.0 at review time. Test the pinned revisions separately from a packaged release.

</details>

## 2. Contract for reusable components and terrain

**Required for nearby buildings.** A [building part](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L49-L54) can describe an entire wing. A consumer also needs its individual components. Forty identical windows should be representable by one dimensioned definition and forty placements. A distant building can use a simplified mesh. ALIS already [groups instances by component role](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Private/ProjectBuildingProximityComponent.cpp#L124-L147) at a supported site. The [current runtime](../../Plugins/World/ProjectBuildingAssembly/docs/architecture/structure.md#L55-L67) loads shared meshes on demand and validates matching collision before entry. The engine can batch compatible placements and choose detail distances. Measure memory use and draw calls at city scale before adopting the layout.

| Shared result | Required information |
|---|---|
| Scene and object | Coordinate frame, scale, vertical reference, stable source and parent IDs, material and texture references, supported detail levels and unresolved fields. |
| Materials and textures | Preserve the original material and colour tags with their source IDs. Report O2W inheritance, defaults, resolved properties, style and texture scale separately. Platforms bind these to local materials, textures and shaders. |
| Component definition and placement | Reusable shape and dimensions in metres. Each occurrence has a stable ID and identifies its definition, part, relevant wall or level, origin, orientation, axes and any overrides. Apply its transform once. |
| Wall or panel | Path, bottom and top profiles, thickness, outward side and cutouts in wall coordinates. |
| Window or door | Opening outline, clear width and height, sill or threshold, inset, frame depth and fitted outer dimensions. Preserve the actual profile of an arch. |
| Floor or ceiling | Level identity, boundary with holes, reference elevation and slab thickness. Distinguish above-ground, basement and roof levels. |
| Roof | Faces with elevations, ridges, eaves, overhangs and thickness for solid panels. |
| Foundation | Support footprint and top and bottom profiles, including steps and contact with the ground. |
| Terrain and connections | Resolved surfaces, shared edges, coverage and elevations. Identify which surface supports each object, where a doorway meets an approach and where a crossing needs clearance. |

Every required dimension must resolve from a measurement, inference, correction or documented default. A zero inset is valid. For an unknown size, report the module and field and retain the existing fallback. A renderer must be able to fit an asset without measuring triangles or inventing spacing.

### First comparison - levels and height

On the terrain revision, [scene objects](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/scene/Scene.java#L62-L71) expose [building parts](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/Building.java#L162-L165) with a [level structure](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L64-L70) that [distinguishes level types](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java#L40-L68). For a single volume, ALIS retains the mapped count on the logical building but [omits it from effective volumes](../../tools/World/CanonicalCompilation/app/buildings.py#L466-L488). The [assembly path](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L291-L299) passes height to the [planner](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Private/ProjectBuildingAssemblyPlan.cpp#L23-L75), which rounds height divided by nominal floor height.

```mermaid
flowchart TD
    A["Building A, 10 m and 4 mapped levels"] --> C["Volume A, 10 m, no level count"]
    B["Building B, 10 m and 3 mapped levels"] --> D["Volume B, 10 m, no level count"]
    C --> E["ALIS planner rounds 10 m divided by 3 m"]
    D --> E
    E --> F["A loses one floor and ends up with 3"]
    E --> G["B keeps its 3 floors"]
```

The [ALIS fixture helpers](../../tools/World/CanonicalCompilation/tests/test_building_volumes.py#L18-L91) produced two buildings with 10 m by 10 m footprints and flat roofs. The portable C++ planner ran outside Unreal with flat support and a 3 m nominal floor height. The four-level case is a known ALIS loss. Use the mapped count as the reference. Both tested revisions preserved it. For migration, pass each part's level layout through the adapter to assembly and retire height-based floor guessing for those parts.

- [ ] Preserve four and three mapped above-ground levels respectively within the same 10 m height. Separately omit height for a four-level building. Record the height rule and defaults per revision. Neither estimate establishes surveyed height.
- [ ] In one building relation, swap two and four levels between adjacent parts, then reverse the order of decoded features. Match by part ID. ALIS retained the 6 m and 12 m heights but omitted both per-volume counts. Reversing the input left the result unchanged. The logical building combined the level count of the [first part in ID order](../../tools/World/CanonicalCompilation/app/buildings.py#L435-L456) with the tallest part's height. The [current ALIS fitter accepts one volume](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L242-L256), so compare multipart data before attempting assembly.

<details>
<summary>Height controls, part selection and a missing parent relation</summary>

**Matched measurements.** Each cell gives top above ground and above-ground count for `building=yes`, `roof:shape=flat`, no raised base or parts and only the tags listed. ALIS combines prepared height and portable planner floors. Both Java columns use public part level data. Each Java level started at its zero-based index times height divided by count (within 0.000001 m).

| Input | ALIS | Master ac4473c | Terrain 32ca9bd |
|---|---|---|---|
| Four levels only | 12 m / 4 | 12 m / 4 | 10 m / 4 |
| 12 m only | 12 m / 4 | 12 m / 3 | 12 m / 3 |
| 10 m and four levels | 10 m / 3 | 10 m / 4 | 10 m / 4 |
| 10 m and three levels | 10 m / 3 | 10 m / 3 | 10 m / 3 |
| Neither height nor levels | 9 m / 3 | 9 m / 3 | 7.5 m / 3 |

- **ALIS.** [Preparation](../../tools/World/CanonicalCompilation/app/adapters.py#L51-L83) takes mapped height first, then infers 3 m per level or defaults to 9 m for this building type. The [planner](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Private/ProjectBuildingAssemblyPlan.cpp#L23-L24) rounds height divided by the [kit floor height](../../Plugins/World/ProjectBuildingAssembly/Data/Kits/original_test_v1.json#L5-L15). This loses the fourth mapped level at 10 m.
- **Master.** The [default change](https://github.com/tordanik/OSM2World/commit/9f2e85584cf273b173c1010669a9d940f130824d) sets [3 m per level](https://github.com/tordanik/OSM2World/blob/ac4473ce0c107c4ab42385bff8fb23fc0169445c/core/src/main/java/org/osm2world/world/modules/building/BuildingDefaults.java#L10-L14). The [level and height rules](https://github.com/tordanik/OSM2World/blob/ac4473ce0c107c4ab42385bff8fb23fc0169445c/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java#L126-L202) retain mapped counts. With only a height and no explicit roof height, this case uses the default three levels.
- **Terrain.** The [defaults](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingDefaults.java#L43-L49) still use 2.5 m per level. The [count and height rules](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java#L126-L202) make the same count choices for these cases. Check [entrance connectors and ground contact](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/Building.java#L137-L152) separately from floor counts.

Read [BuildingPart.levelStructure](https://github.com/tordanik/OSM2World/blob/ac4473ce0c107c4ab42385bff8fb23fc0169445c/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L67) and compare [level heights and relative elevations](https://github.com/tordanik/OSM2World/blob/ac4473ce0c107c4ab42385bff8fb23fc0169445c/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java#L45-L91) before export. Verify the reference elevation and slab thicknesses before deriving absolute finished floors and interior clearances.

Trace the mapped count through [native volume loading](../../Plugins/World/ProjectWorld/Source/ProjectWorldEditor/Private/ProjectWorldCanonicalBundle.cpp#L824-L859) and the planner. The local probe passed the prepared height directly to the production C++ planner. Four floors yielded 84 instances and three yielded 63 in these controls. Check the [O2W level elevations](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java#L403-L436) as well as the count. The [upstream level tests](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/test/java/org/osm2world/world/modules/building/LevelAndHeightDataTest.java) provide additional raised and indoor cases. Keep defaults configurable when only the policy differs.

**Partial coverage.** For a 100 square metre outline with one valid 95 square metre part, ALIS [unions the footprints and measures uncovered area](../../tools/World/CanonicalCompilation/app/buildings.py#L220-L245) against the [Kazan tolerance of 0.01 square metres](../../Plugins/World/ProjectWorldData/Data/Profiles/CanonicalCompilation/kazan_territory_v1.compile.json#L146-L150). Incomplete coverage or invalid vertical ranges can [select the outline instead](../../tools/World/CanonicalCompilation/app/buildings.py#L442-L457). The [synthetic shortcut](../../tools/World/CanonicalCompilation/app/buildings.py#L170-L183) sums areas. Run the production projection for overlaps, holes and stacked parts.

In one O2W [area selection path](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/Building.java#L106-L129), a sum below 90% triggers a remainder check. More than 10% remaining can add the outline alongside the parts. The 95% case bypasses that check. Compare selected IDs, occupied area, remaining gaps, double coverage and fallback reasons, including a complete two-part control. The threshold is independent of elevation coverage in section 3.2.

**Source identity.** In a local PBF check, relation 90 identified way 10 as outline and ways 11 and 12 as parts. All three ways survived filtering. [Extracting roles](../../tools/World/SourceIngestion/app/osm_building_relations.py#L39-L66) from the original file returned three memberships and reading the selected file returned none. In a separate normalized height test, relation 90 used way 1 and two 5 m by 10 m halves, ways 2 and 3. Keep the two fixtures distinct. A valid reference check on the remaining ways cannot detect an omitted parent. Verify the expected parent and roles independently.

</details>

### Second comparison - openings that fit the wall

[Mapped entrances](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L539-L556) identify nodes and elevations. During [wall construction](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L445-L455), O2W [places windows](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java#L496-L517) and [checks whether elements fit](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/WallSurface.java#L155-L169). The [accepted list](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/WallSurface.java#L54-L60) is private. O2W already supports [door dimensions](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/DoorParameters.java#L85-L103), [window dimensions](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/WindowParameters.java#L217-L241) and model instances. A private list alone cannot establish that all public access paths lack the result.

[GeometryWindow](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/GeometryWindow.java#L270-L344) emits triangles for panes and frames and extrudes inner frame elements directly. The [Frontend PBF writer](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/main/java/org/osm2world/output/frontend_pbf/FrontendPbfOutput.java#L271-L284) can store model instances, but this window path does not submit a reusable window model to it.

- [X] Place a door away from corners on a rotated wall. Test generated rows separately from two [mapped windows](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java#L309-L354) of different widths because these can [suppress automatic placement](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java#L380-L386). Enable exterior walls and verify full geometry on the actual rendering path, including [LOD4 and style settings](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/ExteriorBuildingWall.java#L455-L480) on terrain.
- [ ] Compare accepted and rejected openings with what a second consumer can read for that same pass. Reproduce the accepted positions, cutouts, dimensions and parent IDs exactly within the declared precision. Check the [model and instance data](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/scene/model/InstanceParameters.java#L12-L23) together against [the receiving layout](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Public/ProjectBuildingAssemblyPlan.h#L34-L46). If access falls short, isolate the first missing field or placement.
- [ ] Fit an opening with a known zero inset. Then remove the only source of a required frame depth with no applicable default. Verify that the consumer names the missing field, refuses the incomplete fit and keeps the previous building and its collision intact.
- [ ] Measure unique definitions, placement bytes, generated geometry, draw calls, peak system and GPU memory, 95th percentile frame times and streaming stalls on an identical route at matched detail. Set budgets before testing. Verify that sharing identical windows preserves the two distinct widths in the control.

<details>
<summary>Material inheritance, roof shape and the ALIS attribute comparison</summary>

On the terrain branch, O2W [inherits parent tags](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L82-L89), [selects wall and roof materials](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L564-L596) and [resolves style and tint](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L627-L660). With `useBuildingColors` enabled by default, `building:material=brick` maps to BRICK. Disabling it selects the default wall and roof materials. The [pinned example style](https://github.com/tordanik/OSM2World-default-style/blob/3d82b2e97ae924b8e6599ed6664e407e9fe5ed30/standard.properties#L65-L68) associates that material with a texture directory and a 1.4 by 1.4 m repeat. Record the actual style used and [texture origins](https://github.com/tordanik/OSM2World-default-style/blob/3d82b2e97ae924b8e6599ed6664e407e9fe5ed30/README.md). The [terrain glTF writer](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/output/gltf/GltfOutput.java#L322-L342) can export a normal texture and use one packed texture for occlusion, roughness and metallic properties. Keep inherited colours and style defaults distinct from tags on the part.

In the upstream [two-outer roof example](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/test/resources/mp_two_outer_roof.osm), relation -218 specifies a 15 m building with a 7 m hipped roof. Passing its tags to [the ALIS building attribute function](../../tools/World/CanonicalCompilation/app/adapters.py#L51-L83) produced the same attributes as just `building=yes` and `height=15`. Adding `building:material=brick` and `roof:colour=red` also left the result unchanged. Changing the height to 16 m changed it. This isolates an ALIS loss at normalization. The [upstream test](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/test/java/org/osm2world/world/modules/building/BuildingModuleTest.java#L141-L157) checks a building, roof material and mesh presence. It does not check the precise ridge.

For a matched conversion, assign positive IDs because the [ALIS identity check](../../tools/World/CanonicalCompilation/app/adapters.py#L11-L48) rejects the negative example. Include a hole. Vary parent material, a part override, a missing colour and a style-only edit separately. Compare the raw tags, resolved roof and wall geometry, material origin, texture scale and orientation, then the platform binding. [ProjectMaterial](../../Plugins/World/ProjectWorldData/README.md#L20-L22) owns ALIS material recipes and assets. A platform should be able to change its shader without changing the reconstructed building.

</details>

<details>
<summary>Kazan sample, representative feature IDs and packaged performance</summary>

The [selected Kazan archive](../../Plugins/World/ProjectWorldData/Data/Canonical/kazan_territory_v1/active.json) contains 30,191 unique logical buildings in 210 feature shards. These counts describe the compiled data. The raw OpenStreetMap tag distribution and real-world accuracy remain unknown.

| Observation | Result | Migration consequence |
|---|---|---|
| Top height | 74 source-derived, 13,294 inferred from levels, 16,823 procedural defaults. Of 30,766 effective volumes, 99 have source-derived tops. | A change of default can affect thousands of buildings. Compare by basis and by part. |
| Part selection | 29,520 outline only, 231 complete parts, 440 outline fallbacks. | Review why each fallback occurred. Invalid vertical ranges can contribute. The count alone establishes no error rate. |
| Geometry | 1,681 buildings intersect multiple cells. 68 buildings contain 69 volumes with holes. | Count each building once. Preserve internal rings and identity across tiles. |
| Attributes | 13,330 logical buildings include levels. None retain logical roof shape or facade material keys. | Start from the original tags to evaluate material and roof fidelity. |
| Other objects | 32,973 roads, 1,899 land cover features, 1,475 foliage points, 478 vegetation areas and 115 water features. | Include neighboring objects that constrain the building and terrain. |

**Recheck by ID.** Use relation 15071811 for complete parts, way 69707387 for outline fallback, relation 17502679 for a hole, way 295741179 for two cells and way 954005754 for the runtime cohort. Hold out additional examples in each category for validation. The [pinned Volga PBF dated 2026-08-02](../../Plugins/World/ProjectWorldData/Data/Profiles/SourceIngestion/kazan_territory_v1.source.json#L41-L47) was missing from the checked archives and the pinned download returned 404 during the original check. Recover the exact bytes through [source retention](../../tools/World/SourceIngestion/retention/README.md) before claiming historical input parity.

**Performance baseline.** The [packaged Development comparison](../../Plugins/World/ProjectBuildingAssembly/Tests/README.md#december-2026-packaged-comparison) recorded resident frame times over six visits per mode. Both massing and modular detail met a 16.67 ms 95th percentile target on four visits. Slow frames tracked render-thread time. The cause, Shipping capacity and city-wide savings remain unknown. Repeat both launch orders with the same cohort and separate approach, residence and unload. The [Kazan road and water overlap](../../docs/testing/world_iteration_benchmarks.md#ue-59-baseline) needs its own geographic check.

</details>

<details>
<summary>Reproduce the archive counts with Python 3.11 or later</summary>

Run from the ALIS root with assertions enabled and the selected ZIP present. The hash prevents silent substitution of a different city snapshot. Count inner rings per polygon, since counting vertices would misclassify a solid footprint.

```python
from collections import Counter
import hashlib, json, pathlib, zipfile

root = pathlib.Path("Plugins/World/ProjectWorldData/Data/Canonical/kazan_territory_v1")
bundle = json.loads((root / "active.json").read_bytes())["selected_refinement"]["bundle"]
path = root / bundle["path"]
with path.open("rb") as stream:
    digest = hashlib.file_digest(stream, "sha256").hexdigest()
assert digest == bundle["sha256"] == "542cbfcda76ec86ac416ca865f69c5096d0e6fb0cb3d0eb4f4df6ab66af9ea15"

def has_hole(geometry):
    shape, coords = geometry["type"], geometry["coordinates"]
    assert shape in ("Polygon", "MultiPolygon")
    polygons = [coords] if shape == "Polygon" else coords
    return any(len(polygon) > 1 for polygon in polygons)

ring = [[0, 0], [10, 0], [10, 10], [0, 10], [0, 0]]
hole = [[2, 2], [2, 4], [4, 4], [4, 2], [2, 2]]
for rings, expected in (([ring], False), ([ring, hole], True)):
    assert has_hole({"type": "Polygon", "coordinates": rings}) == expected
    assert has_hole({"type": "MultiPolygon", "coordinates": [rings]}) == expected

ids, classes, keys, choices, heights, tops = set(), Counter(), Counter(), Counter(), Counter(), Counter()
crossing = holed_sites = holed_volumes = 0
with zipfile.ZipFile(path) as archive:
    shards = [n for n in archive.namelist() if n.startswith("canonical/features/") and n.endswith(".json")]
    for shard in shards:
        for x in json.loads(archive.read(shard))["features"]:
            classes[x["feature_class"]] += 1
            if x["feature_class"] != "building":
                continue
            assert x["feature_id"] not in ids
            ids.add(x["feature_id"])
            crossing += len(x["intersecting_cell_ids"]) > 1
            a = x["attributes"]
            keys.update(a.keys())
            choices[a["volume_selection"]] += 1
            heights[a["height_basis"]] += 1
            volumes = a["effective_volumes"]
            tops.update(v["height_basis"] for v in volumes)
            count = sum(has_hole(v["geometry"]) for v in volumes)
            holed_volumes += count
            holed_sites += count > 0
print(classes, keys, choices, heights, tops, crossing, holed_sites, holed_volumes)
assert (len(shards), len(ids), crossing, holed_sites, holed_volumes) == (210, 30191, 1681, 68, 69)
assert heights == {"source-derived": 74, "inferred_from_levels": 13294, "procedural_default": 16823}
assert choices == {"outline_no_parts": 29520, "complete_parts": 231, "outline_fallback_incomplete_parts": 440}
assert keys["levels"] == 13330 and sum(tops.values()) == 30766 and tops["source-derived"] == 99
```

</details>

## 3. Accuracy and consistency

Use the same source revision, coordinate frame and height reference for each comparison. Set tolerances per property and use case before measuring. A raster's regional accuracy cannot establish the clearance at a doorstep. Record the observed error, evidence quality and any unresolved conflict.

### 3.1 Complete objects across the requested boundary

[O2W issue #221](https://github.com/tordanik/OSM2World/issues/221) concerns incomplete multipolygons in Overpass downloads. The [bounding-box query](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/osm/creation/OverpassReader.java#L29-L32) can discover a water relation through a way inside the box while omitting another way that closes the ring outside it. The [converter can then skip the area](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_data/creation/OSMToMapDataConverter.java#L185-L219). The [GeoDesk reader](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/main/java/org/osm2world/osm/creation/GeodeskReader.java#L118-L144) already expands relevant relations and way nodes with up to three rounds of nested relation discovery. Its [selection rule](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/main/java/org/osm2world/osm/creation/GeodeskReader.java#L195-L198) uses [relevant tags](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/osm/ruleset/HardcodedRuleset.java#L115-L132) such as `natural=water`. A local database lookup and a remote request have different costs. This is a reader-specific problem.

[ALIS local selection](../../tools/World/SourceIngestion/app/osm_selection.py#L96-L120) kept a pond's outside edge when the full source was present. In a two-pond check, ways 10 and 11 closed pond 20. Only way 10 crossed the box. Pond 21 was entirely inside. When the source omitted way 11 but relation 20 still referenced it, selection succeeded with pond 21 alone. A successful read can still lose an object.

- [ ] Track discovered relation IDs and roles. Retrieve missing members and their nodes by ID within configured limits, reconstruct the complete shape and preserve the original output bounds. Verify both ponds, then withhold way 11 or one of its nodes. Report the missing ID and preserve pond 21. Separately test a box wholly inside a pond, where discovery itself can fail. The Overpass fix is independent of migration from local files.

<details>
<summary>Reader evidence and a reproducible two-pond comparison</summary>

The [Patapsco River example in issue #217](https://github.com/tordanik/OSM2World/issues/217#issuecomment-2056070615) shows water returning after missing members of relation 6403751 were supplied. The [desktop download action](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/desktop/src/main/java/org/osm2world/viewer/control/actions/DownloadOverpassAction.java#L38) uses the bounding-box path. The [terrain query](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/osm/creation/OverpassReader.java#L29-L32) also finds parent relations without explicitly retrieving all their ways. [Overpass distinguishes these operations](https://dev.overpass-api.de/overpass-doc/en/full_data/osm_types.html). The [ring builder](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_data/creation/MultipolygonAreaBuilder.java#L154-L179) needs the missing ways. A [later warning](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_data/creation/OSMToMapDataConverter.java#L367-L377) cannot restore the area.

Use a local PBF and select `r/natural=water`. Bound both axes from 0.999 to 1.005 degrees. Pond 20 spans 1.000 to 1.010 on both axes. Way 10 forms three sides. Way 11 forms the northern edge with an outside-only node 5 at longitude 1.005 and latitude 1.010. Place pond 21 on closed way 12 inside the box at longitudes 0.9992 to 0.9996 and latitudes 1.001 to 1.002.

| Input change | ALIS selection observed | Required reader check |
|---|---|---|
| Complete source | Two polygons, three ways and nine nodes | Verify IDs, roles, coordinates and both closed areas. |
| Remove way 11, keep its reference | Only pond 21 survived | Recover the missing member or explicitly identify relation 20 as incomplete. |
| Remove only node 5 | Reference closure failed | Check node coordinates even when every way exists. |
| Select 1.002 to 1.004 on both axes | Assembled geometry located pond 20 | Measure enclosing-object discovery independently of member retrieval. |

Check the [CLI input options](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/desktop/src/main/java/org/osm2world/console/commands/mixins/InputOptions.java#L50-L66) as well as the desktop route. The [tile overload](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/osm/creation/OSMDataReader.java#L23-L29) delegates to bounds. Preserve [caller-supplied queries](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/osm/creation/OSMDataReaderView.java#L55-L67) as a separate path. Exercise the reader's requests with controlled responses. Feeding complete data directly to a parser would hide a faulty query. The disabled [bounding-box test](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core-jvm/src/test/java/org/osm2world/osm/creation/OverpassReaderTest.java#L13-L28) checks nonempty collections. Include an I/O failure because the [reader can return an empty dataset after logging an exception](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/osm/creation/OverpassReader.java#L58-L72). Compare a selective initial expansion with bounded follow-up requests by ID. Count requests and bytes, preserve the original display extent and avoid indiscriminate expansion of routes and administrative relations. Confirm visible water against a complete extract of the same revision.

</details>

### 3.2 Reference sources, fallback and coverage

O2W already [chains elevation sources](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/TerrainEleDataUtil.java#L24-L43). On terrain, [fallback selection](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/TerrainEleDataSourceWithFallback.java#L29-L75) can stop when summed grid bounds reach 95% of the requested area. This measures extent. It says nothing about vertical error or valid data at a particular door. [Interpolation can also fall back to a flat surface](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/O2WConverterImpl.java#L507-L529).

ALIS [checks raster masks](../../tools/World/SourceIngestion/app/raster_mosaic.py#L71-L86) and [rejects conflicting overlaps](../../tools/World/SourceIngestion/app/raster_mosaic.py#L171-L195). A synthetic 25 by 2 mosaic passed with 50 valid zero heights. Leaving one column uncovered produced `raster_coverage_gap` despite 48 valid cells. The check detects gaps without fetching replacement data.

- [ ] Allow a configured reference set and additional adapter sources. Check actual required samples, including those just outside the tile. Try compatible alternatives in order for gaps. Keep a measured zero, reject an incompatible height reference and distinguish an unreadable source from missing data. At a door, verify a secondary source fills the gap. Exhaust the sources and require either an explicitly permitted, labeled estimate or an unresolved contact.
- [ ] Check sample coordinates at a tile corner, center and shared edge. The [SRTM3 guide](https://amos.fav.zcu.cz/projects/pigeon/data/doc/Quickstart.pdf) describes 1,201 posts over 1,200 intervals. The inspected [master reader](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_elevation/creation/SRTMData.java#L144-L145) and [terrain reader](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/SRTMDataSource.java#L135) use a half-cell offset. Compare the [adjacent test tiles](https://github.com/tordanik/OSM2World/tree/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/test/resources/srtm) in geographic coordinates before attributing a scene displacement to this difference.

<details>
<summary>Elevation source selection, gap controls and SRTM coordinates</summary>

**Prove elevation is active.** The terrain branch [selects HGT sources or Terrarium tiles including PMTiles](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/TerrainEleDataUtil.java#L24-L80). Its [default is ZeroInterpolator](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/conversion/O2WConfig.java#L572-L580). The [converter skips reading sites](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/O2WConverterImpl.java#L507-L529) while that interpolator is active. Run an explicit non-flat configuration and a flat control. Record requested bounds, projection, source calls, valid coverage and sampled heights. A configured URL alone cannot establish whether terrain samples reached the solver.

**Count usable samples.** In the ALIS mosaic, moving the second raster's western edge from column 12 to 13 left 48 of 50 cells valid. Keep the resolution and outer extent fixed. In O2W test an internal void, overlapping grid extents and a gap only at the door separately. Summed bounds can double-count overlap. For a primary grid and secondary point samples, the [mixed-source path](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/TerrainEleDataSourceWithFallback.java#L47-L63) calls the secondary source again and filters points to those inside an existing grid bound. Place one point inside and one in an uncovered gap. Record which reaches interpolation before recommending a change. Check [ALIS gap and overlap refusals](../../tools/World/SourceIngestion/tests/test_source_ingestion_integration.py#L140-L184) independently.

**Shared posts.** Read the HGT bytes as signed big-endian 16-bit integers, 1,201 samples per row, north to south. Compare the last column of `N04E033.hgt` with the first column of the decompressed `N04E034.SRTMGL3.hgt.zip`. All 1,201 pairs matched, including 1,433 m at the southern end. The [upstream test](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/test/java/org/osm2world/map_elevation/creation/SRTMDataSourceTest.java) checks that data is returned. It does not check these positions.

For a post at index `i` from the west or south edge, compare the reader offset `(i + 0.5) / 1201` degrees with `i / 1200`. The difference is about +1.499 arcseconds at zero, zero at 600 and -1.499 at 1,200. Verify that both copies of a shared post receive the same coordinates before and after projection. This is a grid calculation. The displacement of any rendered object remains unmeasured.

</details>

### 3.3 Reliability by property and physical relationships

A survey of a bridge deck gives its height at the crossing. A ground sample describes the surface beneath it. Configure source priority and permissible adjustments separately for each property. Preserve measured constraints, document any adjustment and report conflicting evidence that cannot be reconciled.

| Case | Evidence and limits | Comparison |
|---|---|---|
| Foundation and entrance | One O2W [ground contact calculation](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/ClusterEleCalculator.java#L98-L105) takes the lowest outline vertex. ALIS [checks terrain over a supported rectangle](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L92-L129). O2W also exposes [surface triangles](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/surfaces/SurfaceClaim.java#L255-L264). | Hold the corners at 100 m and raise the center to 104 m. Check the final floor for penetration and the threshold for access. Resolve support within the configured limits or report the obstruction. |
| Road and bridge | O2W [connects lanes at junctions](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/RoadModule.java#L592-L646). ALIS [requires explicit evidence for a bridge profile](../../tools/World/CanonicalCompilation/refinement/app/road_elevation.py#L128-L144). | Raise the deck while keeping the ground below fixed. Measure clearance and joins to the approach roads. Use an ordinary road as the ground-level control. |
| Lake and stream | O2W declares [level water](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/WaterModule.java#L285-L292) and [a downstream constraint](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/WaterModule.java#L111-L120). The terrain [cluster path reads elevation relations](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/ConnectorCluster.java#L65-L80). ALIS [fits a non-rising profile](../../tools/World/CanonicalCompilation/app/water.py#L34-L65) for selected flowing water. | On verified sloping input, measure lake height range and downstream changes across one noisy uphill sample. Record which solver ran and whether the [flow line survives inside a water polygon](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/WaterModule.java#L55-L94). Respect mapped structures and explicit exceptions. |

- [ ] Compare the final geometry with and without each constraint. Verify a known nonzero slope first. The terrain revision [defaults to the cluster calculator](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/conversion/O2WConfig.java#L374-L382). The inspected path did not establish that it calls the water constraint hooks. On master, the [optional](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/conversion/O2WConfig.java#L385-L392) [constraint calculator](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_elevation/creation/ConstraintEleCalculator.java#L41-L56) invokes them, but its [simple incline method](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_elevation/creation/SimpleEleConstraintEnforcer.java#L135-L138) is empty. A flat input or missing waterway cannot demonstrate enforcement.

<details>
<summary>Physical tolerances, solver behavior and failure cases</summary>

**Measurement suitability.** [Copernicus GLO-30](https://dataspace.copernicus.eu/explore-data/data-collections/copernicus-contributing-missions/collections-description/COP-DEM) is an edited surface model that can include roofs and trees. Its published 90% absolute errors are below 4 m vertically and 6 m horizontally. Relative vertical errors are below 2 m on slopes up to 20% and below 4 m on steeper slopes. These regional statistics cannot supply a doorstep tolerance. The [original ALIS kit](../../Plugins/World/ProjectBuildingAssembly/Data/Kits/original_test_v1.json#L12) permits a modeled support range of 0.5 m and the [Kazan census test](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/Tests/ProjectWorldBuildingKazanProfile.cpp#L57) expects 1 m. These are asset fit limits. Check [ground suitability](../../tools/World/SourceIngestion/elevation_sources.md#L35-L49), date, datum and resolution first. Compare independent ground observations at the footprint, threshold, approach and surrounding terrain before setting adjustment limits. No universal trust score or radius is calibrated.

**Building on a slope.** [Issue #235](https://github.com/tordanik/OSM2World/issues/235) reports visual overlap. The cause of that example remains open. The terrain branch already [ties entrance elevations to the building base](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/Building.java#L133-L153). Inspect the surface claims after partitioning and elevation assignment. Confirm the final triangles cover the footprint, including the center peak, a hollow and a missing patch in separate runs. A [ground-level indoor part](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L505-L512) can request ground removal. Identify the replacement floor and check that delayed detail never exposes an unsupported walkable surface.

**Attachments and contradictions.** O2W [orders attachments](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/O2WConverterImpl.java#L280-L292) and can proceed without waiting on a cycle. [Contradictory connections can be ignored with a warning](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/ConnectorCluster.java#L119-L135). Capture the warnings and the actual selected surfaces. Move a doorway connected to a bridge and a path, using the [bridge and entrance tests](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/test/java/org/osm2world/O2WConverterImplTest.java#L133-L216) as controls. Inspect both endpoints, grade, clearance and attached objects. Report an impossible join even when the mesh looks plausible.

**Water.** The terrain [default elevation relations](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/data/WorldObject.java#L82-L95) can be empty. The two water classes declare constraints through a different hook. Requesting the old constraint calculator by name on terrain still selects the cluster calculator. Master defaults to the bridge and tunnel calculator. Its optional simple enforcer [implements equal elevation](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/map_elevation/creation/SimpleEleConstraintEnforcer.java#L59-L83). Verify each active solver using a lake on uneven ground, an untagged stream with one uphill spike, a polygon with a contained flow axis and a flat control. Measure lake height range, signed changes downstream and polygon height at each axis station. Record the original and corrected values.

The [Kazan profile](../../Plugins/World/ProjectWorldData/Data/Profiles/CanonicalCompilation/kazan_territory_v1.compile.json#L106-L125) uses a median for standing water. For flowing water it samples every 30 m, filters up to five samples and fits a non-increasing profile along the source direction. [ALIS estimator tests](../../tools/World/CanonicalCompilation/tests/test_water_semantics.py#L218-L258) include positive and negative 20 m contamination. This is a [cartographic surface treatment](https://www.usgs.gov/ngp-standards-and-specifications/lidar-base-specification-digital-elevation-model-surface). A [hydraulic jump](https://www.usbr.gov/tsc/techreferences/hydraulics_lab/pubs/PAP/PAP-0116.pdf#page=10) can create a real rise. Include a documented spillway as a counterexample before proposing smoothing limits. Preserve exceptions supported by independent evidence.

</details>

### 3.4 Geographic corrections owned by O2W

The [O2W elevation source interface](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/map_elevation/creation/TerrainEleDataSource.java#L9-L32) supplies observations. ALIS [checks supplementary ground data](../../tools/World/SourceIngestion/supplemental/app/ground.py#L163-L201) and can [replay an authored dry-ground patch](../../tools/World/CanonicalCompilation/tests/test_authored_terrain.py#L54-L73) while preserving the original terrain and water. These are building blocks for a correction mechanism. Automatic reconciliation of a survey with the scene remains unverified.

- [ ] Supply a surveyed point beside an entrance with its source, date, location, height reference, uncertainty, applicable area and allowed adjustment. The adapter supplies the evidence and parameters. O2W checks compatibility, resolves conflicts, applies the correction and recomputes dependent contacts. Record before and after values and the reason for accepting or rejecting the change.
- [ ] Convert twice and verify no accumulated displacement. Remove the observation and recover the baseline. Add contradictory measurements and verify an explicit conflict leaves the last valid result available. Keep unrelated surfaces unchanged.

<details>
<summary>Evidence that must survive a correction</summary>

The [supplementary raster test](../../tools/World/SourceIngestion/tests/test_derived_ground.py#L101-L112) preserves how the data was derived. An [unknown vertical reference or missing evidence](../../tools/World/SourceIngestion/tests/test_derived_ground.py#L297-L316) prevents acceptance. In the [dry-patch example](../../tools/World/CanonicalCompilation/tests/test_authored_terrain.py#L54-L101), four nodes changed and a fresh replay produced identical output. ALIS also refuses a [conflict with retained support](../../tools/World/CanonicalCompilation/tests/test_authored_terrain.py#L154-L169) before publishing the candidate. A [building height override](../../tools/World/CanonicalCompilation/app/buildings.py#L259-L275) has its own single-volume restriction.

Transfer these checks where the shared reconstruction needs them. Use the [existing correction policy](../../tools/World/CanonicalCompilation/terrain_refinement.md#correction-selection-policy) to separate measured errors from creative edits. An external adapter can supply evidence about a misplaced door. O2W should determine the geographic adjustment and any affected wall, pavement and terrain. Keep both the original evidence and the correction. A gameplay decision to move that door remains local.

</details>

### 3.5 Adjacent tiles and levels of detail

O2W [shares vertices within a partition](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/surfaces/SurfacePartitionUtil.java#L199-L216). Its [simpler fallback](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/surfaces/SurfacePartitionUtil.java#L122-L130) lacks the [same edge guarantee](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/surfaces/SurfacePartitionUtil.java#L331-L336). An [ALIS mixed-resolution test](../../tools/World/CanonicalCompilation/tests/test_ground_resolution.py#L26-L43) matches 16 edge vertices while keeping the neighboring interior coarse. Neither result proves that independently generated tiles agree.

- [ ] Reconstruct a building entrance, road and riverbank across two tiles, then as one area. Repeat at equal and mixed levels of detail in both generation orders. Compare edge positions and elevations, support, openings and object identity in the same frame. Check for cracks, duplicates and gaps during a detail change. Record the partition path. If edges disagree, test shared boundary samples and consistent ownership of crossing objects.

For ordinary claims of equal priority and area, [the partition ranking](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/surfaces/SurfacePartitionUtil.java#L39-L51) can follow input order. Repeat with reversed inputs. Change one terrain sample next to water on the tile boundary and compare both banks with a single conversion. The ALIS [ground tests](../../tools/World/CanonicalCompilation/tests/test_ground_surface.py#L35-L67) reject unsupported extrapolation and [a missing neighbor](../../tools/World/CanonicalCompilation/tests/test_authored_terrain.py#L145-L150) prevents publishing a changed outer edge. Require both tiles to agree before replacing the previous pair.

## 4. Data provenance

O2W can include [OSM IDs and tags in glTF](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/output/gltf/GltfOutput.java#L640-L650). Those identify the mapped object. To explain a particular height, a consumer also needs to know which observation or rule prevailed. ALIS [distinguishes mapped, inferred and default heights](../../tools/World/CanonicalCompilation/app/adapters.py#L51-L83) and [applies a single-volume override](../../tools/World/CanonicalCompilation/app/buildings.py#L259-L275). Its [regression test](../../tools/World/CanonicalCompilation/tests/test_canonical_compilation.py#L344-L396) changes an authored height from 12 m to 13 m and restores a 6 m default on removal.

- [ ] Trace each resolved property to its object or part, source ID and revision, rule and parameters, correction or default, and any uncertainty. Share repeated references. Compare a mapped 12 m height with the ALIS estimate of 12 m from four levels. Changing the assumed floor height must affect only the estimate. Replay and remove a correction and verify both the value and its explanation.

<details>
<summary>Trace a property through the Java scene and glTF export</summary>

For the terrain revision follow `Scene.getWorldObjects` to `Building.getParts`, then compare [part polygons, source elements and entrances](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L497-L555) and level data with the exact nodes and relations supplied. Record unmapped fields and inherited values separately. Follow the same IDs through a full-detail export, a [merged or filtered export](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/output/gltf/GltfOutput.java#L425-L436) and the receiving adapter. Compare a component with the same shape but a different source. Sharing geometry must preserve both identities.

Master offers [exportLevels](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/conversion/O2WConfig.java#L398-L405). The inspected [terrain configuration](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/conversion/O2WConfig.java) lacks this option. On master, [one mesh can share its node with the parent](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/output/gltf/GltfOutput.java#L808-L833). The [mesh and parent writers](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/core/src/main/java/org/osm2world/output/gltf/GltfOutput.java#L961-L1003) each assign metadata to `node.extras`. Test with OSM elements retained, levels enabled and one versus multiple meshes. Check IDs, tags and level values before and after each assignment. A possible overwrite is a source-based hypothesis until reproduced. Do not apply a master-only finding to terrain.

</details>

## 5. Incremental reconstruction and caching

The O2W [CLI reuses scenes](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/desktop/src/main/java/org/osm2world/console/commands/ConvertCommand.java#L89-L128) and [procedural objects can cache geometry](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/data/CachingProceduralWorldObject.java). These paths alone do not establish which neighbors a source edit invalidates. ALIS [selects work by layer](../../tools/World/CanonicalCompilation/app/pipeline.py#L439-L467). A [moved feature test](../../tools/World/CanonicalCompilation/tests/test_canonical_compilation.py#L459-L489) rebuilds the old and new feature cells with no terrain rebuild. Its [water dependency scan](../../tools/World/CanonicalCompilation/app/water_terrain_dependencies.py#L5-L33) still examines candidates before [limiting regeneration](../../tools/World/CanonicalCompilation/tests/test_water_terrain_dependencies.py#L42-L117).

- [ ] Compare source revisions, parameters, correction records and rule versions. Track which results depend on them, including old and new neighbors and attachments. Rebuild the affected results and reuse unaffected ones. If dependencies are unknown, rebuild the enclosing scope and report why.
- [ ] Test a building move, a deletion, an elevation edit near a river, a floor-height parameter change and a rule revision separately. Include the [ALIS layer invalidation tests](../../tools/World/CanonicalCompilation/tests/test_canonical_compilation.py#L742-L795) as controls. Compare each incremental result with a fresh run, including removed geometry, contacts, provenance and an untouched distant control. Record work scanned, recomputed and reused, elapsed time, memory and cache size.

<details>
<summary>What can be reused and how to disprove an incorrect cache hit</summary>

The CLI keys a scene on the reader view and configuration inputs. [Scene mesh reuse](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/scene/Scene.java#L97-L112) and [procedural caching](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/data/CachingProceduralWorldObject.java) avoid repeated work within narrower scopes. The inspected [JVM converter](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/main/java/org/osm2world/O2WConverter.java) and scene expose no demonstrated operation accepting a set of changed features and returning all affected results. [Progress notifications](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/conversion/ProgressListener.java) report phases. They do not establish which data changed.

| Edit | Control and required result |
|---|---|
| Move way 203 | ALIS was [given the changed ID](../../tools/World/CanonicalCompilation/tests/test_canonical_compilation.py#L459-L489). It processed one feature, rebuilt two feature cells and processed zero terrain cells. Test source differencing separately. Check deletion at the old location, insertion at the new one and the absence of duplicates. |
| Change a raster sample | The [ALIS water test](../../tools/World/CanonicalCompilation/tests/test_water_terrain_dependencies.py#L42-L117) changed two lake functions and a river function while the remote lake stayed equal. Cold and incremental features and selected final terrain fields agreed. A change below the consumed precision triggered no feature refit. Include the cost of scanning water candidates. |
| Raise a roof | The [roof, lamp and sign fixture](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/test/resources/recursiveAttachmentTest.osm) and [attachment test](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/test/java/org/osm2world/O2WConverterImplTest.java#L108-L132) cover dependent placement in a conversion. Compare updated support IDs and positions for both attachments and a detached control. In-run ordering alone cannot prove cross-run invalidation. |
| Edit style, parameters or rules | Change only texture pixels, then a property that affects geometry. Preserve geography in the first case. In the second, rebuild all consumers of the changed dimensions. A default floor-height edit should leave explicitly measured heights intact. |

Compare two fresh runs, reordered equivalent inputs and each incremental edit. Detect omissions, stale geometry, duplicates and divergent property histories. Inject an invalid edit and verify that the previous valid result stays usable. Report scanning, computation and writes separately. If only full conversion is available, measure that baseline before designing a new change tracker.

</details>

## 6. Collaboration and contribution priorities

The [O2W terrain roadmap](https://osm2world.org/blog/2026/06/03/ptf-roadmap-2026-osm-3d-terrain/) covers entrances, water elevations and tile boundaries. The [contribution guide](https://github.com/tordanik/OSM2World/blob/8a1c17e6a25f5238ca532c9460f69401151b4fd7/CONTRIBUTING.md#L41-L44) recommends discussing larger changes first. [ALIS building fixtures](../../tools/World/CanonicalCompilation/tests/test_building_volumes.py) provide a starting point for small, portable comparisons.

1. **Establish the building contract first.** Prepare a minimal redistributable case for each confirmed gap, with input, revision, settings, expected and actual output and the first place they differ. If only the adapter loses data, fix it locally.
2. **Prioritize shared changes by demonstrated impact.** Start with missing building dimensions or accepted placements if confirmed, then ground contact and tile continuity. Capture provenance during these comparisons so later cache tests can identify dependencies. A separate reader fix can proceed independently.
3. **Contribute in small steps.** Agree on scope, target branch, tests and maintenance with O2W maintainers before larger work. ALIS contributors could develop the highest-priority agreed change independently in a fork and submit focused upstream pull requests for review. Avoid a permanent fork dependency.

**Migration before expansion.** Preserve existing ALIS behavior where it is reliable and correct known losses against the source. Keep broader ideas such as a global provider catalog, universal trust scores, invented room layouts and a cross-project change scheduler outside the first migration. For each proposed contribution, document which calculation it replaces, the remaining consumers, reproducible inputs, affected revisions, costs and known limits. Check the [software license](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/LICENSE.txt), dependency notices, [OSM attribution and licensing](https://www.openstreetmap.org/copyright), elevation rights and [style and texture sources](https://github.com/tordanik/OSM2World-default-style/blob/3d82b2e97ae924b8e6599ed6664e407e9fe5ed30/README.md) separately before sharing examples. Use synthetic data when the original cannot be redistributed.

<details>
<summary>Repeat the focused ALIS comparisons</summary>

From the ALIS root in PowerShell, with the [World tools environment](../../tools/World/ExecutionEnvironment/README.md) available, run the following. All 48 Python tests ran without skips on ALIS revision `1aa00718d2`. The [portable assembly tests](../../Plugins/World/ProjectBuildingAssembly/Tests/run.py) exercise C++ separately. These checks cover local behavior. The two-pond, original-versus-filtered relations, material and portable height comparisons above were separate probes. No O2W conversion or packaged game runs are included.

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
    World.CanonicalCompilation.tests.test_authored_terrain.AuthoredTerrainTests.test_late_terrain_bound_support_is_rechecked_before_publication `
    World.SourceIngestion.tests.test_osm_multipolygon_context `
    World.CanonicalCompilation.tests.test_canonical_compilation.CanonicalCompilationTests.test_reuse_rejects_stable_contract_changes_per_layer `
    World.CanonicalCompilation.tests.test_canonical_compilation.CanonicalCompilationTests.test_profile_contract_changes_invalidate_only_the_owning_layer
```

**Input checks.** Use [decode_sources](../../tools/World/SourceIngestion/app/adapters.py#L468-L482) with `geofabrik_osm` and the same source ID in the profile, file map and snapshot ledger. Include a snapshot ID, an EPSG:4326 longitude-latitude box and a demonstration boundary selector. Run `osmium check-refs -r <fixture.osm.pbf>` on each variant, replacing the placeholder with its path. Three local variants of the [crossing building fixture](../../Plugins/World/ProjectWorldTestData/Data/Fixtures/Provider/synthetic_multipolygon/crossing_building.osm) passed reference checks. The [decoder](../../tools/World/SourceIngestion/app/adapters.py#L363-L379) returned `empty_decode` for zero matching boundaries, accepted one and returned `ambiguous_boundary` for two. A [selection-only check](../../tools/World/SourceIngestion/tests/test_source_ingestion_integration.py#L90-L115) bypasses that requirement. If a reader sees different data, investigate intake before comparing reconstruction.

</details>

## ALIS migration checks

- [ ] **Evaluate the consumer boundary.** Compare a direct O2W-based rebuild with adapting the current compiler. Measure peak memory, processing time, selective read cost and geometric accuracy on the same inputs. Preserve [source admission](../../tools/World/CanonicalCompilation/app/source.py), include consumed inputs and rules in [build identity](../../tools/World/CanonicalCompilation/app/pipeline.py), and protect authored content during [promotion](../../tools/World/CanonicalCompilation/app/promotion.py).
- [ ] **Check information loss.** Trace source IDs, relation roles, part levels, cutouts and placements through the [current feature schema](../../tools/World/CanonicalCompilation/contracts/canonical-feature.schema.json). Recheck support after final terrain edits. For the [current entrance fitter](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Public/ProjectBuildingAssemblyPlan.h), compare threshold elevation, height range over 1.3 m and maximum grade over 2.6 m. Keep these kit dimensions local to the comparison.
- [ ] **Prove the consumer preserves dimensions.** Compare per-part levels before and after [volume compilation](../../tools/World/CanonicalCompilation/app/buildings.py#L466-L488), [site eligibility](../../Plugins/World/ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingAssembly.cpp#L246-L255) and [floor planning](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Private/ProjectBuildingAssemblyPlan.cpp#L23-L24). Include a multipart site, a non-rectangular site, a cell crossing and mapped levels that differ from height-based rounding. Preserve authoritative levels or refuse the unsupported site explicitly.
- [ ] **Account for remaining layers.** Keep the existing producers for `land_cover`, `vegetation_area`, `foliage_point` and `constructed_surface` until equivalent records, terrain dependencies, ownership and measured costs are verified per layer. Compare clean and incremental builds for missing or duplicate features at the boundary between producers.
- [ ] **Reproduce the inputs.** Use a local OSM PBF with positive IDs, complete references and a `type=building` relation with [explicit outline and part roles](../../tools/World/SourceIngestion/app/osm_building_relations.py#L39-L66) for the multipart case. For the [ALIS decoder](../../tools/World/SourceIngestion/app/adapters.py#L332-L379), include exactly one administrative boundary relation with a closed outer way, `type=boundary`, `boundary=administrative` and `ref=ALIS_TEST`. Select `r/ref=ALIS_TEST` and filter for both `nwr/building` and `nwr/building:part`. Keep original wall nodes because the [local classifier](../../tools/World/SourceIngestion/app/adapters.py#L262-L281) omits ordinary standalone openings. For each variant, give both O2W revisions and ALIS the same file. Record its hash, projection, elevation settings, style and detail level. Verify the actual IDs and roles, including the parent relation, against the fixture. Report height above the base separately from ground elevation. Compare the Java scene with [compiled ALIS data](../../tools/World/CanonicalCompilation/README.md) before exports.
- [ ] **Verify the engine path.** Convert offline and exercise [the building feed](../../Plugins/World/ProjectWorld/docs/territory_contract.md#runtime-building-site-feed) without a Java runtime in Unreal. Approach, enter, leave and revisit. Delay streaming and verify [fallback geometry and collision](../../Plugins/World/ProjectWorld/Source/ProjectWorld/Private/ProjectWorldBuildingFallback.cpp#L80-L89) stay available until [matching detail is ready](../../Plugins/World/ProjectBuildingAssembly/Source/ProjectBuildingAssembly/Private/ProjectBuildingProximityComponent.cpp#L152-L171). Check navigation, interactions, saved state and authored edits. Compare the same route, hardware and settings with the existing implementation.
- [ ] **Migrate one responsibility at a time.** Name the duplicate calculation and remaining consumers. Require a maintained revision, a software license review, [data and asset rights checks](../../docs/legal/world_data_and_asset_policy.md), representative Kazan and Manhattan results, failure cases and measured budgets before retiring it. The original Kazan source snapshot was unavailable during review. Label replacement samples separately and leave historical parity open. Keep local behavior wherever the shared result is insufficient.
