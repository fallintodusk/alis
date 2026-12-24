# OSM2World application calls

The [Java converter](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/main/java/org/osm2world/O2WConverter.java#L40-L74)
can serve repeated conversions. This sequence shows one successful conversion
with a listener and output supplied by the application. A [committed snapshot](../snapshot.md)
can be read independently, skipping this sequence entirely.

```mermaid
sequenceDiagram
    participant C as Application
    participant O as O2WConverter
    C->>O: setConfig(config)
    C->>O: addProgressListener(listener)
    C->>O: convert(reader, bounds, projection, output)
    loop Conversion phases
        O->>C: listener.updateProgress(phase, progress)
    end
    O->>C: output.setConfiguration(config)
    O->>C: output.outputScene(scene)
    O->>C: listener.updateProgress(FINISHED, 1.0)
    O-->>C: Scene
```

## Java integration

<details>
<summary>Configure the converter and run a conversion</summary>

Use the same converter for requests with the same `O2WConfig`. Register
the optional listener once. Pass only supported O2W settings to `config`.

```java
O2WConverter converter = new O2WConverter();
converter.setConfig(config);
converter.addProgressListener(listener);
```

When the [proposed lifecycle](../contract.md#prepare) requires conversion,
bind the selected `OSMDataReader`, a local `MapProjection` and a fresh
`Output`. Pass WGS84 bounds in degrees in the order shown.

```java
LatLonBounds bounds = new LatLonBounds(minlat, minlon, maxlat, maxlon);
Scene scene = converter.convert(reader, bounds, projection, output);
```

The output receives the scene during conversion. Applications reading the
returned scene directly can omit `output`. The exchange converts the scene
to the projected metres and vertical datum specified by `frame`.

</details>

[OSMDataReader](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/osm/creation/OSMDataReader.java#L21-L27)
may read the entire source for a bounded request. Use a spatial reader or
a prepared extract for large inputs. The [converter](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/O2WConverterImpl.java#L203-L216)
constructs the scene before invoking each [Output](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/output/Output.java).
An output closes after its scene. Limiting batch size alone cannot bound
conversion memory.
## Existing output formats

- [Frontend PBF](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core-jvm/src/main/java/org/osm2world/output/frontend_pbf/frontend.proto)
  supports shared models, instances, materials, OSM identifiers and detail
  ranges. The draft also requires wall cutouts and fitted dimensions for
  each opening.
- [TilesetOutput](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/core/src/main/java/org/osm2world/output/tileset/TilesetOutput.java)
  writes tiled geometry and a tileset index. The draft also requires direct
  object lookup, property histories and reuse across revisions.
- The [command-line scene cache](https://github.com/tordanik/OSM2World/blob/32ca9bd23470e7d3b395481185e2a4881aed8ef7/desktop/src/main/java/org/osm2world/console/commands/ConvertCommand.java#L91-L128)
  reuses conversions within the process. Applications reading offline need a durable
  manifest and its referenced blocks.
