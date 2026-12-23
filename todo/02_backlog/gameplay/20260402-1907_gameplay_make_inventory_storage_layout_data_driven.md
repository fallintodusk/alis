# Make inventory storage layout data-driven

Status: Backlog. The layout gap is confirmed in source. The UE 5.9 UI review
and implementation are pending.

## Why this matters

A vest should be able to grant a new compact pouch without a widget change.
The [read-only container view](../../../Plugins/Foundation/ProjectCore/Source/ProjectCore/Public/Interfaces/IInventoryReadOnly.h#L151-L183)
provides the ID, grid size and capacity, but lacks a display label, layout
group and order. The [ViewModel](../../../Plugins/UI/ProjectInventoryUI/Source/ProjectInventoryUI/Private/MVVM/InventoryViewModel.cpp#L965-L1011)
recognizes [four pocket IDs](../../../Plugins/UI/ProjectInventoryUI/Source/ProjectInventoryUI/Private/MVVM/InventoryViewModel.cpp#L31-L51)
and puts other storage in the large group. A new pouch would appear there
even if it belongs beside the hands.

## Recommended change

- Have `ProjectInventory` expose the [storage descriptors](../../../Plugins/Features/ProjectInventory/docs/design_vision.md#L176-L206)
  through one read-only contract. Reuse the existing ID and grid dimensions.
  Keep equipment grants, placement rules and transfer validation in gameplay.
- Let `ProjectInventoryUI` render the supplied label, group and order. Keep
  hands visible separately and [nearby storage in its own panel](../../../Plugins/UI/ProjectInventoryUI/docs/architecture.md#L16-L36).
  Remove tag-based grouping and superseded fields in the same migration.

## Investigate UE 5.9 UI features before implementation

- [ ] Check the latest UE 5.9 release notes, installed engine source and
  supported targets for relevant UMG, Slate and MVVM features. Assess
  responsive layout, widget reuse, binding updates and invalidation against
  the [shared UI framework](../../../Plugins/UI/ProjectUI/README.md).
- [ ] Compare the current approach and promising alternatives on the same
  hardware and content. Measure panel opening time, UI frame time, widget
  rebuilds and memory during repeated equipment changes and drag/drop.
  Check legibility, focus, clipping and drop accuracy across display scales.
- [ ] Record the trade-offs and establish whether a second screen benefits
  before extending `ProjectUI`. Verify shared changes on both screens.
  Revisit graph-based ownership separately if nested equipment or attachment
  relationships require it. This layout change needs no graph dependency.

## Acceptance

- [ ] Extend the [pocket ordering test](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ProjectUIInventoryDumpTreeTest.cpp#L2098-L2111)
  with an unfamiliar compact pouch ID. Change its label and order through
  data alone. Verify the backpack stays first in large storage.
- [ ] Equip and remove storage. Empty groups collapse and hands remain visible.
  Open a nearby container and drag items between panels without shifting the
  player layout. Compare performance and visual results with the baseline.
