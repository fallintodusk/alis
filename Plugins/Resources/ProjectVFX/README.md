# ProjectVFX

Reusable visual effect resources and the Editor compiler for ambient passages.

## Ownership

ProjectVFX publishes independently reusable effects and their recipes. An effect
whose assets and attachment points only make sense for one concrete object stays
beside that object's definition in [ProjectObject](../ProjectObject/README.md#design-specific-resources).
An effect may package private render inputs, such as its own silhouette mesh, with
its definition. Consumers reference the accepted effect. ProjectVFXSystem owns
managed playback and lifetime. See the [resource ownership rule](../../../docs/architecture/principles.md#resource-ownership).

The [passage schema](Data/Schemas/ambient-passage.schema.json) owns the JSON
shape. The compiler builds a passage asset with an embedded native Niagara
system, mesh, and material. The current renderer uses the original bird
silhouette. Independent recipes can use that renderer with their own bands.
[ProjectVFXSystem](../../Systems/ProjectVFXSystem/README.md) owns the runtime
asset type and the actor that plays it.

The [VisualBirds recipe](Data/Recipes/Ambient/FlyingBirds.json) defines a
visual passage using distance, count, timing, and movement parameters. Its explicit
`VisualBirds` ID selects `DA_VisualBirds`. A source rename updates the manifest
provenance and preserves the accepted package. If a
concrete crow design uses a shared flight effect, its definition and private
assets belong to ProjectObject. ProjectVFX owns the independently reusable effect.

```mermaid
flowchart LR
    Recipe[Passage JSON] --> Compiler[ProjectVFX Editor compiler]
    Compiler --> Asset[Passage asset and Niagara system]
    Placement[Actor Placement] --> Level[Authored level]
    Level --> Host[ProjectVFXSystem passage actor]
    Asset --> Host
    Host --> Niagara[Native Niagara simulation and rendering]
```

After building the Editor, run
[`generate_ambient_passages.ps1`](../../../scripts/ue/vfx/generate_ambient_passages.ps1).
It serializes on the shared generated-content lock and prepares stale packages
before publishing the [accepted manifest](Data/Manifests/accepted.passage-manifest.json).
Replay with unchanged inputs skips the packages and manifest. The developer
payload checks the compiler source identity alongside the recipes and package
hashes. The installed developer dependency audit runs `-Mode Validate` to
check the same inputs and the installed engine identity without rebuilding or
publishing assets.

To retire a passage, restore its recipe while you resolve references to the
generated asset. After clearing its references, delete the unused asset through
Unreal Editor, remove the recipe, and run the generator. The generator refuses
to unlist an on-disk package and reports which package needs attention.

The wrapper's `-TestRecipe` switch builds a single named recipe from
`tmp/vfx/` and leaves the accepted manifest and output tree intact.

The [production authority test](../../../scripts/ue/vfx/test/ambient_passage_authority.ps1)
exercises a second recipe under the shared lock and restores the original
collection before exiting.

See [compiler pitfalls](docs/pitfalls.md).
