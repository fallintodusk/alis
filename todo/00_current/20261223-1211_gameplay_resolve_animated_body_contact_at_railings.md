# Resolve animated body contact at railings

**REVIEW REQUIRED** | Gameplay | [ProjectSkeletalCapabilities](../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation)

## Contents

[Goal](#goal) | [Authority](#authority-register) | [Evidence](#verified-evidence) | [Owners](#current-architecture-and-source-of-truth) | [Diagnosis](#problem-and-root-cause) | [Decision](#decision) | [Tasks](#implementation-tasks) | [Verification](#test-first-and-verification-plan) | [Completion](#completion-criteria)

## Goal

Turn, crouch and stand beside a railing without a limb passing through it,
a foot sliding abruptly, or the body entering the player's view. Preserve
the same physical motion for the complete character seen from outside.

## Authority register

### Operator decisions

- **D1** Close the camera refactor and track environmental body contact separately in Current with the evidence linked. Reason not stated. 2026-12-23.
- **D2** Keep the fitted camera, shared animation, continuous owner exterior and complete external character including head and shadows. Reason - the old owner view exposed the neck and body interior. 2026-12-22.
- **D3** Derive corrections from live proportions and geometry. Reason - character height, rig and animation can change. 2026-12-23.
- **D4** Keep release checks separate from development closure. Reason - development should continue. 2026-12-23.

### Operator gates

No blocking question for the investigation. The implementation approach is proposed.

### Working assumptions

- **A1 [ACTIVE]** Start with Recover and LowSettle. Both expose repeated failures near the same railing without requiring sustained movement.
- **A2 [ACTIVE]** Use City17 as the reproduction map. Confirm whether collision, the sampled envelope or the animated surface fails before selecting an owner for the fix.

## Non-goals

No change to camera placement, player collision, targeting, replication or
movement rules. No map-specific offsets or blanket collision exclusions.
Landing posture, door targeting and release comfort remain separate reviews.

## Verified evidence

The [closed camera record](../01_done/gameplay/20260921-1208_gameplay_investigate_first_person_camera_and_animation.md#validation-review-and-development-decision)
contains the source digest, binary hashes, capture IDs and control results.
Its [packaged evidence](../01_done/gameplay/20260921-1208_gameplay_investigate_first_person_camera_and_animation.md#previous-packaged-evidence-after-the-railing-correction)
predates the validation patch. It establishes standing and crouched peer
presentation and two Shipping views. It does not cover this railing.

### Final comparison

Run IDs use UTC prefix `20261223_`. City17 `090328` passed all 678 view
samples but failed seven of 19 phases. Each mesh had 692 profiled poses,
zero missing arms and zero arm initial overlaps. The table counts unresolved
results, which can include more than one failure per pose.

| Phase | WorldBody | LocalBody |
|---|---:|---:|
| LowMove | 3 | 3 |
| MoveTurn | 1 | 1 |
| DropTurn | 2 | 2 |
| LowSettle | 45 | 3 |
| Recover | 39 | 36 |
| LevelDrop | 1 | 1 |
| LowLevel | 12 | 11 |
| Total | 103 | 57 |

`badLeg` also totaled 57 and matched the LocalBody count in each phase.
It counts stance and pose-copy checks. The matching totals alone cannot
identify the failed check or prove that a foot crossed the railing.

The clean map `090447` passed all 19 phases with 920 samples and zero
unresolved results in 938 poses per mesh. ViewContact `090024_218` cleared
the camera checks at the front wall, side wall and lintel in 340 samples.
The minimum measured body surface gap at the walls was 1.79 cm. Those
fixtures do not establish rail clearance.

The [earlier wall and railing controls](../01_done/gameplay/20260921-1208_gameplay_investigate_first_person_camera_and_animation.md#live-motion-extreme-lenses-and-wall-surfaces)
show why skin measurements matter. In 071416_405 the joint checks missed
21.28 cm of shoe penetration and 7.43 cm of finger penetration. Reuse
this case to check that the surface probe can detect a real failure.

### Evidence locations

Read the [capture instructions](../../docs/testing/character_parity.md#crouch-and-turn-matrix) for fresh runs.
Local artifacts are disposable. The table preserves the observations if they expire.

| Run | Evidence under `tmp/character/review/` | Purpose |
|---|---|---|
| 071416_405 | `rawViewfull.log` | Known penetrating wall control |
| 080214 | `keyCityfull.log` | Historical view pass before zero-offset failure detection |
| 084830 / 084946 | `valCityfull.log`, `valCleanfull.log` | First strict comparison, 134 world and 43 owner failures in City17, none on the clean map |
| 085143 | `traceCityfull.log`, search `FitTrace` | Temporary trace of candidate shifts, normals, supports and spline components |
| 085448 | `stepCityfull.log`, frame 1383 | Rejected trial, 10 world and 8 owner failures across LevelDrop and LowLevel |
| 090328 / 090447 | `checkCityfull.log`, `checkCleanfull.log` | Final comparison above. Match `TurnMatrix` and both `TurnContact` lines by run and phase |
| 090024_218 | `valViewContactfull.log` | Controlled surface and camera checks |

Under `Saved/Validation/ClipMatrix/` inspect `<run>_CrouchTurn.csv`,
`<run>_CrouchTurn_<phase>.png` and `<run>_ViewContact.json`.
Start with the [phase table and diagnostics](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonPlayInEditor.cpp).
The CSV contains joint positions. A phase screenshot need not show the
failing frame. The final profiles cannot associate every rejection with a vertex.

## Current architecture and source of truth

- [Pose flow](../../docs/animation/diagrams/main.md) and [eye placement](../../Plugins/Gameplay/ProjectCharacter/docs/design.md#first-person-eye) define the direction of control.
- [VisualBodyContact](../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/VisualBodyContact.cpp) adjusts the shared pose before publication. WorldBody supplies the leader pose for Head and the source for LocalBody. A shared error can affect peers, shadows and reflections.
- [LocalBodyAnimInstance](../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyAnimInstance.cpp) checks turned supports before [AngleClamp](../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyCorrectionAngleClamp.cpp) fits the torso. An owner-only failure cannot move WorldBody or the camera.
- [Hero retargeting](../../Plugins/Resources/ProjectObject/docs/layer_contract.md#hero-retargeting) owns mapping errors already present before environmental contact. [Mesh policy](../../Plugins/Resources/ProjectObject/docs/layer_contract.md#skeletal-assembly-extensions) owns external and owner visibility.

## Problem and root cause

[Fit](../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/VisualStanceContact.cpp) sweeps proxies horizontally from
the capsule axis. One translation must clear every support while satisfying
[CanShift](../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/VisualStanceContact.h). A blocked start, an unsafe
translation or exhausted confirmation can return zero displacement and
an unresolved result. The old check missed failed fits with zero displacement.

The diagnostic trace associated failures with spline collision. Testing step
tops and sliding the correction along the wall still left a turned foot proxy
requesting 62.62 cm of displacement in the trial, beyond the capsule diameter.
The trial was removed. That distance describes the proposed shift. Actual
penetration depth, the exact failing surface and visibility to remote players
remain unmeasured. No gameplay collision or networking defect was demonstrated.

## Decision

### Premise / KISS gate

Extend existing development diagnostics at the first failing pose. Reuse
the current test, pose callback and scene queries. Add no permanent solver,
runtime service, network state or second camera writer. Remove temporary
trace output once a reproducible fixture covers the cause. This gives up
automatic resolution of arbitrary trapped poses.

### Alternatives considered

If the collision or proxy disagrees with the surface, fix the proven mismatch
at its owner. If a valid swing crosses the blocker, compare a bounded local
adjustment at the first failing layer with the unchanged pose. Moving the
entire character farther can violate the chest and footprint limits. Changing
the eye would leave the shared contact failure intact.

## Required invariants

1. Preserve D2 and D3, segment lengths, joint orientation continuity and planted foot height. Measure horizontal drift and abrupt shifts.
2. Keep the existing turn, projection, contact and sample validity gates. Missing evidence invalidates the run. Keep rejected fits observable.
3. Preserve the [query budgets and cost reporting](../../docs/testing/character_parity.md#descending-eye) and independent world and owner results.

## Implementation tasks

- [ ] Reproduce A1 on both maps. At each rejection record actor tick, source revision, role, support and radius, blocker and collision response, sweep start, hit, candidate offset, rejection reason and published pose.
- [ ] Pair the exact failing frame with owner and external views and the actual local rail geometry. Compare driver, shared pose before and after contact, and turned owner pose. Quantify skin clearance, foot displacement and hand direction.
- [ ] Build a small deterministic regression from the observed surface and motion. Exercise the mirrored approach and scaled proportions. Show the failure before changing production behavior.
- [ ] Apply the smallest fix justified by A2. Recheck all supports after correction. Exercise the blocked-start, exhausted and unsafe-shift paths without hiding failure.
- [ ] Run the verification plan, update the affected owners and review the scoped diff.

## Test-first and verification plan

### Red evidence

- Use the exact [two CrouchTurn commands](../../docs/testing/character_parity.md#crouch-and-turn-matrix) after the [editor build](../../docs/build/workflow.md). Preserve the full route, including the approach to the railing. Retain all 19 phases and 38 profiles per run.
- Use [ContactSurface](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ContactSurface.cpp) for the existing finite box control. Its two planar faces cannot represent an arbitrary spline. Validate the rail measurement with known clear and intersecting poses before using it to judge a fix.
- Keep `ProjectIntegrationTests.Character.FirstPerson.TurnContact` rejecting a zero-offset failure, missing observations, initial overlap and unresolved results. A genuinely trapped control must still report failure.

### Green evidence

| Check | Required result |
|---|---|
| Same controlled reproduction and mirrored, scaled controls | Clear published surfaces, continuous limbs and no new sliding or abrupt pose jumps on paired footage |
| Both CrouchTurn maps | All phases pass with complete profiles, zero missing arms, initial overlaps, unresolved results, bad view or leg samples |
| [Wall and surface checks](../../docs/testing/character_parity.md#descending-eye) | ViewContact, ContactEnvelope, ContactSurface and VisualArmContact.Corner pass with the existing thresholds and costs recorded |
| [Owner captures](../../docs/testing/character_parity.md#standalone-captures) | OwnerFraming, ClipMatrix.Default and SprintStopOnly preserve motion, garment and opening checks. Run `python -B scripts/ue/test/character/test_validate_capture.py` |
| [World presentation](../../docs/testing/character_parity.md#network-and-reflection-checks) | For shared changes compare the same contact from both clients, inspect shadows and run TwoClients and BodyPresentation. The remote hand corner alone cannot prove rail clearance |

## Documentation plan

Update the linked skeletal architecture for accepted behavior and character
parity for reproducible measurements. Keep run history here. The animation
router already leads to both owners.

## Rollout and rollback

Compare the candidate and original pose on the same fixture. If the change
breaks the protected view, shared motion or cost limits, withdraw the candidate
and retain the failing regression and diagnostics.

## Completion criteria

Record build identity, capture IDs, per-role counts, limiting surface and
frame, paired images, costs and failed controls. Close on the green evidence
above and an explicit review of motion quality. D4 applies.

## Review record

### 2026-12-23 - Scope split

D1-D4 recorded. The camera work closed with the failed contact verdict
preserved. The next investigation starts at the animated surface.
