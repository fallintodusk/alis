# Building assembly verification

Use the [pinned World Python environment](../../../../tools/World/ExecutionEnvironment/README.md)
for schema checks. A GCC/Clang-compatible C++20 host compiler must be on `PATH`;
`CXX` can name another compatible executable. The host compiler is a development
check, not runtime authority.

```powershell
python -B Plugins/World/ProjectBuildingAssembly/Tests/run.py
```

This compiles the production layout core and checks the captured rectangular
dimensions, deterministic reconstruction, all four part families, volume bounds,
story/slab contacts, a changed kit and six refusal cases. Compilation and execution
normally take seconds. No Unreal process or scratch input is required.

## Native PCG facade comparison

Start a disposable launcher editor using the [offscreen editor route](../../../../scripts/ue/run/README.md).
Pass `/Engine/Maps/Entry -EnablePlugins=PCGPrimitives` before the offscreen and
MCP flags. Leave the map unsaved. Run the following from the repository root.

```powershell
python -B Plugins/World/ProjectBuildingAssembly/Tests/run.py --pcg-facades
```

The fixture duplicates Epic's `Basics_AssignRule_BuildingFacade` in memory.
The line, grammar and spawner receive admitted spans and accepted ProjectMesh
assets. Direct placements serve as the readback control. It checks mesh,
position, dimensions, orientation, collision and instance counts on a captured
rectangle and a synthetic rectangle with a different window cadence.
A collision trace crosses the reserved entrance and hits a deliberately placed
wall in the same opening. An over-budget plan produces no graph executions.
The 0.1 cm comparison tolerance applies to these fixtures. Persistent actor
reuse and Hero traversal have separate acceptance criteria.

## Source-bound native case

The retained case uses Manhattan building `alis:osm:way:250440683`, from the
accepted Manhattan source bundle
`84b0b6be76427baf31b0087d91e5f88c66cf9237a776acbf59cb92587e032067`.
Its source is OpenStreetMap via Geofabrik's 2026-08-31 release. The canonical
effective volume and its source-derived height remain source data; the wall,
frame, floor and roof pieces are original procedural test geometry. Source-data
obligations remain governed by the [World asset policy](../../../../docs/legal/world_data_and_asset_policy.md).
The portable test retains the fitted dimensions and a conservative support span;
the native test independently derives full footprint support from the actual
canonical triangle field. Neither assumes the center query proves foundations.

Prepare a fresh case from the existing admitted authority, then use the safe
serialized native lane:

```powershell
python -B Plugins/World/ProjectBuildingAssembly/Tests/prepare_case.py tmp/world/building_assembly/proof
$env:ALIS_NO_PERSISTENT_EDITOR = '1'
$env:PROJECT_BUILDING_ASSEMBLY_CASE = (Resolve-Path 'tmp/world/building_assembly/proof/case.json').Path
$env:PROJECT_BUILDING_ASSEMBLY_CASE_SHA256 = (Get-FileHash $env:PROJECT_BUILDING_ASSEMBLY_CASE -Algorithm SHA256).Hash.ToLowerInvariant()
$settings = Join-Path (Get-Location) 'tmp/world/building_assembly/editor.ini'
scripts/ue/test/unit/run_cpp_tests_safe.ps1 -Mode Dev -Map '/Engine/Maps/Entry' -TestFilter 'Project.World.BuildingAssembly.CanonicalPrototype' -UseTestExitOnly -ExpectedTestNames 'Project.World.BuildingAssembly.CanonicalPrototype' -TimeoutSeconds 600 -LogDirectory tmp/world/building_assembly/log -ExtraArgs "-ProjectSkipFrontEnd -EditorPerProjectUserSettingsINI=$settings"
```

The test authenticates the complete canonical base and classifies all candidate
buildings in the selected cell. It checks unchanged unrelated emissions,
selected-only suppression, kit-local regeneration, actual no-op validation,
component/instance drift, unowned actor refusal, authored protection, Water width,
strict kit types, physical support, save/reload and actual rendering. Independent
compiled signed-volume and normal checks reject inward-facing module shells;
position fidelity and double-sided physics alone cannot prove outward rendering.

It creates only a disposable nonpartitioned scene. This does not qualify a
production layer, packaged building generation, city streaming, detailed facades,
interiors, or general Terrain grading. The [case contract](case.schema.json)
belongs to the [preparation command](prepare_case.py); the [host test runner](run.py)
owns its compile/test invocation.

`Project.World.BuildingAssembly.SavedRender` separately authenticates a retained
map and compares presentation materials without canonical or building regeneration.
Its descriptor supplies the exact map path, package name, SHA-256 and fresh scratch
output through `PROJECT_BUILDING_ASSEMBLY_VIEW_CASE` and
`PROJECT_BUILDING_ASSEMBLY_VIEW_SHA256`. It preserves the source map and verifies a
separate saved/reloaded preview copy. This is a presentation test, not another
geography admission. Camera/light component transforms are measured explicitly;
native root defaults can otherwise compose with the requested spawn transform.

