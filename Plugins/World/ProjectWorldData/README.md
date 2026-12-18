# ProjectWorldData

ProjectWorldData owns [territory data](Data/README.md) and Unreal content
for generated worlds.

## Contents

- [Ownership](#ownership)
- [Geographic data sources](#geographic-data-sources)
- [Trace a mapped feature](#trace-a-mapped-feature)

## Ownership

- [Accepted canonical bundles](Data/Canonical/README.md) supply the world
  definitions for regeneration. Never hand-edit generated JSON.
- `/ProjectWorldData/Generated/` contains saved, cooked, manifest-owned Unreal
  packages. They persist until an accepted regeneration replaces them.
- `/ProjectWorldData/Authored/` contains protected authored overlays.

Territories describe land cover, water type and road class. ProjectWorld
maps those facts to surface roles. ProjectMaterial owns the material paths,
graph parameters, recipes, generated assets and material manifests.

ProjectWorldData has no `Source` module. Schemas, generators, serializers
and validators stay with the components that use them.

- [SourceIngestion](../../../tools/World/SourceIngestion/README.md) verifies and normalizes provider data.
- [CanonicalCompilation](../../../tools/World/CanonicalCompilation/README.md) compiles it into terrain and feature cells.
- [ProjectWorld](../ProjectWorld/docs/architecture/README.md) generates Unreal packages, manages their manifests and integrates them at runtime. ProjectWorldData stores the accepted manifests.

Territories specify where to place a resource. Its
[owner](../../../docs/architecture/principles.md#resource-ownership) keeps
the definition and assets. For example, Actor Placement loads the authored
`L_VisualBirds` level, whose passage actor uses a
[ProjectVFX resource](../../Resources/ProjectVFX/README.md).

See [territory generation](../ProjectWorld/docs/territory_generation.md)
for regeneration and geospatial contracts, and
[data architecture](../../../docs/data/README.md) for JSON and derived data.

## Geographic data sources

The [territory profiles](Data/Profiles/README.md#territory-profiles) identify
the map extracts, elevation tiles and Unreal layers for each world.

| Source | Contribution | Limits |
|---|---|---|
| [OpenStreetMap (OSM)](https://www.openstreetmap.org/copyright) via [Geofabrik](https://download.geofabrik.de/) | Roads, building outlines and parts, water, land cover and vegetation | Coverage and tags vary. The [compiler](../../../tools/World/CanonicalCompilation/README.md#osm-feature-interpretation) infers some dimensions. |
| [Copernicus DEM GLO-30](https://dataspace.copernicus.eu/explore-data/data-collections/copernicus-contributing-missions/collections-description/COP-DEM) via [AWS Open Data](https://registry.opendata.aws/copernicus-dem/) | Regional elevation samples for the [terrain grid](../../../tools/World/CanonicalCompilation/app/terrain.py) | This digital surface model (DSM) includes buildings and vegetation. A sample can sit above street level. See [elevation limits](../../../tools/World/SourceIngestion/elevation_sources.md#copernicus-glo-30). |

Source profiles include download URLs, checksums and notices. See the
[world data policy](../../../docs/legal/world_data_and_asset_policy.md)
for attribution and redistribution requirements.

## Trace a mapped feature

1. [Check the profile hashes](Data/Profiles/README.md#territory-profiles)
   against the territory's active record. During ingestion, ALIS
   [verifies each download](../../../tools/World/SourceIngestion/app/acquisition.py)
   by size and SHA-256, then [recursively collects and checks references](../../../tools/World/SourceIngestion/app/osm_selection.py)
   for the selected OSM features.
2. Search the canonical feature files for the OSM element type and ID.
   The [source references](../../../tools/World/CanonicalCompilation/app/adapters.py)
   identify the provider, release and snapshot. A feature can depend on
   several elements, as in the [canal example](Data/Profiles/README.md#trace-a-water-feature).
3. Check how the compiler interpreted the tags. For a building, inspect
   [which outlines or parts supplied the volumes](../../../tools/World/CanonicalCompilation/README.md#building-massing)
   and how each height was derived. The [Unreal mesh builder](../ProjectWorld/Source/ProjectWorldBuildingEditor/Private/ProjectWorldBuildingMeshBuilder.cpp)
   uses those volumes to construct the building.
   For a crossing, [bridge, tunnel, ford and layer tags](../../../tools/World/CanonicalCompilation/README.md#surface-context-and-metric-resolution)
   describe relationships without establishing exact elevations.

When [reporting a discrepancy](../../../CONTRIBUTING.md#submit-a-change),
include the build, location, expected and actual result, and OSM type and
ID if known. Report rendering errors to ALIS. Only edit OSM to reflect
[conditions on the ground](https://wiki.openstreetmap.org/wiki/Good_practice).
