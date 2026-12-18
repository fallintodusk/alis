# Production World Profiles

## Contents

- [Territory profiles](#territory-profiles)
- [Trace a water feature](#trace-a-water-feature)
- [Validation scope](#validation-scope)

## Territory profiles

| Territory | Provider inputs | Grid and compilation | Accepted world | Unreal realization |
|---|---|---|---|---|
| Kazan | [Volga extract and tiles](SourceIngestion/kazan_territory_v1.source.json) | [Grid](CanonicalCompilation/kazan_territory_v1.compile.json) | [Active record](../Canonical/kazan_territory_v1/active.json) | [Development](Realization/kazan_territory_v1.realization.json) / [Public](Realization/kazan_territory_public_v1.realization.json) |
| Manhattan | [New York extract and tiles](SourceIngestion/manhattan_showcase_v1.source.json) | [Grid](CanonicalCompilation/manhattan_showcase_v1.compile.json) | [Active record](../Canonical/manhattan_showcase_v1/active.json) | [Development](Realization/manhattan_showcase_v1.realization.json) / [Public](Realization/manhattan_showcase_public_v1.realization.json) |

Source extracts include a processing margin. The compiler profile selects
the cells to generate. The realization profile selects the Unreal layers.
For example, both public profiles omit the vegetation layer even though
the source profiles select trees and wooded areas.

To check the inputs against an active record, hash the profile files as
stored. Compare the compiler file's SHA-256 with `profile_sha256` and the
source file's SHA-256 with `external_inputs.source_profile_sha256`.
The [promotion checks](../../../../../tools/World/CanonicalCompilation/app/promotion.py)
also verify the selected bundle and its admission evidence.

## Trace a water feature

The Kazan compiler profile pairs two OSM objects for the Bulak canal.
[Relation 3974314](https://www.openstreetmap.org/relation/3974314) defines
the water polygon. [Way 263336432](https://www.openstreetmap.org/way/263336432)
gives the direction of flow. The [water compiler](../../../../../tools/World/CanonicalCompilation/app/water.py)
samples terrain along that line and fits a surface that never rises
downstream. The polygon sets the visible extent within its banks.

In the [accepted bundle](../Canonical/README.md), look for
`alis:osm:relation:3974314` under `canonical/features/`. Its water group
lists both source IDs. The OSM links show live objects, while the feature's
source reference identifies the extract used for compilation.

## Validation scope

The [shared validation profile](EndToEndValidation/kazan_territory_v1.validation.json)
defines separate topology and layer expectations for Kazan, Manhattan and
the synthetic fixture. The full Matrix runs all three. The canonical-authority
route starts from the two promoted worlds and skips source replay.
See [Matrix execution and evidence](../../../../../tools/World/EndToEndValidation/README.md#execution-and-evidence)
for the checks each route performs. Unreal artifact enrollment is a separate
L3 operation.

Pass explicit repository-relative paths to the tools. The
[profile loader](../../../../../tools/World/EndToEndValidation/app/contracts.py)
resolves each entry's inputs under its declared data plugin's `Data/` root
and checks the profile IDs, owner and source path. The shared validation
file belongs to the plugin that owns the required package map.

`kazan_p0` and `kazan_representative_v1` are compiler regression profiles. They
do not own a realization profile and are not evidence for generated terrain.
Full Unreal realization requires a typed realization profile, explicit topology,
and expected layer inventory.
