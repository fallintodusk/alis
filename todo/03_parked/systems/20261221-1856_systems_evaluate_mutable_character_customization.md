# Evaluate Mutable for modular character customization

Status: Parked. The [current Hero](../../../Plugins/Resources/ProjectObject/Content/Human/Hero/Hero.json#L38-L70)
has a fixed appearance. There is no representative customization workload yet.

## When to resume

Resume when a planned feature supplies a representative set of interchangeable
clothing, player-created appearances or procedurally varied NPCs, with a target
number of visible characters and expected frequency of appearance changes.

## Compare on the same content

- Compare separate clothing meshes, pre-generated common appearances and
  runtime Mutable generation. Test whether removing covered surfaces and
  combining meshes and textures reduces rendering cost enough to justify
  generation time, working memory and packaged content.
- Keep equipment and appearance choices independent of the renderer. Prototype
  Mutable as an optional provider outside [skeletal assembly](../../../Plugins/Systems/ProjectSkeletalAssembly/docs/architecture.md#L25).
  Keep frequently swapped attachments independent where rebuilding the body
  adds no benefit.
- Measure cold spawn, outfit changes and a dense group on the same hardware.
  Record time to a usable character, frame times, draw calls, peak memory
  and package size. Use Unreal Insights in a development build to measure
  actual updates before choosing a memory budget.
- Check [character behavior](../../../docs/testing/character_parity.md), first-
  and third-person visuals, animation and clothing overlap. Adopt Mutable
  only for scenarios with a demonstrated benefit and acceptable update cost.
  Keep [sample content out of Shipping](../../../scripts/ue/package/inspect_iostore.ps1#L175-L178).
