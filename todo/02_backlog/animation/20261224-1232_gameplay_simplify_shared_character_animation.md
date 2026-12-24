# Simplify shared character animation

**BACKLOG** | Animation | [Animation owners](../../../docs/animation/README.md)

## Goal

Remove custom work only where an existing UE or project path produces
equivalent motion and clearance. Start from the [verified development
baseline](../../01_done/animation/20261223-1253_gameplay_reuse_native_character_animation.md#rendered-shoe-clearance).
The separate railing task owns the City17 crossings and three leg errors.
Keep its failures visible when comparing changes.

## Implementation order

1. [ ] Reproduce the [blocked stand](../../../docs/testing/character_parity.md#descending-eye).
   The intermittent failure reached 7.753 cm through the wall at the left
   ball after a hitch. Compare the first failed contact with a clear
   328 ms game tick. Retain the failing control even if a repeat clears.
2. [ ] Review synchronized owner and external footage at playing speed.
   Check the split turn, replant, stair trails and running landing.
   Check for a visible snap at the [release frames](#release-and-replant).
   Use Rewind Debugger to separate source motion, pitch additive, grounding,
   transfer and contact. Use the retarget editor if transfer first
   introduces the error. Preserve the look response.
3. [ ] Run the [shoe and stair checks](../../../docs/testing/character_parity.md#jump-and-stair-comparison)
   on changed footwear and scaled rigs. Include a separate boot mesh and
   missing CPU skin data. Verify the cooked representation against the
   rendered shoe. Keep dimensions derived from geometry.
4. [ ] Compare the smallest native configuration with the existing
   [shared correction](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#shoe-clearance)
   on identical inputs. Keep the driver graph and FK transfer as controls.
   Measure worker evaluation, game-thread queries and total animation cost
   with matched Unreal Insights captures in free space and on contact.
   Include shoe sweeps and penetration queries. Remove redundant code,
   bindings and tests together only if equivalent coverage survives.

## Release and replant

[FitShoes](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/VisualBodyContact.cpp)
compares the anchor gap to a per-frame distance. An incoming ball can
pass close to the anchor at speed. The captures below show rapid motion
in the air. Neither records the anchor reset or proves premature planting.

| StairContact turn | Incoming left ball XY | Published left ball XY |
|---|---:|---:|
| `20261224_091347` frames 2222-2223, 60 Hz | 2.24 cm (134 cm/s) | 8.28 cm (497 cm/s) |
| `20261224_091120` frames 3333-3334, normal cadence | 1.89 cm (129 cm/s) | 6.06 cm (414 cm/s) |

Before changing the rule, pair consecutive `arms_ball_l` and
`shared_ball_l` positions in `selection.jsonl` with the same foot's
support in `diagonalStopTurn30_world.csv`. Divide each XY displacement
by the current positive world delta. Reject missing or discontinuous
samples. Record the pre-interpolation gap, release flag and actual
reset and replant frames. Compare a fast pass near the anchor with a
settled plant. Change behavior only if the comparison exposes a defect.

## Acceptance

- [ ] Preserve independent skin and riser checks on both bodies, all five
  courses at 60 Hz and normal cadence, final two-foot support, leg lengths
  and continuous motion. Verify clean crouch, turns, walls, shadow and
  reflection. Compare City17 against its recorded failure on matched poses.
- [ ] Keep solver and geometry checks in the owning plugin. Use the
  [integration matrix](../../../docs/testing/character_parity.md#test-ownership)
  for cross-system behavior. Retain known bad controls and existing limits.
  Record results and the reason for each retained custom step.

## Release handoff

Carry fresh cook references, [separate packaged players](../../../docs/testing/character_parity.md#separate-packaged-players),
[packaged owner view](../../../docs/testing/character_parity.md#packaged-owner-view)
and Shipping through the shared [release workflow](../../../docs/build/packaging_guide.md).
Keep release qualification separate from development closure.
