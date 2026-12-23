# Character Parity Testing

Use rendered captures to diagnose visible camera and body defects on Hero.
Use parity timelines to compare animation inputs and poses.

## Contents

[Quick start](#quick-start) | [First-person captures](#first-person-captures) |
[Crouch and turn matrix](#crouch-and-turn-matrix) | [Parity tests](#five-focused-tests) |
[Source of truth](#source-of-truth) | [Debug commands](#debug-commands) |
[Runtime comparisons](#runtime-fields-to-compare)

## Quick Start

```powershell
# Camera-yaw parity timeline only
.\scripts\ue\test\character\capture_parity.ps1 -TestFilter "ProjectIntegrationTests.Character.Parity.CameraYawTimeline" -TimeoutSeconds 600

# Clean-path isolation first: same definition-driven hero through Mode A-D
.\scripts\ue\test\character\capture_parity.ps1 -TestFilter "ProjectIntegrationTests.Character.Parity.CleanPathIsolationMatrix" -TimeoutSeconds 900

# Locomotion timeline only
.\scripts\ue\test\character\capture_parity.ps1 -TestFilter "ProjectIntegrationTests.Character.Parity.LocomotionTimeline" -TimeoutSeconds 240

# Idle snapshot only
.\scripts\ue\test\character\capture_parity.ps1 -TestFilter "ProjectIntegrationTests.Character.Parity.IdleSnapshot"
```

Output: `Saved/Validation/CharacterDebug/` (JSON, JSONL, PNG sidecars with unique RunId)

The [capture wrapper](../../scripts/ue/test/character/capture_parity.ps1)
runs `GenerateDefinitions -type=Object` by default. Check the
[definition inputs](#source-of-truth) before skipping generation.

## First-person captures

Build the editor with `./scripts/ue/standalone/build.ps1` after C++ changes.
Use the [offscreen session procedure](automation.md#plan-the-editor-batch)
and run one exact case at a time. PIE exercises the editor's spawn and
possession order. The standalone wrapper uses a separate game session.

| Symptom | Start here | What separates the causes |
|---|---|---|
| Open neck only on the gameplay map | [City17 PIE](#city17-play-in-editor) | Check the active eye, current target and projection before tuning the pose. |
| Folded leg or a shoulder in view when reversing | [CrouchTurn](#crouch-and-turn-matrix) | Compare all three poses from the same frame and review the rendered phase. |
| Camera or arm through a blocker | [ViewContact](#standalone-captures) | Compare eye and near corners with the world and owner elbows and wrists separately. |
| Missing remote player or mirror image | [TwoClients and Reflection](#network-and-reflection-checks) | Check both client views and remove each world mesh from ray tracing in turn. |
| Head visible only in a Shipping capture | [Packaged owner view](#packaged-owner-view) | Check the capture source in the receipt before changing visibility. |
| Jump separation or stair trails | [JumpAndStairs](#jump-and-stair-comparison) | Compare the driver and world poses with the rendered view on the same frame. |
| Missing body, shadow or head | [OwnerFraming and BodyPresentation](#standalone-captures) | Compare the downlook images, external observer and lighting controls. |
| Wrong arm direction or missing turn animation | [PoseDirections](#standalone-captures) and [CameraYawTimeline](#camerayawtimeline-matrix-13-phases) | Separate the copied pose, owner adjustment and shared motion inputs. |

### City17 play in editor

Run this exact editor test to cover the player spawn in a running world.

```powershell
./scripts/ue/test/unit/run_cpp_tests_safe.ps1 -Map /City17/Maps/City17_Persistent_WP -TestFilter ProjectIntegrationTests.Character.FirstPerson.PlayInEditor -TimeoutSeconds 400 -CompileMode None -PreExecCmds 'Module Load ProjectIntegrationTests' -UseTestExitOnly
```

Check the logged PIE map, possessed pawn, active camera, current animation
sample and lower-edge clearances. Review both `<run>_PIE_0.png` (idle) and
`<run>_PIE_1.png` (moving) in `Saved/Validation/ClipMatrix/`. If the body is
visible but the camera is absent, check the ordering of BeginPlay, object
assembly and possession in the [character view](../../Plugins/Gameplay/ProjectCharacter/docs/design.md#first-person-eye).
Standalone startup can assemble the pawn before BeginPlay and miss that failure.

Both PIE checks use the play world's post-actor tick as the frame stamp.
An editor update without a new actor tick supplies no sample or input.
Require target consumption, pose copy and animation evaluation on that exact
tick, with the same source revision as the published world mesh.

### Crouch and turn matrix

Run the exact PIE test on the clean floor first, then on the City17 startup map.

```powershell
./scripts/ue/test/unit/run_cpp_tests_safe.ps1 -Map /Game/Project/Maps/Test/ClipMatrix_CleanMap -TestFilter ProjectIntegrationTests.Character.FirstPerson.CrouchTurn -TimeoutSeconds 400 -CompileMode None -PreExecCmds 'Module Load ProjectIntegrationTests' -UseTestExitOnly
./scripts/ue/test/unit/run_cpp_tests_safe.ps1 -Map /City17/Maps/City17_Persistent_WP -TestFilter ProjectIntegrationTests.Character.FirstPerson.CrouchTurn -TimeoutSeconds 400 -CompileMode None -PreExecCmds 'Module Load ProjectIntegrationTests' -UseTestExitOnly
```

[The phase table](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonPlayInEditor.cpp)
covers stance transitions, moving and stationary turns in both directions,
a reversal and level through maximum downlook. The test warms the camera
cache, accumulates actual yaw across wraparound and checks final pitch,
stance and movement. A missed input invalidates the phase.

A City17 turn can finish under a railing. If the standing capsule overlaps
a blocker, record the obstruction and walk toward the last standing spot.
Keep sampling throughout. The phase still requires a successful stand
before its original deadline.

Each phase logs a `TurnContact` profile for WorldBody and LocalBody.
Both must cover at least the sampled poses. Reject missing arm evidence,
initial overlaps and unresolved contact even if the solver applied no
translation. An unchanged owner copy can skip the arm sweeps. Run
`ProjectIntegrationTests.Character.FirstPerson.TurnContact` for the
zero-offset failure and profile controls.

Read `badView`, `badLeg` and both `TurnContact` lines together. A clear
view can coexist with a failed [stance fit](../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation).
The [profile](../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Public/VisualContactProfile.h)
counts callbacks per mesh, which can include ticks between CSV samples.
`initialOverlaps` counts arm sweep starts. `unresolved` includes arm
failures and rejected stance fits, including blocked stance starts.
Multiple failures can occur in one pose. Keep each mesh's counts separate.

These totals do not identify a penetrating vertex or the exact failed
frame. The [surface probe](#descending-eye) measures the controlled box
faces. A railing needs its own synchronized collision and skin evidence.

Use the run ID from the `TurnMatrix` log lines to find `<run>_CrouchTurn.csv`
and the 19 phase PNGs under `Saved/Validation/ClipMatrix/`. The CSV records actor-relative
points in centimeters. Each phase requests one image on the first detected
view failure or late in the phase, whichever comes first. The image may
show a different frame from the worst sample.

| Check | How to read the evidence |
|---|---|
| Driver to WorldBody | Check the [Hero retarget profile](../../Plugins/Resources/ProjectObject/docs/layer_contract.md#hero-retargeting) if the knee first folds here. For each side and frame, subtract ankle height (`foot_*`) from knee height (`calf_*`). Compare that difference across layers. The gate rejects a discrepancy over 9 cm or a nonpositive world result when the driver shows more than 5 cm of rise. A lifted ankle during a step and an asymmetric crouch can be valid. |
| WorldBody to owner | Compare the root, pelvis, knees and ankles after the [common owner turn](../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#hero-turn-and-downlook). Include the same measured horizontal translation for every transform. Require a real turn, stance queries and a resolved fit for any translation. |
| Neck opening | Both endpoints must clear the same boundary by at least 6 cm. The CSV `neck` and `head` columns measure the lower frustum plane. The logged minimum uses the better of the lower-plane and behind-eye clearances for the whole segment. This matters at shallow pitch. |
| Torso and facing | The chest and nearest upper arm pivot must each stay at least 12 cm from the eye. The horizontal shoulder line must stay within 30 degrees of camera right. These checks are independent of neck clearance. |

Use `Project.Gameplay.SkeletalCapabilities.LocalBody.ShoulderClearance`
to isolate the leading shoulder in a moving crouch turn. It checks both
sides and a clear pose that should retain its original chest tilt.

Review the images for garment interior, visible neckline, missing body and
foot direction. Joint distances cannot certify skin clearance, shoe contact
on uneven ground or continuity between screenshots.

### Standalone captures

Run one exact test per exclusive rendered standalone session. Use the generation skip
only with verified generated definitions. The wrapper checks the startup ID emitted by
the integration test module, automation readiness and the exact census before judging the result.

```powershell
./scripts/ue/test/character/capture_parity.ps1 -SkipDefinitionGeneration -TestFilter ProjectIntegrationTests.Character.FirstPerson.ViewContact -TimeoutSeconds 600
```

For a wide downlook check, use `OwnerFraming` with `-ViewSize 1298x600`.
The probe compares every decoded image size with the request. Confirm the
reported width and height before comparing the two views.

Replace the last segment with one of these cases. Inspect the matching ID under
`Saved/Validation/ClipMatrix/`. Exit 1 indicates a failed test. Exit 2 indicates
invalid evidence, including missing discovery or missing artifacts on a passing test.
Check the artifact verdict separately on failed tests.

| Case | What to inspect |
|---|---|
| `OwnerFraming` | Inspect 13 owner frames from idle through Walk, Run, Sprint, jump, first grounded landing, strafes, crouch-run and a moving turn. Each phase records the minimum signed distance of the neck and head joints outside the actual bottom frustum plane and the worst frame. The 6 cm test margin is specific to the Hero. Review images for the actual cut edge. The [garment check](#matrix-evidence) guards against a missing body. Central skin counts include swinging hands. |
| `ViewContact` | Compare eye and projected near corners at the thin front wall, side corner and [low lintel](#descending-eye). Check both elbows and wrists on each body during the turn. Check the indexed skin and owner framing on every sample. The colored marker must appear only after the wall opens. |
| `BodyPresentation` | Owner shots 0-5 under directional and local light, external front and side views 6-7 during loss of possession, then eye/neck controls 8-15 after possession returns. Compare sampled poses to images. These checks do not prove a remote client or reflection. |
| `PoseDirections` | Pure copy, shared yaw, selected correction, disable and recovery through a jump and landing. Inspect frame IDs, bone revisions, wrist angle and reach, elbow planes, chain length and leg heights during the crouch-run image. |
| `ClipMatrix.Default` | Full movement matrix with simulated Shift and one [replay image per phase](#matrix-evidence). Identify landings by the falling transition. |

### Character size and lens

```powershell
./scripts/ue/test/unit/run_cpp_tests_safe.ps1 -Map /Game/Project/Maps/Test/ClipMatrix_CleanMap -Game -TestFilter ProjectIntegrationTests.Character.Evidence.ViewScale -UseTestExitOnly -CompileMode None -TimeoutSeconds 240 -PreExecCmds 'Module Load ProjectIntegrationTests'
```

[ViewScale](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonScaleTest.cpp)
runs the same Hero at 0.75, 1 and 1.25 scale. Change the camera manager FOV
from 90 to 105 degrees without changing stance. Require a shorter reach,
all four unprojected near corners inside the live capsule and a clear neckline
against the rendered bottom plane. On the smaller Hero, also try 140 and
150 degrees, then restore 90. Verify the per-view near plane and owner FOV
change only for the extreme cases and reset. Measure the published neckline
with `FMinimalViewInfo::TransformWorldToFirstPerson` when the owner lens is
active. Inspect all ten `<run>_Scale_*.png`
views for the exterior body in standing and crouch. The reference eye
heights and arm length are independent fixture values.

For focused checks run `Project.Gameplay.Character.View.StanceFit`,
`Project.Gameplay.SkeletalCapabilities.LocalBody.Projection` and
`Project.Gameplay.SkeletalCapabilities.LocalBody.ShoulderClearance`
individually. They vary capsule height and radius independently, change
aspect policy and mirror the crouch turn on scaled skeletons. A different
rig or garment needs its own visual checks.

### Descending eye

[ViewContact](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonHeroProbe.cpp)
changes the manager FOV from 90 to 105 degrees during crouch, reverses
before settling and restores 90 during the rise. The reference trajectory
keeps its full vertical speed. A second descent switches back to 105 as the
lintel enters above the short capsule. The lintel blocks Pawn and ignores Camera.
Require a real stance sweep hit while the unclamped step would put the eye
or a near corner beyond the ceiling. `freeCeilingClearance` translates that
frame's projection to the unconstrained height. `ceilingClearance` measures the
actual view and must remain positive under the roof, including during the
denied stand. Press the mapped Ctrl key to cancel the pending stand and
press it again to request standing. Removing the lintel must restore standing.

Check `nearClearance` while the front wall exists (phases 0-4) and
`sideClearance` while the side wall exists (1-5). Both must be positive.
For each arm on WorldBody and LocalBody, the [contact check](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ArmContactEnvelope.h)
reconstructs the [joint radius](../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation)
from the published segment lengths. Both elbow and wrist must clear each
active plane by that radius. The 0.01 cm tolerance for sweep roundoff is
one tenth of the solver's separation margin. The Python reader independently
checks the recorded lengths, radius, blocker states and signed gaps.

Run `Project.Gameplay.SkeletalCapabilities.VisualArmContact.Corner` and
`ProjectIntegrationTests.Character.FirstPerson.ContactEnvelope` individually
for scaled contacts and the center-clear, sphere-penetrating control.

[ContactSurface](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ContactSurface.cpp)
records the published skinning matrices for both bodies. After capture, use
UE's `ComputeSkinnedPositions` on indexed visible sections at the sampled
LOD. Check vertices within each finite wall face, both the complete mesh
and the arm subset. Reject missing coverage, a surface crossing beyond
0.01 cm or a lost owner fit. At level pitch only, both endpoints can also
clear the eye plane by 6 cm behind the eye. The bottom plane extends into
that invisible half-space. Keep the bottom gap for downlook and all matrix
samples. Inspect the limiting vertex and dominant
bone. Run `ProjectIntegrationTests.Character.FirstPerson.ContactSurface`
for the rotated finite wall control. This excludes the separate Head,
morph deltas and material deformation. Cloth sections fail the probe.

The development profile counts sweeps, required bones visited during correction
and elapsed microseconds per published mesh pose. Compare free and contact
means separately. Peak covers the entire callback, including skipped poses.
Each mesh permits 16 arm sweeps and one preliminary stance overlap. The
stance check adds at most 33 world or 12 owner sweeps across three passes.
Include the pre-fit turn query cost in the owner time. A turned stance
can use the existing root node without visiting the arm bones.
Record the two sweep counts separately. Reject missing arms, initial overlaps and
unresolved contacts even when the last sampled joint clears the obstacle.
Review the images for skin crossing the wall.

### Network and reflection checks

Run `Project.Resources.Object.Spawn.ClientPresentation` in a standalone game
session on the clean map for [client assembly](../../Plugins/Resources/ProjectObject/docs/layer_contract.md#network-character-presentation)
refusal and recovery. Run these in separate rendered editor sessions.

```powershell
./scripts/ue/test/unit/run_cpp_tests_safe.ps1 -Map /Game/Project/Maps/Test/ClipMatrix_CleanMap -TestFilter ProjectIntegrationTests.Character.FirstPerson.TwoClients -TimeoutSeconds 400 -CompileMode None -PreExecCmds 'Module Load ProjectIntegrationTests' -UseTestExitOnly
./scripts/ue/test/unit/run_cpp_tests_safe.ps1 -Map /Game/Project/Maps/Test/ClipMatrix_CleanMap -TestFilter ProjectIntegrationTests.Character.FirstPerson.Reflection -TimeoutSeconds 400 -CompileMode None -PreExecCmds 'Module Load ProjectIntegrationTests' -UseTestExitOnly
```

[TwoClients](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonPresentationPIE.cpp)
starts a dedicated server and two client worlds in one process. Match reciprocal
player IDs, inspect the headed remote body standing and crouching in each
viewport and check the remote head height change. Only the owner runs the
local copy. A query-only corner at each simulated proxy's right hand isolates
remote contact after the unobstructed views.

[Reflection](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonReflectionPIE.cpp)
requires hardware ray tracing. Inspect the complete mirror image and the head
and body removal controls. The image change at each projected joint must
exceed both the background change by a factor of two and an absolute 0.02.
Keep the separate lighting and shadow checks in BodyPresentation.

### Separate packaged players

Use the [loopback probe](../../Plugins/Gameplay/ProjectCharacter/Source/ProjectCharacter/Private/Tests/PackagedLoopback.cpp)
only in a cooked Win64 Development game. The [runner](../../scripts/ue/test/character/packaged_loopback.ps1)
owns a listen host and a client on an exclusive loopback socket. It checks
replicated roles, reciprocal player IDs, world followers, owner animation,
both stances and clean shutdown. Capture on `UGameViewportClient::OnEndDraw`.
In the packaged offscreen player a ticker read can return a black buffer.
Inspect the four views and `result.json` in the printed evidence directory. This complements the dedicated-server PIE test. Shipping
has no probe command.

```powershell
$archive = 'tmp/character/packaged_loopback/dev'
./scripts/ue/package/package_release.ps1 -ClientConfig Development -RequiredCookMap /Game/Project/Maps/Test/ClipMatrix_CleanMap -OutputDir $archive
./scripts/ue/test/character/packaged_loopback.ps1 -Archive $archive
```

### Packaged owner view

Use the [standard Win64 Shipping package](../build/packaging_guide.md#canonical-script).
City17 is in the configured cook list. Use a fresh output directory for each
[capture](../../scripts/ue/world/test/capture_packaged_fixed_view.ps1).

```powershell
$exe = Join-Path $archive 'Windows/Alis/Binaries/Win64/Alis-Win64-Shipping.exe'
./scripts/ue/world/test/capture_packaged_fixed_view.ps1 -Executable $exe -Experience City17 -Map /City17/Maps/City17_Persistent_WP -PlayerLocation '-4990,12090,271' -LookAtLocation '-4972,12075,151' -SubjectLocation '-4990,12090,271' -SubjectClass /Script/ProjectCharacter.DefinitionCharacter -PlayerViewport -OutputDirectory tmp/character/shipping/down
```

Set `$archive` to the package output directory. For level view use
`-LookAtLocation '-4837,11961,271'`. Require an accepted receipt with
`player_viewport` true and check the camera against the actual subject
location. Inspect the downlook for the garment exterior. Without
`-PlayerViewport` the [world capture](../../Plugins/World/ProjectWorld/docs/pitfalls.md#an-external-camera-at-the-eye-can-show-the-world-head)
can render the head at the same coordinates. These fixed views cover loading,
possession and framing. Check motion separately.

### Jump and stair comparison

```powershell
./scripts/ue/test/character/capture_parity.ps1 -SkipDefinitionGeneration -TestFilter ProjectIntegrationTests.Character.Motion.JumpAndStairs -TimeoutSeconds 600 -ViewSize 640x360
```

Match the frame numbers in the [motion probe](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonMotionTest.cpp)
output under `<run>_Motion/`. Compare `timeline.csv` with owner and side views
at takeoff, peak separation and landing for level and downlook jumps.
The side camera follows the pawn for the forward jump, sprint and stops.
Check the playing sequence, root-relative head height, gait and landing pulse. Compare
driver pelvis and head motion, retarget displacement and eye height relative
to the capsule before attributing separation to the camera. Review consecutive
owner frames through the flat run, descending stairs and both stops. Record
temporal AA, motion blur and frame intervals. Synchronous readback affects
frame pacing.

### Matrix evidence

Standalone probes sample after animation. Copy, evaluation and sample frame
numbers must match. A corrected pose also needs a target from that frame and
a source revision matching the published world pose. Raw controls have no
active target. The [PIE checks](#city17-play-in-editor) sample by actor tick.

Require a frame that reaches the requested view, stance and movement in
each phase. [Motion checks](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ClipMatrixMotion.h)
project world velocity onto the requested forward or signed lateral axis.
Use control yaw for ClipMatrix and actor yaw for OwnerFraming, matching
their respective input paths. Require 100 cm/s along the requested axis,
600 for sprint and less than 1 cm/s planar speed for a grounded stop.
At zero yaw, negative Y is left. Keep 3D speed for diagnostics.

OwnerFraming starts with the Hero's default Run intent. The mapped
CapsLock toggle selects Walk and then restores Run before Shift selects
Sprint. Check input intent and graph gait separately. Each settled shot
must match the live movement speed cap within 1 cm/s. The three caps
must increase from Walk through Sprint.

Each jump needs airborne ascent followed by descent and ground contact.
The matrix can touch down during Fall, then must remain grounded through
Land. OwnerFraming records the descending frame between its Jump and Land
images. The validator uses velocity components, yaw and movement state to
verify the sequence. Run `ProjectIntegrationTests.Character.Evidence.Motion`
for wrong-direction, vertical-only and incomplete-flight controls.

Read the [selection trace](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ClipMatrixSelection.cpp)
after evaluation. Compare the highest-weight Motion Matching node's search
result and database with the sequence and time at the top of its blend
stack. UE 5.9 `PoseSearch/Source/Runtime/Private/MotionMatchingAnimNodeLibrary.cpp`
reads the same search result. The sequence heights exclude root travel.
The evaluated driver and retargeted body report actor-space root, pelvis
and head heights. Subtract each root before comparing. The top sequence
alone cannot explain a blended graph. Use Epic's [Motion Matching debugger](https://dev.epicgames.com/documentation/unreal-engine/motion-matching-debugging-in-unreal-engine?lang=en-US)
for the remaining contributors. Every matrix sample needs valid selection
and playback references. Each forward sprint must reach the Hero sprint
loop database with an approved selection and playing sequence at sprint
speed. The [capture validator](../../scripts/ue/test/character/validate_capture.py)
includes incoming Walk and Run transitions from that bank. Blending can
leave different selected and playing clips. Require Sprint gait at speed
even during the transition. On touchdown require a single negative velocity
pulse. For consecutive evaluations compare it to the last airborne Z
velocity within 0.001 cm/s, the precision of the paired motion CSV.

[AngleClamp](../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#localbody-first-person-correction)
must pass these measurements on every sample, including replay.

| Measurement | Required result |
|---|---|
| `openingBottomGapCm` | Both opening joints at least 6 cm beyond the final lower frustum plane |
| Eye to chest and each upper arm pivot | At least 12 cm |
| Neck chain length error | At most 4 cm |
| `upperAttachmentErrorCm` | Neck position in the rotated spine frame changes by at most 0.1 cm |

`proxyFailed` retains the historical consecutive-frame verdict, including
the neck pin distance, source head separation, upper-chain displacement and
spine sphere, ray and capsule intersections. These remain blocking for the
comparison modes. A rigid turn can move the chain without deforming it.
Investigate large source excursions with [paired footage](#jump-and-stair-comparison).

The [image check](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ClipMatrixImage.h)
uses the Hero and clean floor only. Require dark clothing in the center
or across the lower middle half where a crouched leg can appear off center.
Inspect each downlook replay for exposed interior, missing limbs and shadow.
Compare both timestamps in the sidecar. A replay uses the last available
phase frame if the original sample ran past the nominal duration.

Run `ProjectIntegrationTests.Character.Evidence.AngleClamp` for the geometry
controls. BodyPresentation shots 11 and 15 disable correction and must
expose the opening. Use `ClipMatrix.SprintStopOnly` for the short stop sequence.
Compare `ClipMatrix.Default` with `ClipMatrix.AngleClamp`, `ClipMatrix.Baseline`
(Disabled), `ClipMatrix.FilterV1` (TransitionGuard) and `ClipMatrix.ChainIK`.
The [capture validator](../../scripts/ue/test/character/validate_capture.py)
checks phase counts, pose identities, fit verdicts and image pairs.

The timeline compares world and owner wrist quaternions in actor space.
In the free-space control with zero shared spine yaw, apply the common
owner turn around the component axis before comparing wrist and elbow
displacement to the clavicle pivot shift. During contact the
[arm adjustment](../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation)
can change the two arm directions independently.
The report retains the full wrist displacement and angle. Palm and
finger-axis differences use the matching index and pinky bases on each hand.
Use consecutive frames and delta time for angular speed. A singular elbow plane
has no meaningful direction. Zero differences only show agreement between layers.
The first-person wrapper checks the evaluated strategy, pose timestamps, actual
view and consumed targets. Run `test_capture_census.ps1` and `python -B test_validate_capture.py`
from the character script directory to exercise refusal cases without launching UE.

## Five Focused Tests

| Test | Filter | Duration | What |
|------|--------|----------|------|
| IdleSnapshot | `...Parity.IdleSnapshot` | ~15s | Capture the definition-driven hero at rest |
| CleanPathIsolationMatrix | `...Parity.CleanPathIsolationMatrix` | ~180s | Definition-driven 4-mode fault-line isolation: driver -> retarget -> local -> full chain |
| CameraYawTimeline | `...Parity.CameraYawTimeline` | ~80s | Definition-driven scripted camera yaw sweep, bridge fields, visible mesh propagation |
| LocomotionTimeline | `...Parity.LocomotionTimeline` | ~68s | 15-phase movement matrix, JSONL + summary |
| SimpleAnimSanity | `...Parity.SimpleAnimSanity` | ~12s | Bypass ABP, play AnimSequence on DriverBody |

### CleanPathIsolationMatrix Baseline

Use the same spawned definition-driven hero in this order:

1. Mode A - `DriverBody` only
2. Mode B - `DriverBody -> WorldBody`
3. Mode C - `DriverBody -> WorldBody -> LocalBody`
4. Mode D - full owner-visible chain

The first mode that breaks is the real fault line.

Each mode runs the same fixed matrix:
- idle
- forward accel / steady / stop
- backward
- strafe left / right
- diagonal left / right
- crouch idle / forward
- idle yaw 30 / 60 / 100
- yaw back
- move + yaw
- jump / fall / land

Each sample records:
- phase, time, engine frame
- actor/control yaw
- speed, acceleration, movement mode
- gait, stance, movement direction
- rotation mode, state machine state, target rotation delta
- `Enable_AO`, `ShouldTurnInPlace`, `NoValidAnim`, `CurrentSelectedAnim`
- transition history tail
- input-state aim/strafe/crouch flags
- driver/world/local bone transforms
- visible mesh identity

Failure layers:
- Layer 1 - MM contract
- Layer 2 - raw driver pose
- Layer 3 - retarget propagation
- Layer 4 - owner-visible full-chain propagation

### CameraYawTimeline Matrix (13 phases)

| # | Phase | Duration | Input |
|---|-------|----------|-------|
| 0 | IdleSettle | 1.0s | none |
| 1 | IdleYaw30 | 1.0s | idle, yaw 0 -> 30 |
| 2 | IdleYaw60 | 1.0s | idle, yaw 30 -> 60 |
| 3 | IdleYaw100 | 1.0s | idle, yaw 60 -> 100 |
| 4 | IdleHold100 | 1.0s | idle, hold yaw 100 |
| 5 | IdleBackTo0 | 1.0s | idle, yaw 100 -> 0 |
| 6 | MoveForward | 2.0s | forward |
| 7 | MoveForwardYaw90 | 2.0s | forward, yaw 0 -> 90 |
| 8 | StrafeLeft | 1.5s | left |
| 9 | StrafeRight | 1.5s | right |
| 10 | CrouchIdleYaw90 | 1.5s | crouch idle, yaw 0 -> 90 |
| 11 | CrouchForwardYaw | 1.5s | crouch forward, yaw 90 -> 180 |
| 12 | StopFinal | 1.0s | none |

CameraYawTimeline samples every 0.25s and records:
- actor yaw, control yaw, actor-control delta
- top-level ABP values such as `RotationMode`, `Enable_AO`, `ShouldTurnInPlace`, `AOYaw`
- bridge-fed `CharacterProperties` such as `OrientationIntent` and `AimingRotation`
- driver mesh, world-visible mesh, and owner-visible mesh bone transforms and anim bindings
- turn-state evidence such as `TransitionHistory`, `CurrentSelectedAnim`, and `TargetRotationDelta`
- root-turn evidence from root bone facing, not only component yaw

Use this test to answer a specific question:
- are bridge values wrong, or is the visible definition-driven mesh chain bypassing the retargeted world visual layer?

Current gate intent:
- `BridgeTracksControlYaw` must be true in yaw-sweep phases
- the definition's `WorldBody` must animate with its configured retarget class
- the owner-visible body must explicitly copy the retargeted `WorldBody` pose
- owner presentation can change the copied root, torso, neck and arms. Use CrouchTurn to check the turn and PoseDirections to isolate free-space arm motion.
- torso/head must respond during yaw-sweep phases
- large idle-yaw phases must either enter a turn clip/state or remain in an already-active turn clip while body/root catch-up continues
- large turn phases must also show a root/body catch-up sign:
  actor yaw movement, root bone facing movement, or non-zero target rotation delta

Important:
- `IdleHold100` is a hold phase, not a fresh yaw-response phase
- a stale phase-boundary sample or idle head sway cannot establish a turn. Check the sustained turn state and root response during large idle-yaw phases.
- `CameraYawTimeline` validates only the current definition-driven runtime

### LocomotionTimeline Movement Matrix (15 phases)

| # | Phase | Duration | Input |
|---|-------|----------|-------|
| 0 | IdleSettle | 2.0s | none |
| 1 | ForwardAccel | 1.0s | forward |
| 2 | ForwardSteady | 2.0s | forward |
| 3 | ReleaseStop | 1.5s | none |
| 4 | Backward | 2.0s | back |
| 5 | StrafeLeft | 2.0s | left |
| 6 | StrafeRight | 2.0s | right |
| 7 | DiagForwardLeft | 2.0s | fwd+left |
| 8 | DiagForwardRight | 2.0s | fwd+right |
| 9 | CrouchIdle | 1.0s | crouch |
| 10 | CrouchForward | 2.0s | crouch+fwd |
| 11 | Uncrouch | 1.0s | uncrouch |
| 12 | TurnLeft | 1.5s | yaw -90/s |
| 13 | TurnRight | 1.5s | yaw +90/s |
| 14 | JumpFallLand | 2.0s | jump |

Three-layer sampling every 0.25s: Movement ground truth, ABP semantic state, component-space bone poses.

### LocomotionTimeline Output Files

- `definition_locomotion_timeline_{RunId}.jsonl` -- one JSON object per sample
- `definition_locomotion_summary_{RunId}.json` -- per-phase peak speed, foot vertical range, crouch/air flags

### CameraYawTimeline Output Files

- `definition_camera_yaw_timeline_{RunId}.jsonl`
- `definition_camera_yaw_summary_{RunId}.json`

### CleanPathIsolationMatrix Output Files

- `definition_clean_path_timeline_{RunId}.jsonl`
- `definition_clean_path_summary_{RunId}.json`

### IdleSnapshot Flow

1. boots the game with `-ProjectSkipFrontEnd`
2. verifies the possessed pawn is `DefinitionCharacter`
3. waits for assembly and animation readiness
4. captures the definition-driven character
5. verifies the JSON sidecar exists

---

## Source Of Truth

[Hero.json](../../Plugins/Resources/ProjectObject/Content/Human/Hero/Hero.json)
is the authored input. The pawn spawns from the generated ObjectDefinition.
After editing the input, use the [generation workflow](../data/README.md#data-pipeline-architecture)
and verify the captured definition ID and mesh bindings before comparing poses.
The [Hero overview](../animation/README.md#first-person-hero) links each stage
to its implementation and policy.

## How It Works

1. `capture_parity.ps1` preloads the editor-built `ProjectIntegrationTests`
   module, then calls `run_cpp_tests_safe.ps1` with `-ProjectSkipFrontEnd`
   and one shared `CharacterCaptureRunId` for every selected test
2. Boot bypass in `UProjectLoadingSubsystem::StartInitialExperience()` skips menu travel
3. `FCharacterParityIdleTest` runs as a latent command:
   - Stage 0: Wait for and verify a possessed `DefinitionCharacter`
   - Stage 1: Wait for assembly readiness and capture definition-driven state
   - Stage 2: Verify the JSON sidecar exists
4. `FCharacterParityLocomotionTest` runs the 15-phase movement matrix on the
   same definition-driven pawn and writes a definition timeline and summary.
5. `FCharacterParityCameraYawTest` validates the definition-driven camera/body path:
   - Stage 0: Wait for possessed pawn in any game world
   - Stage 1: Ensure `DefinitionCharacter` is active
   - Stage 2: Wait for assembly readiness and the retargeted visual chain
   - Stage 3: Settle streaming and animation state
   - Stage 4: Run the 13-phase yaw timeline
   - Stage 5: Write the definition summary and validate turn-state/root-catch-up evidence
6. `FCharacterCleanPathIsolationTest` isolates the definition-driven mesh chain:
   - Stage 0: Wait for possessed pawn in any game world
   - Stage 1: Ensure `DefinitionCharacter` is active
   - Stage 2: Capture original mesh wiring
   - Stage 3: Apply Mode A-D one at a time on the same hero
   - Stage 4: Run the shared scripted matrix in each mode
   - Stage 5: Write the definition clean-path summary and classify the first failing layer

The wrapper rejects the run unless the test module ready marker is present and
the discovered, started, and completed counts agree. Duplicate start or
completion markers, missing expected names, unexpected names, and any failed
test also reject the run. The default broad filter locks the exact five test
names. Required artifacts must exist and be non-empty for the same shared RunId;
C++ write failures are automation errors, and the wrapper independently checks
the resulting files. Captures, timelines, and summaries are reported separately;
unrelated JSON schemas are never suggested as a diff.

Camera yaw and clean-path captures require unique frame IDs and matching nonempty
phase counts. When a periodic sample coincides with the end of a phase, the end
sample owns that frame. Clean-path modes B and C substitute the driver asset.
Use the unchanged Hero for actual skin and binding comparisons.

Start measurement after new phase input takes effect. A boundary sample
can still contain the previous phase's yaw, movement or crouch state.

## Debug Commands

| Command | Effect |
|---------|--------|
| `project.character.debug 0` | Hide overlay |
| `project.character.debug 1` | Show overlay with runtime model, pawn, capabilities, camera, meshes, bones |
| `project.character.capture [label]` | Screenshot + JSON sidecar to `Saved/Validation/CharacterDebug/` |

---

## Overlay Fields

- Runtime model identifier (`definition_driven` for ObjectDefinition-hosted captures)
- Pawn class, definition ID
- Capability IDs and active state
- Camera parent, socket, transform
- Mesh components: asset, parent, visibility flags, animClass
- Selected bone transforms: root, pelvis, spine_03, spine_05, neck_01, head

---

## Runtime Fields To Compare

Good first checks in the capture JSONs:
- `runtimeModel`
- `definitionId`
- `pawnClass`
- `assemblyState`
- `capabilities`
- `camera`
- `movement`
- `capsule`
- `meshes`
- `boneTransforms`
- filenames grouped by the same RunId

Important definition-driven expectations:
- `assemblyState = Ready`
- active capabilities include `MotionMatching` and `LocalFirstPerson`
- mesh roles appear for:
  - `DriverBody`
  - `WorldBody`
  - `LocalBody`
  - `Head`

---

## Log Markers

Search logs for:
- `LogSkeletalAssembly`
- `CharacterDebugCapture`
- `MotionMatching`
- `DefinitionCharacter`
- `Timed out`
- `FAILED`

Ignore repetitive `LogVitalsViewModel: Warning: RefreshFromASC: Cached ASC is stale/null` unless the task is explicitly about vitals binding.

---

## Boot Bypass

`-ProjectSkipFrontEnd` flag in `ProjectLoadingSubsystem.cpp` skips the Orchestrator's initial experience load (which travels to MainMenu). The gameplay map stays loaded so automation tests have a possessed pawn.

The standalone game captures and packaged Development loopback runner
pass the flag. Editor PIE and normal game boot keep their usual routes.

---

## Known Non-Bugs

Do not file these as regressions without stronger evidence:
- bone transform differences are expected when capture timing or movement state differs
- an intentionally empty role mesh is valid only when a runtime assembly owner supplies it
- visibility-driven defaults only apply when a mesh entry explicitly sets `visibility`

---

## Implementation references

- [Idle capture](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/CharacterParityIdleTest.cpp),
  [locomotion](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/CharacterParityLocomotionTest.cpp),
  [camera yaw](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/CharacterParityCameraYawTest.cpp)
  and [isolation](../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/CharacterCleanPathIsolationTest.cpp)
- [Runtime capture component](../../Plugins/Systems/ProjectSkeletalAssembly/Source/ProjectSkeletalAssembly/Public/CharacterDebugCaptureComponent.h)
- [UE inspection guide](agent_ue_inspection.md) - broader dump and inspection patterns