## Registered World lifecycle

The [small neighborhood fixture](../../ProjectWorldTestData/Data/Fixtures/building_neighborhood/README.md)
owns the permanent source-shaped inputs. Prepare a fresh two-cell canonical and
confined test profile, then exercise the existing World wrapper:

```powershell
python -B Plugins/World/ProjectBuildingAssembly/Tests/prepare_lifecycle.py tmp/world/building_assembly/lifecycle_case
Plugins/World/ProjectBuildingAssembly/Tests/run_lifecycle.ps1 -CaseRoot tmp/world/building_assembly/lifecycle_case
```

Use `-HandoffOnly` for the first saved projection and its standalone PIE visit.
The possessed Hero moves from distant massing into walkable detail, across the
cleanup band and back for a second entry and a sealed-door check. An independent
occupant, a wrong-class resource and a neighboring roof exercise retention,
refusal and collision isolation. The wrapper restores the map
and generated packages after the run. Add `-PackagedHandoff` for the
Development IoStore fixture. The runner builds one package containing Assembly
and launches it twice. Both processes use the same obstructed PlayerStart, with
Assembly disabled in one and enabled in the other. Each checks the
possessed Hero's supporting Terrain, an arrival into an unloaded cell and
one-way exit for a pawn already inside when the fallback appears. The enabled
run also checks the occupied floor through World Partition streaming.

For the load sample, center a 35 m disk on each eligible Kazan footprint's
bounding-box center and count intersecting eligible footprint boxes. The 95th
percentile is eight. The test visits eight identical fitted hosts three times
at 1280x720 offscreen. Each visit records time to ready, 600 resident frames,
process working set and live detail components on departure. The staged game
and both test reports are under the case's `lifecycle/packaged` directory.

`test_lifecycle_inputs.ps1` checks six runner input-admission paths without Unreal:
tracked/outside kit and selection destinations, aliased inputs and valid scratch
paths. It proves refusal before locking/native work and unchanged input bytes.

The [preparer](prepare_lifecycle.py) uses the existing source/canonical compiler;
selection and kit documents live below the reserved `tmp/world/inputs/` namespace.
The [lifecycle test](run_lifecycle.ps1) uses normal profile/producer/manifest
generation, one shared content lock and the existing outer snapshot restoration.
It starts with one building and verifies no-op, kit-only change, failed apply
after an actual actor save, three selected buildings sharing two ProjectMesh assets, cold
reconstruction and selection removal. Per-run receipts retain actual dirty units,
asset inventories and timings. This is TestData integration, not city admission.

After a cold-boundary failure, `-ResumeReconstruction` reuses accepted upstream
receipts and unchanged canonical/profile identities. After a removal failure,
`-ResumeRemovalSnapshot <case>/lifecycle/admitted-cold-state-<id>` restores only
the saved case outputs after checking their scope and current active authority.
Both paths retain outer restoration and replay the failing boundary through the
normal wrapper. They do not enroll a new authority or recompile the source.

`Project.World.BuildingAssembly.SelectionSettings` checks the optional producer
setting and refusal contract. `Project.World.BuildingAssembly.SelectionInputs`
loads a fresh prepared case from `PROJECT_BUILDING_SELECTION_CASE`, proving
selected building-height/support identity, complete batch suppression, authored
refusal and stale planned-input refusal even for an empty configured selection.
Run each exact test through the safe serialized lane with `-NoRHI` and
`-Map '/Engine/Maps/Entry'`. These tests create their own scenes; loading the
project's default city first adds unrelated asset compilation on a cold cache.
`Project.World.MeshTerrain.EvidenceDestinations` checks shared evidence roots,
canonical-input and scratch-input protection, including direct result writes.

## Runtime site feed

Run `Project.World.BuildingAssembly.EffectiveVolumeSupport` for the
fixture-independent projection check. Its sloping terrain distinguishes the
logical site outline from two effective volumes, including a multipart volume.
It checks the ground range, a logical overhang and refusal of a partially
unsupported volume with the accepted projection preserved.

