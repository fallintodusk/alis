# Resources

Shared resource libraries and authored object and experience definitions.

Use the [resource ownership rule](../../docs/architecture/principles.md#resource-ownership)
to choose a home. A standard mesh, sound, effect, or texture with an independent
resource contract belongs to its library below. A private asset remains beside the
concrete definition that gives it meaning. Each library README describes which
resources it publishes and who owns execution.

| Component | Owner |
|---|---|
| Shared skeletal and animation resources | [ProjectAnimation](ProjectAnimation/README.md) |
| Shared sounds, cues, and audio settings | [ProjectAudio](ProjectAudio/README.md) |
| Standalone authored surface finishes | [ProjectElement](ProjectElement/README.md) |
| Configured application experiences | [ProjectExperienceData](ProjectExperienceData/README.md) |
| Shared shader behavior, surface recipes, and generated presets | [ProjectMaterial](ProjectMaterial/README.md) |
| Shared physical mesh resources | [ProjectMesh](ProjectMesh/README.md) |
| Concrete object definitions, private assets, and spawning | [ProjectObject](ProjectObject/README.md) |
| Shared textures and structural patterns | [ProjectTexture](ProjectTexture/README.md) |
| Shared effect resources and recipes | [ProjectVFX](ProjectVFX/README.md) |
