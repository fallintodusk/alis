# Complete single-player progress persistence

Status: Backlog. Source reviewed on 2026-12-21. Restart behavior remains unverified.

## Goal

After quitting and relaunching single-player, the player should resume the
same game. For example, a bottle taken from a shelf should stay in the
inventory and the shelf should stay empty.

Reuse `ProjectSave` for [slot reads and writes](../../../Plugins/Systems/ProjectSave/Source/ProjectSave/Private/ProjectSaveSubsystem.cpp#L31-L95)
and [feature data](../../../Plugins/Systems/ProjectSave/Source/ProjectSave/Private/ProjectSaveSubsystem.cpp#L157-L187).
Each feature owns the state it captures and restores. Coordinate one save
across features so inventory and the world reflect the same moment.

## First priority - verify inventory survives a save

The [inventory component](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent.cpp#L504-L567)
loads and writes the autosave. Its [helper](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Helpers/InventorySaveHelper.cpp#L11-L59)
captures stacks, grid positions, rotation and equipped item IDs.

The [serializer](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Inventory/InventorySaveData.cpp#L16-L65)
sets `ArIsSaveGame` on write and read. Unreal's `FProperty::ShouldSerializeValue`
skips unmarked properties in this mode. The [inventory fields](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Public/Inventory/InventorySaveData.h#L12-L52),
including `Entries` and `EquippedInstanceIds`, lack the `SaveGame` flag.
This could leave a valid-looking save with no items. No runtime loss has
been confirmed.

- [ ] Serialize a nonempty inventory and deserialize into a fresh structure.
  Compare item IDs, quantities, grid layout, rotation, instance data and
  equipped slots. Fix any loss and repeat through the real autosave on restart.

## Protect the last good autosave

[BeginPlay and EndPlay](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent.cpp#L107-L152)
attempt load and save respectively. The [helper](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Helpers/InventorySaveHelper.cpp#L61-L125)
requires an authoritative, player-controlled standalone pawn. It returns
failure on rejected inventory data. The [autosave caller](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent.cpp#L523-L567)
checks the outer slot load but ignores the inventory restore result. Both
initial creation and shutdown can attempt a slot write after inventory
capture fails. A skipped or failed restore could therefore be followed by
a write of default or stale progress. Reproduce in a disposable slot.

- [ ] Start with a known nonempty save. Test possession before and after
  BeginPlay, unpossession and pawn replacement. Restore exactly once for
  the eligible player before allowing autosave of an existing game.
  Shutdown must preserve existing progress if restoration never ran.
- [ ] Load a readable slot but inject an unsupported inventory version in
  the read copy. Verify a reported failure, no partial inventory changes
  and no write on EndPlay. Also test outer slot load failure. Distinguish
  both from a confirmed new game and a valid empty inventory.
- [ ] Force serialization and feature-data storage failures independently
  during first save and later autosave. Verify the failure reaches the
  caller, no incomplete slot is created and no stale slot write follows.
  Exercise shutdown after each failure, including a failed final disk save.
- [ ] Compare the original slot bytes before and after each refusal, then
  restart without fault injection and verify the original inventory and
  unrelated feature state. Confirm normal saves resume after recovery.

## Remaining progress to restore

The C++ review found the following data and runtime behavior. It did not
find a complete save and restore path for these cases.

- [ ] **Quests.** [World milestones](../../../Plugins/Systems/ProjectSave/Source/ProjectSave/Private/ProjectWorldProgressSubsystem.cpp#L45-L77)
  track completed IDs. Verify active, completed and failed quests separately
  when the quest system supplies those states.
- [ ] **Dialogue.** [Option selection](../../../Plugins/Features/ProjectDialogue/Source/ProjectDialogue/Private/Components/ProjectDialogueComponent.cpp#L194-L264)
  handles live choices. Restore conversation history and ensure previous
  choices still determine the available branches.
- [ ] **Vitals.** Restore [health (condition)](../../../Plugins/Gameplay/ProjectGAS/Source/ProjectGAS/Public/Attributes/HealthAttributeSet.h#L42),
  [stamina](../../../Plugins/Gameplay/ProjectGAS/Source/ProjectGAS/Public/Attributes/StaminaAttributeSet.h#L48),
  [calories, hydration and fatigue](../../../Plugins/Gameplay/ProjectGAS/Source/ProjectGAS/Public/Attributes/SurvivalAttributeSet.h#L46-L65).
  Check non-default values before normal simulation changes them.
- [ ] **Thoughts.** Restore the [recent thought history](../../../Plugins/Gameplay/ProjectMind/Source/ProjectMind/Private/Services/MindServiceImpl.cpp#L1589-L1594)
  in order, preserving its size limit without replaying entries.
- [ ] **Position and world state.** The [profile](../../../Plugins/Systems/ProjectSave/Source/ProjectSave/Public/Data/ProjectSaveData.h#L43-L49)
  has checkpoint fields. [World progress](../../../Plugins/Systems/ProjectSave/Source/ProjectSave/Private/ProjectWorldProgressSubsystem.cpp#L165-L188)
  copies in-memory changes into the save object. Verify the correct map,
  position, discoveries, pickups and container contents after a full restart.

## Acceptance

Use a disposable local slot. Change the supported states above, save, close
the game and resume in a fresh process. Verify the results in gameplay,
including the shelf example. Repeat once to catch duplicated items or history.
Check that a failed load reports the error and leaves the last good save intact.
