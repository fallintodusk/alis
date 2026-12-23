# Implement bandages and define medical item roles

**Backlog.** Give players an inexpensive, compact way to stop bleeding
without immediately restoring Condition. Use the same item in any scenario.

## Item roles

- **Bandage.** Add `Bandage/Bandage.json` and a distinct pickup mesh under
  `ProjectObject/Content/HumanMade/Consumables/Vital/Health/Medical/`.
  Follow the [bleeding design](../../../Plugins/Gameplay/ProjectVitals/docs/design_vision.md#bleeding-design)
  and start with the inventory examples for [1x1 size](../../../Plugins/Features/ProjectInventory/docs/design_vision.md#L42-L49)
  and [0.05 kg weight](../../../Plugins/Features/ProjectInventory/docs/design_vision.md#L143-L147).
- **[EmergencyMedkit](../../../Plugins/Resources/ProjectObject/Content/HumanMade/Consumables/Vital/Health/Medical/EmergencyMedkit/EmergencyMedkit.json#L24-L41).**
  Keep the combined bleeding treatment and 15 Condition healing.
- **[Medkit](../../../Plugins/Resources/ProjectObject/Content/HumanMade/Consumables/Vital/Health/Medical/Medkit/Medkit.json#L27-L42).**
  It currently provides the same effects. Leave it unchanged until a
  separate balance review establishes whether it should focus on healing.

## Implementation and checks

- [ ] Reuse the [consumable definition](../../../Plugins/Resources/ProjectObject/Data/Schemas/object.schema.json)
  with `consumeOnUse` and only `SetByCaller.Bleeding`. Validate and generate
  the item, then pick it up and use it through the inventory.
- [ ] Verify that one use clears bleeding across [configured severities](../../../Plugins/Gameplay/ProjectVitals/Data/vitals_config.json#L27-L35),
  consumes one bandage and leaves Condition unchanged at use. Check that
  bleeding drain stops on the next tick. Normal regeneration may resume.
- [ ] Check repeated injuries before relying on a fixed magnitude of `-1.0`.
  The [effect is additive](../../../Plugins/Gameplay/ProjectGAS/Source/ProjectGAS/Private/Effects/GE_GenericInstant.cpp#L79-L86)
  and the [attribute clamps only at zero](../../../Plugins/Gameplay/ProjectGAS/Source/ProjectGAS/Private/Attributes/StatusAttributeSet.cpp#L30-L39).
  If severity can exceed one, verify the treatment still clears it.
