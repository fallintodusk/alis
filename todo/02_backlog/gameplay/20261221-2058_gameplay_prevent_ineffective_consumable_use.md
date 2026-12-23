# Prevent ineffective consumable use

**Backlog.** Keep the item if none of its effects would change the player's
current attributes. A medkit should still work at full Condition if the
player is bleeding.

## Evidence

- [Inventory](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent.cpp#L1416-L1449)
  merges item defaults with instance overrides, applies the effects, then
  removes one unit when configured and broadcasts `OnItemUsed`.
- [ProjectGAS](../../../Plugins/Gameplay/ProjectGAS/Source/ProjectGAS/Private/ProjectGASLibrary.cpp#L60-L67)
  reports success after submitting the instant effect without checking
  whether a value changed. [Hydration and Calories](../../../Plugins/Gameplay/ProjectGAS/Source/ProjectGAS/Private/Attributes/SurvivalAttributeSet.cpp#L35-L47)
  and [Condition](../../../Plugins/Gameplay/ProjectGAS/Source/ProjectGAS/Private/Attributes/HealthAttributeSet.cpp#L28-L32)
  have upper limits. [Bleeding](../../../Plugins/Gameplay/ProjectGAS/Source/ProjectGAS/Private/Attributes/StatusAttributeSet.cpp#L28-L38)
  cannot fall below zero.
- The [inventory view](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Helpers/InventoryViewHelper.cpp#L57-L59)
  enables Use based on the consumable flag. The risk is visible in source.
  Reproduce it through player input before changing behavior.

## Implementation and checks

- [ ] In the [server use path](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent.cpp#L1313-L1318),
  check the merged effects against current attributes before applying them.
  Reuse the attribute rules in ProjectGAS. Inventory owns item removal
  and reports the result. The UI can display it without duplicating limits
  or checking item IDs.
- [ ] Test the cases below through the inventory command. On refusal, apply
  no effect, preserve quantity and emit no `OnItemUsed`. On success, apply
  the effects once, respect `consumeOnUse` and emit one use event.

| Item | Refuse use | Allow use |
|---|---|---|
| [EmergencyWater](../../../Plugins/Resources/ProjectObject/Content/HumanMade/Consumables/Vital/Nutrition/Drink/WaterBottle/EmergencyWater/EmergencyWater.json#L34-L36) | Hydration full | Below maximum, even if only part of the drink helps |
| [BreadSlice](../../../Plugins/Resources/ProjectObject/Content/HumanMade/Consumables/Vital/Nutrition/Food/Bread/Bread_Slice/BreadSlice.json#L36-L38) | Calories full | Calories below maximum |
| [EmergencyMedkit](../../../Plugins/Resources/ProjectObject/Content/HumanMade/Consumables/Vital/Health/Medical/EmergencyMedkit/EmergencyMedkit.json#L37-L40) | Full Condition and no bleeding | Injured, bleeding, or both |
| [Bandage when available](../../../Plugins/Gameplay/ProjectVitals/docs/design_vision.md#bleeding-design) | No bleeding, even if injured | Bleeding, with no immediate Condition gain |

- [ ] Override a drink's hydration gain to zero while thirsty and verify
  refusal. In a separate test, use two normal drinks in quick succession
  when the first fills Hydration. The second drink must remain in inventory.
- [ ] Verify refusal with the inventory open. Optional feedback can explain
  why the item was kept.
