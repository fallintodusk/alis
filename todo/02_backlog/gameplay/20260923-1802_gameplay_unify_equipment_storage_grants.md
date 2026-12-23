# Use one rule for storage granted by equipped items

Status: Backlog. Check reachability before changing gameplay.

## Evidence

A backpack can add storage while equipped. [Container display](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent_Containers.cpp#L101-L134)
and [drop validation](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent_Mutation.cpp#L94-L134)
use item grants whenever the array has entries. [Unequip](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent.cpp#L1558-L1594)
uses slot defaults when no item grant has a valid ID. The
[schema](../../../Plugins/Resources/ProjectObject/Data/Schemas/object.schema.json#L410-L421)
accepts both `[{}]` and `[{"containerId":""}]` as `containerGrants`. Trace
these through the [parser](../../../Plugins/Editor/ProjectDefinitionGenerator/Source/ProjectDefinitionGenerator/Private/DefinitionJsonParser.cpp#L713-L724)
and [item provider](../../../Plugins/Resources/ProjectObject/Source/ProjectObject/Private/Data/ObjectDefinition.cpp#L42-L43)
before claiming either reaches gameplay.

An [unresolved item](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent.cpp#L738-L787)
is a separate case. [Drop](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent_Mutation.cpp#L204-L216)
refuses it. Unequip and container display can fall back to slot defaults
even though the item's storage rules are unknown.

## Automated regression coverage

Exercise both definitions separately through the server's equip, drop and
unequip paths. Both use the Back slot and neither grants an ability.

| Definition | Expected storage while equipped |
|---|---|
| [Backpack](../../../Plugins/Resources/ProjectObject/Content/HumanMade/Container/Bags/Backpack/Backpack_Leather/Backpack.json) | No item grants. Use the [default 6x6 slot grid](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent.cpp#L52-L85). |
| [EmergencyPouch](../../../Plugins/Resources/ProjectObject/Content/HumanMade/Container/Bags/Pouch/EmergencyPouch/EmergencyPouch.json) | The explicit 2x4 grid replaces the slot grid. Check the 1 kg limit. |

- [ ] For each bag, [occupied storage](../../../Plugins/Features/ProjectInventory/docs/design_vision.md#L165-L172)
  must block drop and unequip. Force pickup spawn failure with empty storage.
  Verify each refusal preserves equipment, contents and UI with no pickup.
  Successful drop creates one pickup and removes the item once. Unequip
  returns it to a free hand. Both clear the Back slot and granted grid.
- [ ] Use a separate fixture with a [real equip ability set](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent.cpp#L1500-L1526).
  Verify the ability exists on the ability system after equip, survives
  refusals and disappears after successful drop or unequip.
- [ ] Test absent, empty, valid, mixed and all-invalid grants on loaded
  items. Separately simulate loading, missing and invalid item data after
  equip. Verify unresolved data cannot authorize removal or expand storage.
  Retry after resolution and confirm the correct grid returns.
- [ ] Prove the regression fails when the [revoke commit](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent_Mutation.cpp#L320-L332)
  is deliberately skipped after spawn. Restore the commit and retain the
  automated test. Check the equipped slot and ability directly, since a
  missing grid alone cannot prove cleanup.

Use the results to define one grant policy for display, drop and unequip.
Keep hand destinations and structural file moves separate.
