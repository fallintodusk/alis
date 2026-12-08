# ProjectElement

Reusable surface elements, such as asphalt, concrete, and glass-block finishes.

## Ownership

An element is a standalone authored finish. It binds shared material behavior to
chosen textures and settings. Keep inputs specific to that finish beside it and
reference independent inputs from their libraries. The rough asphalt element
binds its own asphalt texture with shared material layers and texture patterns.
A road, a roof, or any compatible mesh can use that same asset.
[Rough asphalt asset](Content/HumanMade/Bitum/Asphalt/MLI_Asphalt_Rough.uasset)

Use the [surface ownership rule](../../../docs/architecture/principles.md#surface-ownership)
for recipe-backed material presets and concrete object bindings.
