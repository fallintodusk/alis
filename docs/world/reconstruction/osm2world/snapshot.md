# Reading a reconstruction snapshot (draft)

This fixture uses two synthetic ponds to demonstrate the [geographic area](contract.md#geographic-area)
storage format. The source receipt and converter settings digest are illustrative.
The producer hashes a deterministic encoding of effective settings, defaults
and resource digests. Compare this value only within the same producer revision.
Reading a pinned revision requires neither the settings nor the original inputs.
For each block use the fenced UTF-8 bytes with LF line endings and one
final LF. Use the same convention for the pinned [schema](exchange.schema.json).

To read `way/1`, open the manifest and verify the schema. Follow
`objectIndex` to the matching key, then verify and decode only
`blocks/pond-1.json`. A spatial lookup at (380105, 6184205) finds the same
entry. Here both indexes share one sorted page. The second pond and empty
definition index can stay unread. Object keys identify delivered records.
For municipal selections, `boundary` references the resolved polygon array
including holes. Read this block only when the selection geometry is needed.
For a source member query, filter spatial candidates by the
[ownership rules](contract.md#one-building) and deduplicate by record ID.

## `world/slice-1/manifest.json`

```json
{
  "revision": "slice-1",
  "request": {
    "requestId": "ponds",
    "sources": {"osm": "sample-map"},
    "bounds": {"minlat": 55.78844, "minlon": 49.08767, "maxlat": 55.78876, "maxlon": 49.08974},
    "layers": ["water"],
    "detail": "geometry",
    "frame": {"xy": "EPSG:32639", "z": "EPSG:3855", "unit": "m"},
    "rules": "water",
    "require": ["completeObjects"],
    "cache": "reuse",
    "persist": true
  },
  "sources": {
    "sample-map": {
      "uri": "sample.osm",
      "revision": "sample",
      "sha256": "1111111111111111111111111111111111111111111111111111111111111111",
      "bytes": 2048,
      "kind": "osm",
      "snapshotId": "input-1",
      "rightsRef": "sample-rights"
    }
  },
  "rules": {
    "revision": "water-fit",
    "priority": {"elevationM": ["osm"]},
    "toleranceM": {"levelWater": 0.01},
    "allowEstimates": [],
    "maxAdjustmentM": 0,
    "constraints": ["levelWater"],
    "maxFetchRequests": 0,
    "maxFetchBytes": 0
  },
  "producerRevision": "example",
  "settingsSha256": "5555555555555555555555555555555555555555555555555555555555555555",
  "partition": "bounds",
  "schemaRef": {
    "path": "exchange.schema.json",
    "bytes": 42279,
    "sha256": "484333ed333a88733d47e202e3a650cc9f641a879785da9b374171c19a1793ff"
  },
  "spatialIndex": {
    "path": "blocks/ponds.json",
    "bytes": 588,
    "sha256": "e5a1b6797b2adb19f4924af57b9380c73216790345f1a98c4dd5c5381f95c2b5"
  },
  "objectIndex": {
    "path": "blocks/ponds.json",
    "bytes": 588,
    "sha256": "e5a1b6797b2adb19f4924af57b9380c73216790345f1a98c4dd5c5381f95c2b5"
  },
  "definitionIndex": {
    "path": "blocks/empty.json",
    "bytes": 16,
    "sha256": "eb9689f4e89f0b8b88f6fde235f1d5d9329c3056a21e6f451e36f23604ff8394"
  }
}
```

## `blocks/pond-1.json`

```json
{
  "kind": "water",
  "id": "way/1",
  "sourceIds": ["way/1"],
  "tags": {"natural": "water", "ele": "100"},
  "flow": "standing",
  "elevationM": 100,
  "outline": {
    "outer": [[380100, 6184200], [380110, 6184200], [380110, 6184210], [380100, 6184210], [380100, 6184200]],
    "holes": []
  },
  "provenance": {"/elevationM": [{"source": "osm", "sourceId": "way/1", "revision": "sample", "method": "mapped"}]}
}
```

## `blocks/pond-2.json`

```json
{
  "kind": "water",
  "id": "way/2",
  "sourceIds": ["way/2"],
  "tags": {"natural": "water", "ele": "100"},
  "flow": "standing",
  "elevationM": 100,
  "outline": {
    "outer": [[380200, 6184200], [380210, 6184200], [380210, 6184210], [380200, 6184210], [380200, 6184200]],
    "holes": []
  },
  "provenance": {"/elevationM": [{"source": "osm", "sourceId": "way/2", "revision": "sample", "method": "mapped"}]}
}
```

## `blocks/ponds.json`

```json
{
  "entries": [
    {
      "key": "way/1",
      "target": "object",
      "bounds": [380100, 6184200, 380110, 6184210],
      "block": {
        "path": "blocks/pond-1.json",
        "bytes": 417,
        "sha256": "8b235afc3769b7d800b46c4356dc15c0be6c4caf49bb6ef9eb1dc70e1e14b866"
      }
    },
    {
      "key": "way/2",
      "target": "object",
      "bounds": [380200, 6184200, 380210, 6184210],
      "block": {
        "path": "blocks/pond-2.json",
        "bytes": 417,
        "sha256": "7e9ae80a0235bdf454ecf6264771af6741d64d75e34c80570f24c4b45797a692"
      }
    }
  ]
}
```

## `blocks/empty.json`

```json
{"entries": []}
```

If the next request selects only the western pond, publish a new index
with the original first block reference. Retain every block reachable from
any committed revision. Reading the new selection needs no previous manifest.
