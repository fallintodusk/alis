# Canonical World Compilation

Owns the deterministic transformation from accepted provider-preserving
receipts into provider-neutral ALIS terrain and feature cells. It does not
acquire provider data or create Unreal assets.

## Contents

- [Flow](#flow)
- [Layout](#layout)
- [Commands](#commands)
- [Profiles and incremental compilation](#profiles-and-incremental-compilation)
- [Grids and provenance](#grids-and-provenance)
- [OSM feature interpretation](#osm-feature-interpretation)
- [Promotion and verification](#promotion-and-verification)

## Flow

```text
accepted source receipt + compilation profile + authored overlay
    -> provider adapter
    -> canonical metric terrain and ALIS feature identities
    -> compiler-cell ownership and portable artifact descriptors
    -> deterministic validation and evidence reports
```

Every compiler profile declares its terrain-surface policy explicitly. Authored
overlays use only the current schema and carry their grid and provenance; the
compiler does not supply legacy defaults or upgrade old inputs.

The [refinement child](refinement/README.md) owns post-canonical surface
construction and qualified feature-child selection. Its documentation separates
pure candidates from admitted selection; neither changes base compilation or
compile-only promotion.

## Layout

| Path | Responsibility |
|---|---|
| [Contracts](contracts/README.md) | Canonical features, terrain, cells, coverage, reports, and results |
| [refinement/](refinement/) | Separately authenticated post-canonical final-surface operation |
| `app/adapters.py` | Provider record to canonical semantic mapping |
| `app/surface_context.py` | Source-qualified crossing and constructed-water meaning; explicit unresolved metric constraints |
| `app/spatial.py` | Quantization, fixture transform, grid and cell identity |
| `app/projection.py` | Pinned OGR projection and production geometry admission |
| `app/membership.py` | Exact geometry-to-cell membership and fixture differential seam |
| `app/terrain.py` | Pinned GDAL alignment plus core-and-halo cell extraction |
| `app/terrain_surface.py` | Final Terrain -> Water -> hydro -> authored-patch surface projection and named semantic weights |
| `app/terrain_water_coverage.py` | Continuous footprint/quad support and explicit water-conditioning quality refusal |
| `app/raster_dependencies.py` | Exact bilinear source pixels and cell-local component dependencies |
| `app/features.py` | Semantic ownership, cell representations, and overlays |
| `app/buildings.py` | Logical Building association, coverage, and effective massing volumes |
| `app/water.py` | Profile-owned water admission, grouping, width, and surface Z |
| `app/water_geometry.py` | Canonical-grid polygon sampling and visible ribbon subtraction |
| `app/water_terrain_dependencies.py` | Terrain-consumed sample changes selecting dependent Water source groups |
| `app/incremental.py` | Impact derivation, profile growth, and accepted-base merge |
| `app/lineage.py` | Reuse compatibility, source lineage, and overlay delta derivation |
| `app/validation.py` | Structural, provenance, topology, and boundary gates |
| `app/artifacts.py` | Cell artifact storage, accepted-base reuse, and atomic promotion |
| `app/reports.py` | Provenance, attribution, rejection, validation, and diff reports |
| `app/pipeline.py` | Profile/run contracts and full or incremental orchestration |
| `app/source.py` | Public accepted-receipt consumer boundary |
| `app/control_network.py` | Geodetic control qualification and error gates |
| `app/territory_admission.py` | Cross-contract territory admission and owner confinement |
| `app/promotion.py` | Persistent canonical authority promotion and reuse |
| [tests/](tests/README.md) | Determinism, incremental, overlay, coordinate, and failure checks |

## Commands

```powershell
python -S tools/World/CanonicalCompilation/bootstrap.py run --profile Plugins/World/ProjectWorldTestData/Data/Profiles/CanonicalCompilation/synthetic_two_cell.compile.json --dry-run
python -S tools/World/CanonicalCompilation/bootstrap.py run --profile Plugins/World/ProjectWorldTestData/Data/Profiles/CanonicalCompilation/synthetic_two_cell.compile.json
python -S tools/World/CanonicalCompilation/bootstrap.py run --profile Plugins/World/ProjectWorldTestData/Data/Profiles/CanonicalCompilation/synthetic_representative_v1.compile.json
python -S tools/World/CanonicalCompilation/bootstrap.py run --profile Plugins/World/ProjectWorldTestData/Data/Profiles/CanonicalCompilation/synthetic_territory_twin.compile.json
python -S tools/World/CanonicalCompilation/bootstrap.py run --profile Plugins/World/ProjectWorldData/Data/Profiles/CanonicalCompilation/kazan_p0.compile.json
python -S tools/World/CanonicalCompilation/bootstrap.py run --profile Plugins/World/ProjectWorldData/Data/Profiles/CanonicalCompilation/kazan_representative_v1.compile.json
python -S tools/World/CanonicalCompilation/bootstrap.py controls --profile Plugins/World/ProjectWorldData/Data/Controls/kazan_territory_v1.control.json
python -S tools/World/CanonicalCompilation/bootstrap.py admit --profile Plugins/World/ProjectWorldData/Data/Profiles/CanonicalCompilation/kazan_territory_v1.compile.json
python -S tools/World/CanonicalCompilation/bootstrap.py promote --profile <compiler-profile> --result <accepted-compile-result>
python -S tools/World/CanonicalCompilation/bootstrap.py authority --profile <compiler-profile>
python -S tools/World/CanonicalCompilation/bootstrap.py materialize --profile <compiler-profile>
python -m unittest discover tools/World/CanonicalCompilation/tests -t tools
```

Common Check uses the [shared unittest runner](../README.md#layout-rule)
with the same discovery root as the serial command above. Compiler tests
that need their own pool finish before up to eight workers start. Keep
mutable caches and locks inside each test's temporary directory. Concurrent
writers in one test share that directory.

## Profiles and incremental compilation

P0 and representative compiler profiles are independent runtime SOTs. They
may share an immutable provider snapshot and grid, but they keep separate
profile identities, source receipts, outputs, and acceptance routes.

World profiles and fixture inputs belong to their production or test data
plugin, not this generic tool. Pass their repository-relative JSON path to
`--profile`. Each compiler
profile also carries an explicit repository-relative `source_profile` path and
explicit overlay path; the declared IDs must match the files they resolve to.
Coverage records `world_data_plugin`, which generic Unreal and script adapters
use to derive content/data roots from the plugin's UE descriptor.

Territory profiles additionally reference their control and budget documents.
`admit` resolves all four contracts under one owner, proves matching IDs,
CRS/datum/transform, derived cell bounds, source halo/coverage, engine origin,
control receipt, and hard source/cell ceilings. `promote` invokes the same gate
and then enforces hard measured compile ceilings; it cannot bypass admission.

Incremental compilation requires an accepted base. Terrain and feature
compatibility are evaluated independently. Multi-raster terrain cells store
only the component semantic identities touched by their core plus halo;
changed components rebuild those cells while unrelated components and all
features remain reusable. OSM snapshot/content change rebuilds or compares
features without invalidating compatible terrain. Optional terrain bounds use
the canonical CRS, and explicit provider feature IDs are authoritative precise
change scope:

```powershell
python -S tools/World/CanonicalCompilation/bootstrap.py run `
  --profile synthetic_two_cell `
  --base-result <accepted-compile-result> `
  --terrain-change-bounds 600,600,800,800
```

Use `--feature-change-id provider/id` for a known precise vector delta. Without
an explicit vector scope, changed current feature semantics are compiled and
compared against the accepted base, and only changed cell documents are
rewritten. Structural grid/compiler/source-contract changes still fail closed
to the affected layer's full rebuild. Unselected outputs are receipt-verified
and byte-reused.
Terrain and feature lineages also carry separate profile-contract hashes.
Raster sampling changes invalidate terrain; water semantics invalidate
features without coupling unrelated profile fields to both layers.
When Terrain is rebuilt, Water reuse compares its pre-conditioning `water_fit`
samples. Changed polygon grid nodes, the actual clipped `PointOnSurface`
fallback, or flowing-axis knot samples select the dependent source groups
through the existing partial compile/merge route. Halo support participates;
final hydro/authored surface changes alone and profile-constant Water do not.
Unchanged quantized fitting inputs retain their Water outputs. This dependency
selection does not admit a different Ground source or qualify geographic joins.
An incremental feature run always recomputes the complete target-relevant
water prepass. It merges that small result with the requested non-water delta
and semantic-diffs cell documents, so polygon/ribbon dependencies remain exact
without recompiling the complete feature estate.
Dependent output invalidation therefore does not imply fitting work is fully
local; the existing complete Water prepass is retained.
Compilation writes to staging, validates the complete output, and atomically
promotes `compile_result.json` last.

## Grids and provenance

Production terrain uses one pinned GDAL warped VRT over the profile's fixed
canonical alignment-cell domain and reads only selected pixel windows. Growing
the target-cell set inside that domain cannot change its transform context.
Production feature projection, validity, and exact cell intersection use pinned
OGR/GEOS. Ownership considers only cells the geometry actually intersects. The
fixture-only affine and small road-clipping primitive are guarded by
differential tests against that industrial authority.

Every terrain and feature artifact carries its compiler, execution environment,
source snapshot/result/area, raster, and overlay lineage. Feature cells carry
the stable source/generator contract identity; the complete current feature-set
semantic hash is run-level authority. A local feature update therefore does
not rewrite unrelated cell lineage, and its accepted result remains reusable
as the next incremental base. Reused cells retain their original lineage;
coverage and provenance reports expose the effective union without rewriting
the source-ledger SOT.

Each terrain cell additionally freezes the raster snapshot used for Z, its
vertical datum, source accuracy/confidence, and the half-height-quantization
sampling residual. After Water compilation, the compiler preserves the sampled
terrain as `water_fit`, derives the final hydro-conditioned and authored terrain
surface, and emits the `ground` and `hydro_transition` semantic weights. Surface-
anchor resolution and Unreal realization consume this cell-local authority, not
feature/control provenance and not a realized engine terrain actor.

Explicitly unknown source accuracy remains `null`; known heights do not imply a
known geographic error bound. Native Terrain loading preserves that state and
accuracy-dependent surface-snap placement refuses it. A coherent replacement
from qualified Ground uses the existing
[pre-Water refinement contract](terrain_refinement.md#coherent-qualified-ground-base),
with distinct effective lineage rather than claiming a fresh raw source run.

Continuous Water support and conditioning-policy authority are defined in the
[territory contract](../../../Plugins/World/ProjectWorld/docs/territory_contract.md#geospatial-authority).
The compiler reuses prepared footprint bounds and segments for finalization and
old/new Water influence selection, constrains incident
quads including the shared halo support ring, and validates all candidate cells
before replacing any input cell. Additional conditioning without accepted
`terrain_surface.water_conditioning_limits` refuses explicitly. No production
limits or constrained-triangle representation are implied by the implementation.

P0 remains bounded to its original single-raster source. Territory profiles
use an admitted multi-raster mosaic plus cell-local actual pixel dependencies,
so one component change selects only cells whose core or halo samples touch
that component. A provider snapshot or contract change still follows the
declared layer invalidation rules rather than a filename or tile-wide guess.

Compilation profiles are the exact grid SOT. `grid_id` derives from CRS,
datum, stable vertical origin, horizontal origin, spacing, quantization, cell
dimensions, operation halos, and grid version. The vertical origin is an
explicit height-encoding and placement baseline; it is never recomputed from
the minimum height in a compilation. Compiler cell identity is independent of
acquisition bounds, place names, provider partitions, and Unreal World
Partition settings.

P0 admits one vector authority. Duplicate canonical identities reject rather
than being silently conflated. Roads, buildings, water, land cover, vegetation
areas, and explicit foliage points receive provider-neutral identities and cell
membership. A cross-cell feature belongs to the lexicographically smallest
intersecting integer `(cell_x, cell_y)` coordinate, so vertex density cannot
move ownership. Alternate sources require explicit adapters and policies
without changing the canonical grid. Linear road and water fragments must
share exact clipped endpoints. Polygonal water is stored once under its owner;
adjacent cells reference that authority and must derive the same exact
quantized segment on their common cell edge.

## OSM feature interpretation

The [feature adapter](app/adapters.py) records the source element's type
and ID with its provider, release and snapshot. It estimates road width
from the highway class even when OSM supplies a `width` tag.

For each building volume the adapter resolves two dimensions independently.

| Dimension | Preferred tag | Estimate | Default |
|---|---|---|---|
| Top above ground | `height` | `building:levels` times 3 m | Class-based height |
| Base above ground | `min_height` | `building:min_level` times 3 m | 0 m |

The parser reads bare numbers as metres and accepts an optional `m` suffix.
OSM [allows feet and inches](https://wiki.openstreetmap.org/wiki/Key:height).
The adapter cannot parse that notation, so it tries the level count and
then the default. Each volume records the basis for both dimensions.

### Building massing

SourceIngestion [preserves outline and part roles](../SourceIngestion/app/osm_building_relations.py)
from `type=building` relations. The [building compiler](app/buildings.py)
uses the relation ID to group its outlines and parts. Only parts without
explicit membership qualify for spatial association. A spatial index narrows
the candidates before an exact `ST_Covers` check. All containing outlines
must resolve to one logical building. The compiler reports ambiguous parts,
orphan parts and relations missing an outline.

Each logical building keeps its relation or outline ID and an ordered list
of volumes. When valid parts cover the footprint, only the parts supply
volumes. If coverage is incomplete or a part fails the vertical range check,
ALIS uses the outlines alone. It rejects the building if the selected
volumes fail validation. This fallback is specific to ALIS.
The [OSM Simple 3D Buildings convention](https://wiki.openstreetmap.org/wiki/Simple_3D_Buildings)
excludes the outline from 3D rendering when parts exist.

With building preparation enabled, an authored site override can set
`height_m` on a building with one effective volume. Preparation records
`height_basis` as `authored` and checks the height against the volume's
minimum and the profile maximum. A multipart building takes its overall
height and basis from the tallest effective volume, using volume order to
break ties. An authored overall height cannot identify which of several
volumes to change and is refused.

### Surface context and metric resolution

Road and Water attributes carry `surface_context` version 1. CanonicalCompilation
maps supplied bridge, tunnel, ford, covered and relative-layer evidence before
provider details leave the semantic boundary. It preserves constructed fountain,
pool, basin and reservoir context separately from Water class and surface fitting.
Missing evidence stays `unknown`; contradictory bridge/tunnel evidence stays
`conflicting`. The OSM `natural=water` key does not establish natural origin.

```text
SourceIngestion admitted properties
    -> canonical adapter / surface_context
        -> typed relative meaning + source-tag evidence + unresolved requirements
        -> separate, qualified metric surface decision
            -> owned Road / Water / Terrain realization
```

Relative layers are ordering indices, never metre offsets. `covered=yes` alone
does not establish a tunnel. Source `ele` is retained as evidence and requests
vertical-datum qualification; the mapper does not use it as a canonical height.
Source tags are provenance, not runtime rules. Unsupported values remain
observable through `unresolved`; malformed/nonfinite evidence refuses.

For an original projected LineString, `source_nodes` retains the native ordered
`provider_node_id` and canonical XY before Water's visible-ribbon clipping.
IDs are qualified by the containing feature's provider/snapshot source reference
and the containing bundle's CRS. Missing sequences and polygon rings emit an
empty array; rotated area rings must not receive positional node identities.
Repeated IDs are permitted at the same XY, and distinct IDs at equal XY remain
distinct. Count, integer-identity and coordinate conflicts refuse. This evidence
does not retain every tagged junction control or establish hydraulic continuity.

This mapping preserves evidence; it does not implement elevated Road profiles,
basin elevations, hydraulic junction continuity or a new terrain-conditioning
policy. Those consumers must not claim resolution from classification alone.
Existing immutable bundles have their original narrower semantics and retain
their exact lineage. Updating ordinary compilation changes its implementation
fingerprint and still requires source-level acceptance before promotion; this
annotation is not a substitute for that replay. The separately authenticated
refinement route cannot silently insert historical tags into the base.

Water policy is data-owned by the compiler profile. It makes exact decisions
for class, modifier, source ID, surface behavior, group membership, width, and
surface function; reusable compiler code does not infer from names or
proximity. A flowing polygon and its ordered source centerlines form one
authority before Z fitting and cell clipping. The polygon owns visible XY,
and only uncovered tails can remain as ribbons. Width resolves before geometry
suppression. Polygon authority is expanded by half the resolved width plus a
profile clearance using the pinned round-cap/round-join buffer contract; the
stored final ribbon footprint records zero polygon overlap and owns cell
membership. A cell touched only by the footprint references the same
feature-level centerline, width, and surface function; widening or narrowing
dirties the union of old and new surface cells. Width uses a valid
metric source value first, then a profile value whose accuracy is explicitly
`heuristic_visual_not_surveyed`.

Water classification and width resolution run before target pruning. Final
polygon/ribbon surfaces establish relevance, so a centerline outside the grid
can still own an edge-cell surface. Only that footprint-only case may use the
authenticated terrain halo for its Z fit; insufficient halo fails closed.
Polygon-suppressed axes keep an explicit hidden marker through this prepass and
cannot reappear as untyped raw lines.

Kazan v1 uses the operator-approved median of canonical terrain samples for
standing water. Flowing water uses 30 m axis samples, a five-sample rolling median with
shrinking endpoint windows, and a downstream non-increasing L1 isotonic fit.
Quantiles use linear R7 interpolation; an L1 tie chooses the lower elevation.
XY knots and Z are quantized by the grid contract. Production polygon
membership is rasterized onto those exact grid centers by the authenticated
GDAL toolchain; overlapping sample ownership rejects. A polygon with no grid
sample uses `PointOnSurface` only after clipping to the canonical terrain
envelope and records low-confidence derived accuracy. These are deterministic
visual geographic approximations, not surveyed water levels.

`tests/test_water_terrain_dependencies.py` compares cold and incremental compiler
outputs after a raster-only change. It covers polygon nodes, off-footprint
fallback support, flowing groups and halos, unchanged neighbors, exact feature
dirty scope, no-op and quantized-equivalent reuse. Its small synthetic
SourceBundle fixture exercises compilation and pinned native geometry; it does
not establish provider admission or playable geographic quality. Run with the
World execution environment's Python:

```powershell
python -B -m unittest tools.World.CanonicalCompilation.tests.test_water_terrain_dependencies
```

## Promotion and verification

Metrics and the final result are observational and excluded from D1. The
coverage semantic hash is D0; canonical JSON and deterministic reports are
D1; declared terrain and feature artifacts are D2. The default output under
ignored `tmp/world/canonical_compilation/` is candidate or fixture storage,
not production authority. A production run must be explicitly promoted under
the owning data plugin's `Data/Canonical/` root after complete validation.
Promotion writes one deterministic content-addressed ZIP plus a small active
index. It first verifies every accepted output, then packs the deterministic
compiler outputs and normalized receipt; observational timing metrics remain
outside D1 and the bundle. Raw provider payloads are forbidden. `authority`
verifies every packed byte and current compiler-profile identity; `materialize`
authenticates the bundled admission/control/source-plan receipts and current
human-edited input hashes without rerunning old evidence through newer tools.
`materialize` restores an ignored authenticated tree without recompiling. An optional
selected feature refinement has a separate effective content identity and returns
its real `refinement_result.json`; base-only authority returns `compile_result.json`.
Both cached receipts and all cached outputs must match their pinned authority.

The archive reader checks membership, sizes and digests before dispatching
feature bytes. Large archives use a bounded process pool for document validation.
Small archives and nested calls stay serial. Both paths use the same base or
refinement rules and report failures in archive inventory order. Schema reuse
within a process never replaces per-document validation.
The [effective-authority candidate contract](terrain_refinement.md#effective-authority-candidates)
owns preparation and production-activation limits. Base promotion refuses to
silently replace an authority with a selected child.
Cell identities,
per-cell hashes, lineage, and dirty selection stay inside the bundle, so
storage packing does not change regeneration or world semantics. Canonical ZIP
files are persistent Git LFS artifacts; the public text mirror excludes them.
