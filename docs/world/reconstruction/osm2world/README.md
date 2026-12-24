# OSM2World

This draft defines how applications request geographic reconstruction from
OSM2World and reuse the resulting geometry across platforms.

The application selects geographic bounds and delivery options. Input adapters supply
map data and measurements. OSM2World resolves geometry and physical
relationships. An application can use the records directly or adapt them to
its own scene representation.

| Concern | Document |
|---|---|
| Requests, results and examples | [Reconstruction contract](contract.md) |
| Java conversion, callbacks and existing output formats | [Application calls](diagrams/README.md) |
| Selective reading with a manifest, index and data blocks | [Snapshot format](snapshot.md) |
| Payload types, required fields and nested records | [JSON Schema](exchange.schema.json) |
