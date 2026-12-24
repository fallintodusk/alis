# OSM2World reconstruction contract (draft)

[Reconstruction requirements and reuse](#reconstruction-requirements-and-reuse) | [Contribution priorities](#proposed-integration-and-contribution-priorities) | [Prepare](#prepare) | [One building](#one-building) | [Geographic area](#geographic-area) | [Technical guarantees](#technical-guarantees)

ALIS plans to run OSM2World (O2W) offline before Unreal packaging. An
editor can preview batches as they arrive. A game can read prepared data
without Java. The same interface could support on-demand reconstruction
in the future.

This draft describes the interface ALIS would like to consume. Our first
proposed upstream contribution is a way to read accepted doors and windows
with their parent walls and levels through the [existing Java API](diagrams/main.md).
ALIS can implement the session, delivery, caching and storage around that API.
The contribution can proceed independently of the snapshot format and
[exchange schema](exchange.schema.json).

## Proposed reconstruction and delivery

```mermaid
flowchart LR
    S["Geographic sources<br/>OSM, elevation and measurements"] --> O[OSM2World integration]
    A["Application<br/>e.g. ALIS"] -->|Configuration and request| O
    O -->|Progress and diagnostics| A
    O -->|Optional batches| A
    O -->|Terminal result and optional snapshot reference| A
    O -->|Publish| P[(Committed snapshot)]
    P -.->|Replay| O
    P -->|Direct selective read| A
```

The application can receive live batches, request a snapshot replay or
read selected records directly without O2W. With persistence alone, the
successful result points to the manifest and no batches are sent. All
three paths use the same records and allow selective processing.

## Reconstruction requirements and reuse

We tested O2W [master `ac4473c`](https://github.com/tordanik/OSM2World/tree/ac4473ce0c107c4ab42385bff8fb23fc0169445c)
and [terrain `32ca9bd`](https://github.com/tordanik/OSM2World/tree/32ca9bd23470e7d3b395481185e2a4881aed8ef7)
on [one mapped building](#one-building) and synthetic controls. The table
compares ALIS migration requirements with the support we found.

| Area | Reconstruction requirements | Existing O2W support | What remains to verify |
|---|---|---|---|
| Buildings | Dimensioned components for modular assembly and instancing | Public [part footprints](https://github.com/tordanik/OSM2World/blob/ac4473ce0c107c4ab42385bff8fb23fc0169445c/core/src/main/java/org/osm2world/world/modules/building/BuildingPart.java#L513-L516), [level heights and relative elevations](https://github.com/tordanik/OSM2World/blob/ac4473ce0c107c4ab42385bff8fb23fc0169445c/core/src/main/java/org/osm2world/world/modules/building/LevelAndHeightData.java#L45-L91) | Reusable definitions, placements and finished clearances |
| Openings | Exact cutouts and frame dimensions for interchangeable doors and windows | Both tested revisions [fitted mapped openings](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/WallSurface.java#L155-L169) at LOD2 and LOD4. Automatic windows used flat textures at LOD2 and geometry at LOD4 on the test facade. | Public access to accepted cutouts, parent walls and frame dimensions |
| Materials | Material sources, inheritance and overrides to vary finishes on shared geometry | Public raw and effective part tags. Both revisions applied parent finishes and part overrides. | Derivation history and texture mapping through export |
| Terrain | Ground contacts to support foundations and align thresholds with approaches | Elevations and, on `terrain`, [entrance connectors and ground contact](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/world/modules/building/Building.java#L137-L152) | Foundation coverage and threshold alignment |
| Corrections | Measurements and adjustment limits to correct geometry within physical constraints | Elevation constraints and fallback rules | External observations, adjustment limits and correction history |
| Provenance | Sources and rules for each property to reproduce corrections | OSM identifiers and tags. Master can add level metadata to meshes with `exportLevels=true`. | Traceability of inferred and corrected values |
| Delivery | Bounded batches for previews and independent snapshots for selective loading | Java scene, progress, PBF instances, glTF and tiles | Bounded delivery, semantic snapshots and replay |
| Incremental reconstruction | Selective regeneration and block reuse to avoid rebuilding an entire city | CLI scene reuse and procedural geometry caching | Invalidation of affected dependencies across revisions |

### Proposed integration and contribution priorities

- **P0 - Reuse.** ALIS plans to reuse O2W footprints, levels, elevations,
  opening placement and material inheritance. ALIS must preserve mapped
  openings during ingestion and carry resolved levels through assembly.
- **P1 - Expose accepted openings.** Provide the parent wall, level, cutout
  polygon, dimensions, inset and placement after fitting. The tested
  [Java scene and output paths](diagrams/main.md) exposed no complete list.
  Source nodes alone include rejected candidates and omit generated windows.
- **P1 - Investigate component reuse.** Check whether existing models can
  represent shared definitions, stable occurrence IDs and transforms for
  instancing. The tested buildings yielded no component instances in Frontend PBF.
- **P2 - Extend terrain alignment.** Check foundation support and align
  thresholds with the resolved approach within configurable tolerances.
  On two synthetic slopes, ground at the entrance exceeded the threshold
  by 0.108 m and 1.009 m on both revisions.
- **P2 - Configure reconstruction.** Allow applications to set numeric
  defaults and source priorities per property. Record the source or rule
  behind each value. The two revisions agreed on the test facade layout
  when window dimensions and level heights were explicit.
- **P3 - Evaluate scale.** Measure peak memory and delivery time, test
  selective [snapshot reads](snapshot.md) and compare dependency-aware
  regeneration with a full reconstruction.

ALIS can contribute the implementation and regression fixtures. The first
shared decision is where the Java API should expose the fitted openings.
Stable component identities and terrain correction policies can be decided
separately.

## Prepare

```text
prepare(configuration) -> session
session.reconstruct(request, context) -> result
session.close()
```

- `prepare` validates source revisions, rules, budgets and snapshot storage
  for a reusable session.
- `reconstruct` checks snapshot eligibility before conversion. Each request
  specifies WGS84 bounds and a projected output frame with a vertical datum.
  It has its own optional progress, diagnostic and decision callbacks
  (`onProgress`, `onDiagnostic`, `onDecision`) and cancellation token.
  Register `onBatch(batch)` to stream records and return `continue` or
  `abort`. Set `persist` to publish a snapshot. A batch abort or cooperative
  cancellation before publication returns `cancelled`.
- `close` releases session resources after the last result.

<details>
<summary>Configuration for both requests</summary>

**Configuration**

```json
{
  "sources": {
    "local-map": {
      "kind": "osm", "uri": "local-map.osm.pbf", "revision": "2026-08-31",
      "snapshotId": "input-1", "rightsRef": "sample-rights", "bytes": 1024,
      "sha256": "1111111111111111111111111111111111111111111111111111111111111111"
    },
    "local-ground": {
      "kind": "ground", "uri": "local-ground.tif", "revision": "g1",
      "snapshotId": "input-2", "rightsRef": "sample-rights", "bytes": 2048,
      "sha256": "2222222222222222222222222222222222222222222222222222222222222222",
      "frame": {"xy":"EPSG:32618","z":"EPSG:3855","unit":"m"},
      "extent": [591260,4506620,591340,4506690], "registration": "post"
    },
    "area-map": {
      "kind": "osm", "uri": "area-map.osm.pbf", "revision": "sample",
      "snapshotId": "input-3", "rightsRef": "sample-rights", "bytes": 3072,
      "sha256": "3333333333333333333333333333333333333333333333333333333333333333"
    },
    "area-ground": {
      "kind": "ground", "uri": "area-ground.tif", "revision": "sample",
      "snapshotId": "input-4", "rightsRef": "sample-rights", "bytes": 4096,
      "sha256": "4444444444444444444444444444444444444444444444444444444444444444",
      "frame": {"xy":"EPSG:32639","z":"EPSG:3855","unit":"m"},
      "extent": [320000,6100000,450000,6250000], "registration": "post"
    }
  },
  "rules": {
    "standard": {
      "revision": "fit", "styleRevision": "exterior", "floorHeightM": 3,
      "maxFetchRequests": 8, "maxFetchBytes": 4194304,
      "priority": {"topHeight": ["osm"], "terrain": ["ground"],
                   "approachZ": ["ground"], "deck": ["osm"]},
      "allowEstimates": ["footprint", "topHeight", "baseHeight", "levels", "placements", "openings", "materials"],
      "toleranceM": {"approachZ": 0.02, "sharedEdges": 0.01, "foundationSupport": 0.1},
      "maxAdjustmentM": 0.1, "adjustmentLimitsM": {"approachZ": 0.05},
      "solver": "surface-fit",
      "constraints": ["foundationSupport", "thresholdAccess", "bridgeClearance",
                      "approachJoins", "levelWater", "nonRisingFlow"]
    }
  },
  "maxWorkingBytes": 1073741824,
  "delivery": {"maxBatchObjects": 256, "maxBatchBytes": 4194304},
  "snapshotRoot": "snapshots"
}
```

</details>

## One building

[Way 250440683](https://api.openstreetmap.org/api/0.6/way/250440683/1.json)
maps a height of 7.5 m and gives no level count or window positions.
Both O2W revisions inferred three levels. At LOD4, the default rules
disabled automatic windows on all four walls, so neither revision generated
window candidates. The ALIS planner placed 35 procedural window panels.
This difference illustrates why applications need configurable defaults
and a record of which details were inferred.

The draft request selects the way by `objectId` within the input bounds
and streams the building, component definitions and supporting terrain.
The openings below illustrate the proposed payload.

| Property | Value | Origin |
|---|---|---|
| Original footprint | 85.0452 m2 | Mapped outline projected and rounded to centimetres |
| Assembly footprint | 83.7766 m2 | [Planner fit](../../../../Plugins/World/ProjectBuildingAssembly/Tests/README.md#source-bound-native-case) with a 0.03 m inset per side |
| Height | 7.5 m | Mapped |
| Levels | 3 x 2.50 m | Inferred from height and nominal storey height |
| Clear heights | 2.35, 2.35, 2.20 m | Calculated after floor and roof slabs |
| Wall module width | 1.9713 m | Calculated for eight equal bays |
| Door and window frames | 1.08 x 2.19 m and 1.18 x 1.18 m | Illustrative outer dimensions |
| Entrance threshold | 0.15 m above ground | Illustrative contact |

The application can select a door asset using the frame dimensions and
place it using the supplied transform. It owns collision and interaction.

<details>
<summary>Building request, batch excerpt and result</summary>

**Request**

```json
{
  "requestId": "building-1",
  "sources": {"osm": "local-map", "ground": "local-ground"},
  "bounds": {"minlat": 40.70562, "minlon": -73.91942, "maxlat": 40.70588, "maxlon": -73.91902},
  "objectId": "way/250440683",
  "layers": ["buildings", "terrain"], "detail": "components",
  "frame": {"xy": "EPSG:32618", "z": "EPSG:3855", "unit": "m"},
  "rules": "standard",
  "require": ["completeObjects", "levelHeights", "openingFits", "entranceContact"],
  "cache": "reuse", "persist": false
}
```

The example uses the ALIS planner's 3 m nominal storey height, 0.15 m
slabs and equal-width bays. These choices illustrate one assembly policy.
The contract preserves mapped levels and allows other reconstruction rules.
Source receipts, ground and openings are illustrative.

**Batch**

```json
{
  "sequence": 0,
  "definitions": [
    {
      "id": "bay", "role": "wall", "size": [1.971327383225, 0.18, 2.35],
      "wall": {"baseline": [[0,0],[1.971327383225,0]], "thicknessM": 0.18,
               "bottom": [[0,0],[1.971327383225,0]], "top": [[0,2.35],[1.971327383225,2.35]]},
      "materials": {"face": {"id":"brick","sourceTags":{},"basis":"default","styleRevision":"exterior"}}
    },
    {
      "id": "entry", "role": "door", "size": [1.08, 0.12, 2.19],
      "materials": {"leaf": {"id":"oak","sourceTags":{},"basis":"default","styleRevision":"exterior"}}
    },
    {
      "id": "light", "role": "window", "size": [1.18, 0.1, 1.18],
      "materials": {"pane": {"id":"glass","sourceTags":{},"basis":"default","styleRevision":"exterior"}}
    }
  ],
  "objects": [
    {
      "kind": "terrain", "id": "pad", "surface": "ground", "sourceIds": ["patch-1"], "tags": {},
      "bounds": [591286,4506643,591313,4506667],
      "vertices": [[591287.19690949,4506657.192795007,10],[591304.67948543,4506643.837663465,10],[591311.964102635,4506653.373613978,10],[591294.481526694,4506666.728745519,10]],
      "triangles": [[0,1,2],[0,2,3]],
      "provenance": {
        "/vertices": [{"source":"ground","sourceId":"patch-1","revision":"g1","method":"measured"}]
      }
    },
    {
      "kind": "building", "id": "way/250440683", "sourceIds": ["way/250440683"],
      "tags": {"building":"yes","height":"7.5"}, "supportZ": 10, "supportIds": ["pad"],
      "outline": {"outer": [[591291.36,4506657.75],[591303.94,4506648.14],
        [591307.20,4506652.41],[591294.62,4506662.02],[591291.36,4506657.75]], "holes":[]},
      "parts": [{
        "id": "p", "sourceId": "way/250440683", "role": "outline",
        "footprint": {"outer": [[591291.402051419,4506657.755628333],[591303.934371667,4506648.182051419],
          [591307.159148309,4506652.403455182],[591294.626828061,4506661.977032096],[591291.402051419,4506657.755628333]], "holes":[]},
        "baseHeight": 0, "topHeight": 7.5,
        "levels": [
          {"id":"l0","type":"aboveGround","levelHeight":2.5,"floorZ":10.15,"clearHeight":2.35},
          {"id":"l1","type":"aboveGround","levelHeight":2.5,"floorZ":12.65,"clearHeight":2.35},
          {"id":"l2","type":"aboveGround","levelHeight":2.5,"floorZ":15.15,"clearHeight":2.2}
        ]
      }],
      "placements": [
        {"id":"a","definitionId":"bay","partId":"p","levelId":"l0",
         "pose":{"origin":[591291.402051419,4506657.755628333,10.15],"yawDeg":-37.376606427}},
        {"id":"b","definitionId":"bay","partId":"p","levelId":"l0",
         "pose":{"origin":[591294.535131481,4506655.362234104,10.15],"yawDeg":-37.376606427}},
        {"id":"door","definitionId":"entry","partId":"p","levelId":"l0",
         "pose":{"origin":[591291.774415205,4506657.508927427,10.15],"yawDeg":-37.376606427}},
        {"id":"window","definitionId":"light","partId":"p","levelId":"l0",
         "pose":{"origin":[591294.873832654,4506655.153832396,10.95],"yawDeg":-37.376606427}}
      ],
      "openings": [
        {
          "occurrenceId":"door", "wallId":"a", "sillZ":10.15, "inset":0.03, "frameDepth":0.12,
          "cutout":{"outer":[[0.4356636916,0],[1.5356636916,0],[1.5356636916,2.2],
                             [0.4356636916,2.2],[0.4356636916,0]],"holes":[]},
          "outerWH":[1.08,2.19], "clearWH":[0.96,2.1],
          "approachSurfaceId":"pad", "contact":[591292.185321435,4506657.157279775,10]
        },
        {
          "occurrenceId":"window", "wallId":"b", "sillZ":10.95, "inset":0.04, "frameDepth":0.1,
          "cutout":{"outer":[[0.385663692,0.79],[1.585663692,0.79],[1.585663692,1.99],
                             [0.385663692,1.99],[0.385663692,0.79]],"holes":[]},
          "outerWH":[1.18,1.18], "clearWH":[1.04,1.04]
        }
      ],
      "provenance": {
        "/outline": [{"source":"osm","sourceId":"way/250440683","revision":"2026-08-31","method":"mapped"}],
        "/supportZ": [{"source":"ground","sourceId":"patch-1","revision":"g1","method":"measured"}],
        "/parts/0/footprint": [{"source":"osm","sourceId":"way/250440683","revision":"2026-08-31",
                                "method":"inferred","rule":"inscribed-rectangle","parameters":{"insetM":0.03}}],
        "/parts/0/baseHeight": [{"source":"osm","sourceId":"way/250440683","revision":"2026-08-31",
                                "method":"default","rule":"ground-level"}],
        "/placements": [{"source":"osm","sourceId":"way/250440683","revision":"2026-08-31",
                         "method":"inferred","rule":"fit-bays",
                         "parameters":{"maxPanelWidthM":2,"wallThicknessM":0.18}}],
        "/parts/0/topHeight": [{"source":"osm","sourceId":"way/250440683","revision":"2026-08-31",
                               "method":"mapped"}],
        "/parts/0/levels": [{"source":"osm","sourceId":"way/250440683","revision":"2026-08-31",
                            "method":"inferred","rule":"fit-storeys",
                            "parameters":{"floorHeightM":3,"floorSlabM":0.15,"roofSlabM":0.15}}],
        "/openings": [{"source":"osm","sourceId":"way/250440683","revision":"2026-08-31",
                       "method":"default","rule":"standard",
                       "parameters":{"styleRevision":"exterior"}}],
        "/openings/0/contact": [{"source":"ground","sourceId":"patch-1","revision":"g1","method":"measured"}]
      }
    }
  ]
}
```

**Result**

```json
{
  "requestId": "building-1", "status": "complete", "revision": "m1",
  "reused": false, "coverageGaps": [], "diagnostics": []
}
```

</details>

## Geographic area

The same call can save the full [municipality of Kazan](https://www.openstreetmap.org/relation/367666).
WGS84 bounds cover relation version 65. The optional `boundaryId` limits
output to the municipality. Omit it for rectangular selection.

This request includes buildings, terrain, roads and water. A shared grid
controls terrain sampling and partitioning. With persistence enabled and
no batch callback, the result points to a [snapshot](snapshot.md). The
application can load individual objects or tiles without replaying the city.

<details>
<summary>Municipal request and result</summary>

**Request**

```json
{
  "requestId": "area-1",
  "sources": {"osm": "area-map", "ground": "area-ground"},
  "bounds": {"minlat": 55.59, "minlon": 48.80, "maxlat": 55.95, "maxlon": 49.40},
  "boundaryId": "relation/367666",
  "layers": ["buildings", "terrain", "roads", "water"], "detail": "components",
  "frame": {"xy": "EPSG:32639", "z": "EPSG:3855", "unit": "m"},
  "grid": {"origin": [379760, 6184170], "spacing": [30, 30], "cellQuads": [31, 31], "halo": 1},
  "rules": "standard", "require": ["completeObjects", "surfaceCoverage", "sharedEdges", "physicalContacts"],
  "cache": "reuse", "persist": true
}
```

**Result**

```json
{
  "requestId": "area-1", "status": "complete", "revision": "k1",
  "snapshot": "world/k1/manifest.json", "reused": false,
  "coverageGaps": [], "diagnostics": []
}
```

</details>

## Technical guarantees

<details>
<summary>Selection, source coverage and estimates</summary>

- Require `minlat < maxlat` and `minlon < maxlon`. A reader may return more
  data than requested. Retain the requested footprint for selection and
  select intersections even when all vertices lie outside it. Complete
  ways, rings and relation members with their roles before clipping output.
  Report missing IDs and exhausted fetch limits as gaps. An empty selection
  is valid only when coverage is known and no explicit target is missing.
- Resolve `boundaryId` from the selected OSM revision before filtering.
  Require a complete administrative relation inside the acquisition bounds.
  Preserve every outer ring and its holes. Exclude objects wholly inside
  holes and retain entire intersecting objects plus required dependencies.
  Report incomplete rings or insufficient bounds as gaps. Never substitute
  the rectangle. Deliver the resolved polygons in batch zero when streaming
  and as the manifest's `boundary` block when persisting.
- Resolve `objectId` against `sourceIds`, `relationId` and part `sourceId`
  within the selection. Require exactly one owning object on conversion
  and replay. Report missing or ambiguous owners as gaps.
- Resolve aliases against configured receipts. Try sources in property
  priority order. Check datum, post or pixel-center registration, valid
  samples and masks across the required area including halos. Preserve
  measured zeroes. A surface model needs explicit ground classification
  before use as ground. Record skipped sources and reasons. Apply
  `allowEstimates` to inferred and default values by property name, including
  fitted `footprint` and default `materials`. Preserve mapped values. If a
  required property cannot be resolved under the policy, return `partial`
  with a coverage gap. A snapshot using a prohibited estimate is ineligible
  for replay.

</details>

<details>
<summary>Components, coordinates and physical relationships</summary>

- Use unique part and placement IDs per building and level IDs per part.
  Link each level-specific placement to its part and level. Keep the
  opening and its wall on the same level. Define each reusable shape once
  with width, depth, height, geometry and material slots. Give each
  placement a stable ID, parent and transform. Preserve accepted cutouts,
  wall IDs, clear and outer dimensions, inset, frame depth and sill or
  threshold elevation.
  Apply occurrence material overrides by slot. Mapped and inherited
  materials identify the original tags, source object and revision.
  Defaults identify the style revision. Keep occurrence-specific evidence
  on overrides so unrelated buildings can share geometry.
- Convert O2W local X/Z through the scene's inverse [MapProjection](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/math/geo/MapProjection.java)
  into the requested horizontal CRS. Convert Y to the requested vertical
  datum. An unknown elevation reference leaves a coverage gap.
- Part heights are relative to support. Placement origins are local
  minimum corners in the request frame. Yaw increases counterclockwise
  from east. Wall X runs along the facade, Y inward and Z up.
  Fit frames inside wall cutouts at the specified inset. Check
  entrance contacts against the interpolated ground surface.
- For `foundationSupport`, resolve `supportIds` to ground. Check the
  complete bearing area excluding holes for gaps, overlaps and vertical
  deviation from the designed support within its tolerance. Recheck after
  corrections. Keep bridge decks separate from ground, report minimum
  vertical clearance at separated crossings and join approaches at their
  endpoints. Resolve attachments against their host IDs and recheck
  positions whenever the host moves. Keep standing water level and flowing axes non-rising downstream.
- Grid axes run east and north from the origin. Each tile has
  `cellQuads + 1 + 2 * halo` nodes per axis. Optional `tiles` select
  output grid cells and their O2W detail levels (0 to 4). Use global
  node indices across cells. Include the halo in coverage checks. Shared
  samples must agree within `sharedEdges`. Resolve a common edge profile
  before simplifying either side. Preserve contacts, IDs and edge positions
  across LODs and processing orders. Deliver each crossing object once.

</details>

<details>
<summary>Provenance and corrections</summary>

- Resolve provenance pointers within the delivered object. Trace outline,
  support, part footprint, base, top, levels, placements, openings and
  terrain vertices to request aliases and exact source revisions. Group
  values under one pointer only when they share a derivation. More specific
  paths override it, including entrance contacts. Record rules and parameters
  for inferred values and keep the original evidence through corrections.
- Apply the complete set of `observations` to original evidence. Limit
  movement by the smallest applicable global, property and observation cap.
  `toleranceM` limits the remaining error. Report adjustments and rejections
  through `onDecision`. Target the owning object by ID and the property by
  pointer in the uncorrected revision. For entrance surveys, resolve
  `occurrenceId` within that building and read `/contact/2` relative to the
  opening. Match decisions to unique observation IDs via `relatedId`.
  Reject ambiguous targets or conflicting constraints with a reason and
  preserve the original value. Record accepted
  changes with observation ID, solver, before and after values. Omitting
  observations restores the baseline.

</details>

<details>
<summary>Delivery, reuse and publication</summary>

- Reject malformed requests and duplicate tile coordinates before work.
  Exchange callbacks run serially per request until one terminal result.
  The converter's `FINISHED` phase ends conversion. Publication can still fail.
- Streaming includes reused objects. Send definitions once, before or with
  their first placements. Start batch numbering at zero and wait for each
  callback. Enforce batch and working memory limits separately. Fail
  if one indivisible record exceeds its budget. With `measure: true`,
  report `work` including peak memory, elapsed time, object counts and
  bytes by category. Set `reused` only for a complete snapshot hit.
  A callback error, unreadable input or integrity failure returns `failed`.
- `cache` selects `reuse`, `refresh` or `only` for committed snapshots.
  `refresh` forces reconstruction. The computation cache is private.
  Match bounds, boundary ID and geometry, object filter, source revisions,
  observations, effective converter settings, rules, producer, schema,
  frame, layers, detail, grid, tile levels and required coverage. A valid
  hit bypasses conversion.
  Compare the manifest's `settingsSha256` for converter settings and
  resources. Request IDs, delivery limits and persistence do not change
  geometry. A private cache entry alone cannot satisfy `only`.
  Replay the selection if `onBatch` is registered. Return the manifest
  reference if `persist` is true or streaming is disabled. A lookup-only
  miss returns `miss` without conversion. Fresh work without streaming or
  persistence fails with `no_delivery`.
- With `baseRevision`, recompute affected dependencies on both sides of
  changed boundaries, including former owners of moved or deleted objects,
  shared definitions, contacts and halos. Drop obsolete index entries.
  Report `fullRebuild` with bounds and reason if impact is unknown. A complete
  manifest retains all referenced immutable blocks. Publish atomically
  after validation. Missing required data returns `partial` with gaps.
  Treat batches as provisional until `complete`. Incomplete runs preserve
  the last published revision.

</details>

Map data (c) [OpenStreetMap contributors](https://www.openstreetmap.org/copyright).