Prepare the [source-bound native case](#source-bound-native-case) and set the
same case path and SHA-256. Run the exact test in the serialized native lane.

```powershell
scripts/ue/test/unit/run_cpp_tests_safe.ps1 -Mode Dev -Map '/Engine/Maps/Entry' -NoRHI -UseTestExitOnly -TestFilter 'Project.World.BuildingAssembly.SiteFeed' -ExpectedTestNames 'Project.World.BuildingAssembly.SiteFeed' -TimeoutSeconds 160 -LogDirectory tmp/world/building_assembly/site_feed/log
```

This test loads the accepted Manhattan authority and projects buildings
`alis:osm:way:250440683` and `alis:osm:way:250269730` from two different cells.
It verifies the source footprints, world positions, volume heights, Terrain
range and provenance at the Assembly consumer. It also checks refusal of
duplicate features and missing Terrain, plus the retirement of one site's
streaming host while the other cell remains available.

## Shared-kit fitting baseline

Run `Project.World.BuildingAssembly.WaterContact` in the same headless lane for
the fitted foundation's Water gate. The fixture distinguishes dry holes and
disjoint shapes from bank contact, contained Water and width-bearing ribbons.

After building AlisEditor, run the two territories separately with fresh scratch
destinations. Both runs use the original procedural kit.

```powershell
python -B Plugins/World/ProjectBuildingAssembly/Tests/run_fit_baseline.py manhattan tmp/world/building_assembly/baseline/manhattan
python -B Plugins/World/ProjectBuildingAssembly/Tests/run_fit_baseline.py kazan tmp/world/building_assembly/baseline/kazan
```

The runner authenticates the currently selected canonical result and reads the
realization and authored overlay profiles from the territory validation configuration.
Manhattan covers the owner cells of the four- and seven-corner reference sites.
Kazan covers the full selected territory. Each owned building gets one row in
`sites.tsv`. An accepted row requires both a prepared plan and an emitted
World massing fragment in the owner cell. Fitter refusals carry their first
reason and leave plan measurements empty. The corner count describes a single
volume with one hole-free polygon. If World omits a fitted site, the last column
lists classifier records involving its ID. A pair record can name an admitted
neighbor as well as a refused site.

`summary.json` records input hashes and counts. The native test log separates
time spent preparing plans from time spent classifying cells and constructing
their in-memory massing meshes.

## Kazan entrance traversal

```powershell
python -B Plugins/World/ProjectBuildingAssembly/Tests/run_fit_baseline.py kazan tmp/world/building_assembly/entrance --hero-entrance
```

Use a fresh output directory. The test fits detached house `alis:osm:way:158486328`
against the selected Kazan revision. The original kit must refuse its foundation.
The runner writes a candidate kit with a 1 m support allowance and the same meshes.
In an unsaved PIE scene, the single-player GameMode possesses `ObjectDefinition:Hero`.
Movement input must take the Hero from the canonical ground through the fixed doorway
onto the slab and back. A solid collider in that doorway must stop the same approach.
The native test log records the support span, threshold rise, and actual pawn positions.

## Kazan cohort and shared design

```powershell
$run = 'tmp/world/building_assembly/kazan-cohort'
python -B Plugins/World/ProjectBuildingAssembly/Tests/run_fit_baseline.py kazan "$run/baseline"
python -B Plugins/World/ProjectBuildingAssembly/Tests/run_fit_baseline.py kazan "$run/candidate" --one-metre
python -B Plugins/World/ProjectBuildingAssembly/Tests/run_kazan_cohort.py "$run/baseline" "$run/candidate" "$run/sample"
```

The comparison matches every site by canonical building ID and checks that any
changed result comes from the increased foundation allowance. The sample
includes the pilot and a detached house in each of five support bands. Site
selection is fixed before PIE. The definition importer saves the ProjectObject
fixture once. Each walk loads that design by primary asset ID and fits it to the
selected site. The census uses the original 3 m floor pitch. The walk uses the
imported design's 3.2 m pitch. A census row establishes a geometric fit.

A survey reports obstruction only after sustained, in-bay collision with the
foundation at the threshold. A successful traversal requires entry, return to
Terrain and contact with the sealed-door control. The runner verifies the inputs
after PIE before publishing a walk receipt. A native error or timeout fails the run.

To qualify automatic entrance fitting against actual streamed collision, pass the
saved territory mode and the imported definition. Use a fresh output directory.

```powershell
python -B Plugins/World/ProjectBuildingAssembly/Tests/run_fit_baseline.py kazan "$run/visit-705274741" --hero-entrance --feature alis:osm:way:705274741 --neighborhood --design-output "$run/sample/definition"
python -B Plugins/World/ProjectBuildingAssembly/Tests/run_fit_baseline.py kazan "$run/access-census" --one-metre --access-census
```

The normal fitter chooses direct access or treads. Only the survey leaves the shell
untreated as a control. Neighborhood PIE checks the saved combined massing's
identity and collision, exchanges the target while retaining a neighboring roof,
walks both ways, restores the original collision and leaves the streaming area.
The return visit repeats the exchange and walk and seals the doorway. The test
drives the exchange in the PIE copy. The census reports geometric access decisions
with the kit's floor pitch. A Hero walkthrough provides separate gameplay evidence.

### Kazan access and lifecycle evidence

The 1 m support allowance admitted 5,843 of 30,191 shells. The 3 m
kit qualified 3,764 direct entrances and 1,092 with two treads. Another
987 retained massing. These counts describe geometry. In the 3.2 m
walkthrough, four of six untreated entrances passed. At ways 705274741
and 255652650, contact at rises of 73.45 and 56.92 cm explained the
two failures. Automatic treads restored both round trips. Two held-out
ways also passed, 174733175 directly at 15.01 cm and 98484811 with
treads at 47.18 cm. The saved-map checks included unload, return,
the sealed door and neighboring roof collision.

The [registered lifecycle](#registered-world-lifecycle) used a separate
two-cell fixture. The three-site projection stored zero detail instances
for 207 planned placements. Invalid mesh and stale revision controls
kept the guard active. With the Hero 10 km away, another occupant kept
the floor until departure. The owning actor then unloaded and the guard
returned on reentry. A pawn inside the prism could sweep out. Replay,
failed-save recovery, reconstruction and removal passed.

Two starts of one Development IoStore package, with Assembly disabled
and enabled, placed the Hero 36 cm from an obstructed start on exterior
Terrain. Both refused an unsupported deep spawn. A separate build and
cook without Assembly remain unqualified.

At 35 and 52.5 m the Kazan census gave 95th-percentile counts of eight
and fourteen sites, with maxima of 17 and 29. The eight-site **fixture**
produced 552 instances in 32 components per visit. Three visits reached
readiness in 192, 36 and 44 ms. Resident frame p95 ranged from 10.14 to
11.53 ms and first approach peaked at 23.34 ms. Working set after departure
was 1910.3, 1916.1 and 1916.2 MiB.

### Real Kazan performance

Build the Development editor, then run the following command with the World
Python environment and a fresh output directory.

```powershell
python -B Plugins/World/ProjectBuildingAssembly/Tests/run_kazan_performance.py tmp/world/building_assembly/kazan-performance/visit
```

The runner duplicates the saved Kazan World Partition map under TestData,
fits the eight census sites around OSM way 954005754 and cooks one Development
IoStore package. Two fresh processes fly the same 100 m camera path at 1440p,
first with the eight World fallbacks and then with Assembly enabled. Each
process makes three visits. Each visit includes 60 settled frames, 600 native
timing samples and departure beyond cleanup distance. The package reports record
per-site readiness, component and instance counts, frame timings and whole-process
working set. `profile.json` compares each resident p95 with the territory budget.
A successful automation result establishes that the route ran to completion.
The runner checks the source territory and fit inputs before and after the run.

#### Trace an existing package

The [runner](run_kazan_performance.py) prepares and cooks a new fixture.
For observation of a retained build, first verify its payload inventory
and hashes against the original package record. Match the map, fixture,
cohort and every protected input against `profile.json` using the runner's
snapshot rules. Check that the retained binary represents the revision
being measured. If a match cannot be established, use a fresh package.

Set `PROJECT_KAZAN_PROFILE_DIR` for the child process to the directory
containing the verified `cohort.tsv`. Follow the launch portion of the
[packaged handoff](run_packaged_handoff.ps1) with the recorded fixture
and separate fresh report and user directories for each process. Keep
the offscreen settings and plugin flags for each mode. Require a zero
exit, exactly one successful `Project.World.BuildingAssembly.KazanPerformance`
result and no Blueprint warnings. Check all three resident CSVs per launch
with the runner's sample rules and recheck the inputs after observation.
Tracing alone requires no World regeneration.

#### December 2026 packaged comparison

Way 954005754 in cell `x6:y7` had the lower median instance count among
108 centers at this density. On requalified Kazan, UE 5.9 Development
at 2560x1440 on D3D12 and an RTX 4070 recorded 48 arrivals between
23.09 and 49.27 ms from the 35 m boundary. Detail produced 432 instances
in 32 components per visit and released them on departure. With Assembly
disabled all eight World guards blocked entry and produced zero instances.

The second comparison reversed launch order on the same package.
All four automation JSON reports passed and the frame CSVs were complete.
The packaged HTML report template failed to load.

| Launch order | Massing resident p95 (ms) | Detail resident p95 (ms) |
|---|---|---|
| Massing first | 18.11 / 14.57 / 16.12 | 15.63 / 13.54 / 13.16 |
| Detail first | 15.65 / 23.09 / 15.24 | 21.01 / 15.84 / 23.80 |

Both modes met 16.67 ms on four of six visits. Slow frames tracked
render-thread time. The cause remains unknown. For attribution in
Unreal Insights, compare a slow massing visit with a passing visit and
matching detail using the same package, cohort, path and both orders.
Separate the approach from each 600-frame resident interval. Identify
the work or wait responsible before assigning an owner or increasing
density. Record non-reproduction if the miss cannot be captured.
City-wide and Shipping performance remain open.
