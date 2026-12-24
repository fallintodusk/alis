# Reuse native character animation

**DONE - development scope closed 2026-12-24** | Animation | [Animation owners](../../../docs/animation/README.md)

[Goal](#goal) | [Authority](#authority-register) | [Audit](#responsibility-audit) | [Source](#source-checks) | [Results](#development-evidence) | [Verified work](#verified-work)

## Outcome

The native animation refactor and five Hero stair courses closed in
development. [Final runs](#rendered-shoe-clearance) covered 2,856
stair frames, 872 clean turn samples and 435 wall samples. Camera
placement stayed independent and both views shared the corrected legs.

City17 rail contact failed. The railing task remains open in the animation
backlog. The follow-up "Simplify shared character animation" owns
the remaining animation checks and release handoff. No release
qualification is implied.

## Goal

Reduce custom animation work while preserving Hero's first-person view,
complete external character and GrandPa's world-only presentation. Use the
[railing case](../../02_backlog/animation/20261223-1211_gameplay_resolve_animated_body_contact_at_railings.md#verified-evidence)
as a regression. The [closed camera record](20260921-1208_gameplay_investigate_first_person_camera_and_animation.md#validation-review-and-development-decision)
holds the earlier controls and package evidence.

## Authority register

### Operator decisions

- **D1** Refactor across the character pipeline and maximize Epic reuse. Remove redundant code wherever the existing implementation covers the need. 2026-12-23.
- **D2** Keep the accepted camera, shared motion, continuous owner exterior and complete world head and shadows. Earlier first-person framing exposed the neck. 2026-12-22.
- **D3** Derive corrections from character proportions and geometry so changing rig, height or motion does not require tuning each character. 2026-12-23.
- **D4** Keep release qualification separate so development can continue. 2026-12-23.
- **D5** Close the verified development work and defer further simplification to the backlog. 2026-12-24.

### Operator gates

No operator decision required for the local refactor. The review suggests
options. It does not select a replacement solver.

### Working assumptions

- **A1 [ACTIVE]** Preserve the installed sample graph as the upgrade boundary. Reconsider if an equivalent native input path is demonstrated.
- **A2 [ACTIVE]** Keep Hero's FK transfer as the control. Diagnose contact and landing at the first incorrect stage before changing a graph.

## Responsibility audit

Baseline `dd143491b8`, launcher UE 5.9.0 CL 61469031. Follow the
[pose diagram](../../../docs/animation/diagrams/main.md) for runtime order.

| Responsibility and owner | Decision | Evidence and consequence |
|---|---|---|
| [Character](../../../Plugins/Gameplay/ProjectCharacter/docs/design.md#first-person-eye) movement and network prediction | REUSE | Character Movement handles simulation and replication. Mover would replace that contract with no measured benefit for this problem. |
| [Gait intent](../../../Plugins/Foundation/ProjectCore/Source/ProjectCore/Public/Interfaces/IMovementGaitSource.h), restrictions and view | KEEP | Game state supplies intent, the capsule and projection protect the fitted eye. The graph cannot infer permitted gait from speed alone. |
| [Assembly](../../../Plugins/Systems/ProjectSkeletalAssembly/docs/architecture.md#assembly-component), [Hero](../../../Plugins/Resources/ProjectObject/Content/Human/Hero/Hero.json), [GrandPa](../../../Plugins/Resources/ProjectObject/Content/Human/GrandPa/GrandPa.json) | COMPOSE | Definitions choose driver, mesh roles, retarget graph and capabilities. Only Hero requires the owner copy. |
| Sample locomotion, trajectory, pose search, database choice, blending and warping | REUSE | Both definitions select `ABP_MotionDriver`, a child of `SandboxCharacter_CMC_ABP`. Retain the graph and its [console variables](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#sample-animbp-console-variables). No second trajectory, orientation, stride or planting pass. |
| [Motion Matching inputs](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#motionmatching-adapter-flow) | ADAPT | One typed snapshot written by the primary child event after the parent returns. UE then chooses immediate or deferred update. No post-process input, linked instance or timer. |
| [World transfer](../../../Plugins/Resources/ProjectAnimation/README.md#world-body-retargeting) | CONFIGURE | Reuse IK Retargeter and data-only children. [Controlled comparison](../../02_backlog/animation/20261223-1211_gameplay_resolve_animated_body_contact_at_railings.md#retarget-controls) found 219 knee reversals before the Hero correction and zero after it. |
| [Shared contact](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation) | KEEP | The capsule does not enclose every animated support. The definition opts into VisualBodyContact independently of owner presentation. Assembly Ready installs the world callback before leader pose and CopyPose. |
| [Owner fit](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#localbody-first-person-correction) | ADAPT | Native CopyPose with exact lower body parity, bounded spine yaw, projection clearance and checks on changed arms. The shared pose has no owner frustum. No feedback into locomotion or the eye. |
| [External presentation](../../../Plugins/Resources/ProjectObject/docs/layer_contract.md#skeletal-assembly-extensions) | CONFIGURE | UE leader pose, visibility, shadow and reflection settings preserve the complete character. |
| [Motion primitives](../../../Plugins/Systems/ProjectMotionSystem/README.md#motion-primitives) | KEEP | Openable components still use scalar damping backed by `FMath::SpringDamper`. Sway has a separate purpose. |
| Parallel character contracts and unused math | REMOVE | No consumer found for the pose component/provider, gait and stance types, skeleton driver, base instance, locomotion set, vector spring or midpoint IK stub. Removed the ProjectAnimation dependency on ProjectMotionSystem from rules, descriptor and [boot manifest](../../../Plugins/Boot/Orchestrator/Data/dev_manifest.json). |
| [Evidence](../../../docs/testing/character_parity.md#matrix-evidence) | COMPOSE | Read Pose Search and actual playback. Use GeometryCore for test-only surface crossings. Pair with a trace for blend attribution. |

## Source checks

- The installed sample under `Plugins/ThirdParty/MotionMatching/Content/Blueprints` references `BPI_SandboxCharacter_Pawn`, `S_CharacterPropertiesForAnimation` and `S_PlayerInputState`. [Property Access](https://dev.epicgames.com/documentation/en-us/unreal-engine/property-access-in-unreal-engine) needs a graph binding. It cannot change those consumers by adding a C++ property. Keep the [sample](https://dev.epicgames.com/documentation/en-us/unreal-engine/game-animation-sample-project-in-unreal-engine) intact. A new animation framework offers no demonstrated reduction in this conversion.
- In `Engine/Source/Runtime`, compare `Engine/Private/Components/SkeletalMeshComponent.cpp` (`TickAnimInstances`), `Engine/Private/Animation/AnimInstance.cpp` (`UpdateAnimation`) and `CoreUObject/Private/StructUtils/UserDefinedStruct.cpp` (`CustomFindProperty`). [Epic documents immediate update](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-optimization-in-unreal-engine) for some root motion and other configurations.
- Graph asset references include Pose History, Offset Root Bone, Steering, Orientation Warping, Foot Placement, Leg IK, Blend Stack, Inertialization and Dead Blending. References establish availability. They cannot establish node weights, duplicate corrections or the cause of a low landing. Compare the same frames in [Rewind Debugger](https://dev.epicgames.com/documentation/en-us/unreal-engine/motion-matching-debugging-in-unreal-engine).
- [Third Person](https://dev.epicgames.com/documentation/en-us/unreal-engine/third-person-template-in-unreal-engine) names `CR_Mannequin_BasicFootIK`. In the installed High template, `ABP_Unarmed` references `CR_Mannequin_FootIK` under `Templates/TemplateResources/High/Characters/Content/Mannequins`. MoverExamples contains BasicFootIK. Both rig assets contain sphere trace, pelvis, PBIK and DisableLegIK symbols. This is static evidence. [Lyra](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-in-lyra-sample-game-in-unreal-engine) describes compensating actor rotation with root yaw. Neither reference provides the targets for a specific Hero railing collision.
- In `AnimNode_FootPlacement.cpp`, MaxGroundPenetration bounds interpolation relative to the traced plane. It cannot certify shoe clearance over a tread edge. In `AnimNode_LegIK.cpp`, GatherDebugData reports the chain weight. In `AnimNode_SkeletalControlBase.cpp`, ActualAlpha is separate from LOD and bone validity checks.
- `IKRigEditor/Private/Toolsets/IKRetargetEvaluationToolset.cpp` exposes `RetargetFrame` and `RetargetPose` for controlled editor comparisons. Replay the same skeleton, source pose and profile before proposing a transfer change. This tool cannot replay the complete in-game blend and contact order.
- [Native contact options](../../02_backlog/animation/20261223-1211_gameplay_resolve_animated_body_contact_at_railings.md#ue-59-reuse-audit) separate target discovery from solving. Two Bone IK and Full Body IK accept goals. Foot Placement looks for walkable support. No inspected node supplies the level railing targets, capsule filters and publication order together. Keep the pre-publication hook until a measured replacement passes identical poses. Physics Control changes the simulation lifecycle.
- Searched code, config, generators, loose content (15,347 map and asset files) and available cooked metadata for the removed names. No external consumer found. A string scan cannot prove absence inside packed containers. Verify a fresh cook separately.

## Development evidence

Run IDs use UTC prefix `20261223_`. See [capture commands](../../../docs/testing/character_parity.md#first-person-captures).
The Development editor build passed (`boundedBuild.log`). Logs under
`tmp/character/native-reuse/` and captures under
`Saved/Validation/ClipMatrix/` are disposable.

| Check | Observation |
|---|---|
| [DriverInputs](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/Tests/MotionBridgeTest.cpp) | Verify the primary child, parent class, override and authored schema. Require actual motion in both schedules below. |
| [Validation controls](../../../scripts/ue/test/character/test_validate_capture.py) | 22 tests. Moving treads at 400 cm/s after one valid 500 cm/s sample reject idle. Flat and stair controls reject continuous starts, a single final loop sample and missing, duplicated, zero or invalid grounding metadata. A controlled blocked stand requires an explicit hitch observation. Invalid cases include transition-only Walk, Run and Sprint, interrupted motion, disabled looping, frozen or alternating time, implausible advance, a run loop in flight or at impact, premature idle and mismatched timing, touchdown, velocity, gap or height. Valid controls cover wraps, reselection, transitions, braking and subsequent idle. An additional in-memory replay rejected 13 corruptions of the captured OwnerFraming and Motion rows. |
| Direction and framing | Default `112248_369` passed 3,077 samples. Sprint-stop `112516_304` passed 2,218. The second stop entered idle at speed zero after 22 braking frames. OwnerFraming `111822_061` passed 13 shots. Walk, Run and Sprint reached 396, 442 and 438 actual loop samples respectively. The earlier shorter runs do not establish this. |
| World path | [GrandPa](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/WorldCharacterMotionTest.cpp) reached `M_Neutral_Run_Loop_F` at 500 cm/s for three consecutive samples and stopped on `M_Neutral_Run_Stop_F_Lfoot`. `npc7/tests.log` covers driver and retarget revisions, no owner copy and no contact opt-in. Navigation is untested. |
| Presentation | BodyPresentation `114328_660`, TwoClients `114054` and Reflection `114310` passed. Both clients reported zero unresolved contacts in the proxy corner. Reflection controls verify a visible head and body. The baseline image is soft. |
| Motion | `100719_272` failed at four treads with a 316 ms median stair interval. `101951_417` and `102321_306` passed at 960x540 with eight treads. Inspected frames 2040-2042 in the latter with AA mode 4 and blur 0. Readback limits conclusions about trails at playing speed. |
| Contact | Final ViewContact `114923_280` passed 228 samples. Minimum measured camera and skin clearances were 6.67 and 3.99 cm. Clean CrouchTurn `114153` passed 19 phases and 998 samples. City17 `115206` failed nine phases despite 719 clear views. Both roles stayed within the stance budget. See [spline evidence](../../02_backlog/animation/20261223-1211_gameplay_resolve_animated_body_contact_at_railings.md#animated-surface-evidence). |
| Independent consumer | `Project.Motion.Kinematic.CriticalSpringHitch` passed after the unused math was removed. |

### Running landing

Compare `102321_306_Motion` frames 1857-1861 in the paired CSV, JSONL,
owner and world images. The active database changes from Jumps to
Stand_Run_Lands_Light on touchdown at 1858. At 1859 the peak eye-to-world
head distance is 81.614 cm. The eye is at actor Z 73. Both roots are at
-90. The driver head is at -7.432, the world head at -3.597 and the
root-relative head of `M_Neutral_Jump_F_Land_Run_Light_Rfoot` at 94.442.
The external pose shows a deep forward bend. The world retarget raises
the head by 3.835 cm. The low pose exists upstream of that transfer.
Inspect the root separately. Its X changes from 0 to -75.455 cm while
pelvis X changes from -15.046 to -14.761 cm. Treating the root delta as
a translation of the entire body would misdiagnose this sample.

In the earlier run the active node contains the landing at 0.747 s and two outgoing starts.
All three report 88 profile entries. In the next frame only the landing
remains, with 73.172 cm separation. The stack returns to the running
bank at 1861. This reproduces the earlier 80.428 cm peak in `090119_507`.
Raw blend-in weights cannot assign the extra compression to a specific
control. Do not tune the eye or disable retargeting on this evidence.

Repeat `112417_951_Motion` has 168 paired samples and eight stair treads.
At frame 1712 the incoming landing has 0.589 head and pelvis weights.
At peak separation (1713, 80.650 cm) both reach 1.0. UE's
`AnimNode_BlendStack.cpp` maps the compact pose back to skeleton indices in
`GetBlendInWeightsCompactPose`. The trace uses the same skeleton indices. The remaining jump
player in the stack does not imply a continuing head blend. The landing
sequence already places the head 95.766 cm above the root at 0.756 s.
Driver height is 83.858 cm and retargeted height 87.658 cm. Both roots
remain at actor Z -90. The sequence accounts for the deep bend, with
11.908 cm of additional lowering before transfer. At the pelvis the
corresponding difference is only 0.151 cm. Inspect `world_1713.png`
and `owner_1713.png` together. The bend is visible externally while the
eye remains stable. The 117 ms frame interval limits visual inference.
Isolate the remaining driver delta with Rewind before changing the graph.

Standalone `122650_374` passed playback and traversal with 129 samples.
At 996 the left-foot light landing reaches 93.188 cm eye separation.
The clip places the head 86.085 cm above the root at 0.754 s with full
head and pelvis weights. The driver lowers it to 69.258 cm. WorldBody
raises it to 71.891 cm. The 128 ms interval and deep forward bend in
`world_996.png` warrant an independent normal-cadence comparison.
`owner_996.png` shows the floor, right hand, knee and shadow.

The stricter offline gate rejected `141211_941_Motion`. On the original
flat control all 16 samples at 500 cm/s played a non-looping sprint-to-run
transition. The descent did reach a loop. Extend both lead-ins equally
without changing the separate short geometry courses.

In that same capture the peak running landing separation of 70.704 cm
occurred one frame after impact at 1712. Head Z relative to the actor
was 4.59 before Foot Placement, 4.44 entering Leg IK, 4.44 on the driver
and 8.42 after transfer. The top transition had only 0.137 raw head
weight over the landing. The low posture is present before grounding.
Use the stack and upstream graph to isolate the remaining blend and
orientation contributions. Leave the eye unchanged.

The longer `141656_183_Motion` passed 231 paired frames. At run speed
46 of 51 flat and 23 of 46 stair samples played loops, covering all
eight treads. Compare `owner_1871.png` and `world_1871.png`. The latter
shows a deep bend one frame after impact. The eye remained at actor
Z 73 and peak separation was 82.500 cm. The light landing at 0.738 s
reported full head weight and root-relative head Z 93.17. Head height
above the root was already 81.47 entering Foot Placement, 81.33 after
it, 81.33 after Leg IK and 85.20 on WorldBody. Investigate the 11.70 cm
difference before grounding. The frame lasted 105 ms. Immediate PIE
`141836_Grounding` with `a.ParallelAnimUpdate=0` passed 982 paired frames
and eight treads. At peak separation (1073, 82.266 cm), head height
was 81.91 before Foot Placement against 93.62 in the raw landing.
Default PIE `142010_Grounding` passed 1,098 paired frames. It recorded
199 flat and 161 stair loop samples at run speed across all eight
treads. At peak separation (2928, 83.336 cm), the pre-control height
was 79.79 cm against 91.09 raw. These observations localize the
difference upstream without identifying one contributing control.

### Native grounding and animated stairs

The [graph and shoe checks](../../../docs/testing/character_parity.md#jump-and-stair-comparison)
run separately from screenshot review. UE 5.9 Development editor
`observeBuild.log`, PIE `123531_Grounding` and game `123638_Motion`
passed. In all 844 PIE and 165 game samples the Leg IK component pose
link (48) consumes Foot Placement (47). The branch and both alphas
read 1. The driver uses foot and ball pairs, contact curves, pivot
around ball, interpolated floor and pelvis, horizontal rebalancing 0.3,
max horizontal offset 10, max offset 250 and ground interpolation
penetration allowance 20 cm. Pelvis offset in air is disabled.
Leg IK has rotation limits and 12 iterations. The world graph has
one retarget node feeding its root. Keep the graph settings as the
comparison baseline. The settings file is an instance snapshot.

Discard `122910_Grounding`: the debugger forced immediate update and
all 418 selections were idle. With passive sampling and
`a.ParallelAnimUpdate 0`, `123737_Grounding` independently failed at
459.247 cm/s in frame 1197. See UE `AnimInstance.cpp` method
`NeedsImmediateUpdate` and `SkeletalMeshComponent.cpp` method
`TickAnimInstances`. The former post-process adapter needed a deferred primary update.

The native pawn does not implement the sample Blueprint interface. A
linked update ran too early. The parent wrote the input again and the
500 cm/s run still played idle. Keep the sample intact. The child event
calls the parent and publishes the typed snapshot on return. Regenerated
both definitions. Default game `130954_841_Motion` passed 173 samples and
eight treads. Forced immediate PIE `131130_Grounding` passed 798 samples,
eight treads and 409 samples at least 450 cm/s without idle. GrandPa
passed separately (`stageWorld/tests.log`). Final default PIE
`134513_Grounding` paired 763 frames, including 398 at least 450 cm/s
with zero idle selections and eight treads. Peak separation remained
83.443 cm. Clean `134541_CrouchTurn` passed 832 samples. All 16 exact
checks in `postUnits-*.log` passed. These runs verify input order,
not clearance. The packaged loopback probe now checks the configured
primary instance and pose revision. A fresh cook remains open.

The default PIE run includes 158 sprint loop samples, three landing pulses and
eight distinct treads. Peak running separation 83.330 cm at frame 1216
occurred with 19.651 ms delta and full incoming head weight. The clip head
height is 92.056, the driver 79.947 and WorldBody 83.948 cm above root.
Compare the same right-foot clip at frame 1979 of `123638_Motion`
(83.195 cm separation). The low driver pose persists without pixel readback.

`123032_StairContact` failed independently on both bodies. The lowest
projected shoe vertex was +0.683 cm on the 70 cm descent, -2.550 on the
30 cm descent, -20.436 on ascent and -13.164 during diagonal stop and turn.
Neither body established a clear split stop. At the uphill minimum
(frame 1737) driver and world pelvis Z were -36.689 and -37.699 cm.
At frames 1766-1767 the driver X moved -14.698 to -14.855 cm while
world X moved -44.191 to -14.574 cm. The fit rejected a nonplanar
contact at 1767. Separate the upstream vertical motion from the abrupt
horizontal shift before proposing a correction.

Disabling only `a.AnimNode.FootPlacement.Enable.Lock` for the process
(`nolock/tests.log`, `123828_StairContact`) gave +0.690, -2.013, -21.348
and -13.806 cm in the same four courses on both bodies. In
`AnimNode_FootPlacement.cpp` this disables WantsToPlant. It leaves ground
tracing and pelvis adjustment active. The short steps still fail. These
are live repeats with different cadence, so the small differences do not
establish an improvement. Keep the default.

### Same-frame attribution

`131438_StairContact` recorded 1,910 frames across five courses and
five stages. The arm pass preserved the retargeted shoe data. At
3157-3158 the retargeted pelvis X changed from -12.898 to -13.005 cm.
Shared contact applied 31.838 cm and then rejected the next fit. The
published X changed from -44.735 to -13.005 cm. Uphill, 99 frames had
a shift and 54 had a rejected fit. This isolates the lateral jump.

The uphill minima were -25.933 cm on the driver, -21.821 after transfer
and after arms, and -20.569 on both published bodies. These are signed
vertical discrepancies at different frames, not separation distances.
The branch and controls had full weight at the world minimum. The
driver already crossed. At the same modal 175 cm/s and gait 1 the
70 and 30 cm descents measured -2.287 and -0.778 cm on WorldBody.
The fast 70 cm descent measured +0.682 cm. Keep the fast control.
Neither the speed nor the tread depth alone explains the failure.

### Step support result

`traceStair/tests.log` showed leg sweeps meeting the riser and initial
overlaps at its edge. UE 5.9 `PhysInterface_Chaos.cpp` uses
`BuildOverlapAll` in `LineTrace_Geom`. The top was present but the
overlap failed `IsWalkable`. [Step support](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation)
restores the capsule response on that same blocker. A per-sweep limit
still missed the second tread on 25 frames of `133357_StairContact`.
The final allowance is shared across the pose.

`133640_StairContact` in `finalStair/tests.log` had **zero shared shifts
and zero rejected fits** on 1,773 synchronized frames. Every frame showed
branch weight and both alphas at 1. Both bodies reached 25 stationary
split samples in total. The old counter did not establish continuity. The geometry gate still failed. Values are minimum signed
vertical gaps in cm. The last column counts frames with triangle
intersections on WorldBody / LocalBody.

| Course | Modal moving speed cm/s | Driver | Retarget, arms, world and owner | Riser frames |
|---|---:|---:|---:|---:|
| Fast down 70 | 500 | -1.396 | +0.685 | 0 / 0 |
| Down 30 | 175 | -2.336 | -0.794 | 2 / 2 |
| Up 30 | 175 | -25.698 | -21.595 | 162 / 165 |
| Diagonal stop and turn 30 | 175 | -3.653 | -13.669 | 115 / 116 |
| Matched down 70 | 175 | -3.674 | -2.310 | 0 / 0 |

- Uphill 1396 right toe over step 3 measured -24.494 on the driver and -21.595 after transfer. Peak near-ground displacement between consecutive samples was 6.675 cm on the driver, 6.418 from transfer through publication and 7.052 on the owner. Planting remains unobserved.
- Diagonal 1676 right heel measured +0.432 on step 2 on the driver and -13.669 on step 1 after transfer. The right toe stayed over step 2. Compare the shoe envelope and transferred transform at that edge. The meshes differ. The measurements alone cannot assign this to a retarget setting.
- Keep shared and owner clearance gates. The lateral fix leaves vertical placement to the original graph.

### Matched uphill experiment

`140810_StairContact` (`traceD/tests.log`) used temporary instrumentation
on the live Development instance. No asset edits. Five 30 cm ascents
of 147 frames each at 1/60 s game delta had identical selected and
playing assets, playback times, mirror flags and speeds by course index.
The blended transforms were not bit-identical. Both controls and the
branch read 1 throughout. All 735 shared fits resolved without shifts.
Discard `140606` because its extent accumulator never initialized.

Each row changes only the live [trace allowance](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/AnimationWarpingRuntime/FFootPlacementTraceSettings)
in cm. Read it back per frame. Use `up300` through `up304` in order.
The incoming driver skin reached -9.709 cm and crossed 49 riser frames
on every run. Compare minima within each stage, not as paired deltas.

| MaxGroundPenetration | Driver gap cm | World gap cm | World riser frames |
|---:|---:|---:|---:|
| 0 | -18.740 | -15.755 | 40 |
| 20 (installed) | -25.137 | -21.007 | 66 |
| 1 | -18.754 | -15.750 | 40 |
| 2 | -18.768 | -15.762 | 40 |
| 0 repeat | -18.739 | -15.753 | 39 |

The graph links show Remap Curves -> component space -> Foot Placement
47 -> Leg IK 48 -> local space -> pose history -> root. The [cached
inputs](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/AnimGraphRuntime/FAnimNode_SkeletalControlBase)
in `pre` and `placed` came from `AnimNode_SkeletalControlBase.cpp`
before applying each control. The intermediate skin includes the pelvis
offset before Leg IK brings the ankles to their targets. Do not treat
it as a publishable pose.

For this run only, captured UE 5.9 Foot Placement debug lines before
viewport flush. Each same-frame row had two successful traces and two
FK / aligned pairs in the graph's right then left order.
`AnimNode_FootPlacement.cpp` uses purple for walkable hits, blue for FK,
green for unplanted and red for planted. The line endpoints show the
interpolated support plane. Cross-check the colors and order against
the running engine before reusing this diagnostic.

- Swing, frame 915 at 20 cm. The right toe entered at +0.362 on tread 2. The trace hit tread 2 at Z 95.806 and the plane was at 85.035. Leg IK reached the requested ankle within 0.06 cm. The driver toe extended 0.228 cm past the edge onto tread 1 with a -25.137 gap. World footwear stayed over tread 2 at -6.844. At the same playback instant with zero allowance the driver still measured -12.756.
- Planted on one tread, frame 932 at 20 cm. Both the right hit and toe were on tread 1. The driver gap was -16.397 and the world gap was -13.087.
- Planted across an edge, frame 710 at zero allowance. Right support was on tread 6. The incoming toe cleared tread 5 by 11.362. The published toe reached 1.523 cm across the boundary onto tread 5 at -15.755. A valid ankle hit can coexist with a blocked toe.

UE limits interpolation against the detected plane. It does not bound
the entire skinned shoe or choose support for each toe. This trial
retained the installed baseline for [footprint comparisons](#native-footprint-and-leg-transfer).
A lower allowance alone failed both swing and plant clearance.
The temporary instance override, color sampling and intermediate skin
passes were removed. The [reusable probe](../../../docs/testing/character_parity.md#jump-and-stair-comparison)
retains the passive inputs, graph links and tread-relative measurements.

### Five courses with lateral support checks

`141020_StairContact` in `newStair/tests.log` used the installed controls
without debug drawing or timing overrides. [Step](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/Tests/VisualStanceContactTest.cpp)
owns collision classification. [StairSurface](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Unit/ClipMatrix/StairSurfaceTest.cpp)
owns interval and geometry controls. The integration course checks their
combined result with motion, retargeting and both presentations.

All 1,869 frames paired. Both controls and their branch had full weight.
There were zero rejected shared fits and zero lateral obstacle shifts.
World minima in course order were +0.682, -12.479, -20.431, -11.129
and -2.296 cm. At 2726 the 30 cm descent was worse than in `133640`.
The driver left heel was already at -13.819 on step 1 before transfer.
These free-running tests did not lock trajectory phase. Keep the
observed range when comparing future captures.

The diagonal hold failed from frame 3433. The left heel was 1.279 cm
below tread 3 while the right was 4.002 above tread 2. Through 194
consecutive frames over 1.606 s and 90 degrees, the initial heel
vertices moved up to 29.257 cm on WorldBody and 27.435 on LocalBody.
There were 55 and 60 riser-crossing frames. This includes actual turning
and stepping. The motion did not demonstrate a sustained split plant.

At 3578 the right ankle moved 3.984 cm uphill and 2.745 cm higher
during transfer. The ankle-to-ball heading changed from 154.67 to
176.04 degrees. The toe extent along the fixture changed from
[33.759, 43.300] to [28.179, 38.564] cm across the 30 cm boundary.
The limiting vertex on the other mesh was 3.335 cm higher in world
space, yet the gap changed from +1.535 on step 2 to -11.129 on step 1.
The arm and shared passes preserved that result. Compare foot orientation
and shoe extent at transfer before any vertical change. At the earlier
heel example (1676) the same height calculation gives +1.899 cm.
Neither comparison tracks a common vertex across different meshes.

### Native footprint and leg transfer

[Driver setup](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#grounding-ownership)
uses the existing UE 5.9 sphere sweep and zero interpolation allowance.
See `AnimNode_FootPlacement.cpp` lines 147-161 and 567-573 in
AnimationWarpingRuntime. The measured span on this mannequin is 15.152 cm.
No second grounding pass, added scene query or asset edit.

`142506_StairContact` (`nativeFoot2`) repeated the same uphill sequence
and playback times at 175 cm/s and 60 Hz. Each variant has 147 frames.
World minimum gap and riser frames changed from -19.97 cm and 66
(installed 20 cm allowance, 5 cm sphere) to -15.75 and 39 (zero, 5)
then -1.36 and 0 (zero, span). At frames 892 / 1075 the planted right
trace moved from tread 6 to 5. The world toe gap changed from -15.75
to +0.15 cm. During swing at 881 / 1064 it changed from -15.74 to +0.73.
The hidden driver still crossed on 29 frames.

Changing heel lift or pelvis height mode alone from the zero / 5
control did not improve the minimum. The installed runtime declares
`PelvisHeightMode` but has no corresponding read in the node implementation.
Exclude the extension trial. The graph still read 0.5 after requesting 1.

`142705_StairContact` (`nativeWide`) repeated five fixtures, 856 frames per
configuration. Compare installed -> zero / span. Speeds matched on all
courses. Sequence and time matched throughout the three 30 cm runs.
The 70 cm repeats differed in playback phase.

| Course | World minimum gap cm | World riser frames | Owner riser frames |
|---|---:|---:|---:|
| Fast down 70 | +0.68 -> +0.92 | 0 -> 0 | 0 -> 0 |
| Down 30 | -2.46 -> -1.88 | 9 -> 5 | 9 -> 5 |
| Up 30 | -19.98 -> -1.36 | 67 -> 0 | 67 -> 0 |
| Diagonal turn 30 | -15.02 -> -11.16 | 108 -> 20 | 114 -> 27 |
| Matched down 70 | -2.73 -> -2.42 | 36 -> 21 | 38 -> 17 |

Of 856 frames, riser crossings fell from 220 to 46 on WorldBody and
228 to 49 on LocalBody. Vertical failures fell from 302 to 108 and
310 to 111. Eight uphill world frames still had negative gaps. Peak world pelvis
displacement increased from 6.02 to 6.59 cm on the short descent and
4.72 to 5.25 on the diagonal. Keep SuddenMotionOnly. ComponentSpace
with the same footprint had seven below-surface frames on the fast
descent (minimum -2.23 cm). No variant shifted the shared pose laterally
or rejected a shared fit.

`143006_StairContact` is invalid for FK comparison. The Blueprint rewrote
the node profile. In `143429_StairContact` (`transfer2`) temporary retarget
asset copies applied the settings upstream. Both leg modes matched the
requested values on all 984 frames. Compare the 164-frame diagonal
repeats with matching sequence and playback time. Source transforms
still differed. Use these results for course comparisons only.

| FK mode | World / owner riser frames | Peak world near-ground XY movement cm |
|---|---:|---:|
| Interpolated repeat | 19 / 27 | 1.65 |
| OneToOne | 20 / 27 | 1.64 |
| MatchScaledChain | 72 / 50 | 5.89 |
| CopyLocal | 13 / 15 | 9.48 |

The initial Interpolated and MatchChain trials differed in playback
(23 / 29 and 100 / 86 crossings). Keep the existing FK transfer.
Lower crossing counts with CopyLocal came with greater movement and
worse minimum gaps on both bodies. The experiments used temporary
overrides and debug capture. The regular tests below use neither.

### Adapter regressions

The Development editor rebuild (`boundBuild.log`) and DriverInputs
(`scaleTrial`) passed. The driver export reads 15.151793 cm. The unit
test checks 0.75x, 1x and 1.25x scales, unchanged class defaults and a
missing ball. Scaled meshes still need a rendered course.

Clean-map Grounding passed in both update modes. Immediate
`144334_Grounding` (`boundImmediate`, verified `a.ParallelAnimUpdate=0`)
paired 959 frames, with 174 flat and 144 stair loop samples at run
speed. Default `144500_Grounding` paired 949 frames with 171 and 139.
Both covered all eight treads and exported the same radius. Peak landing
separations were 83.12 and 83.33 cm. Clean `144533_CrouchTurn` passed
911 samples (`nativeUnits-*.log`). The 22 Python validation controls passed.

`143556_StairContact` (`boundStair`) failed. All 1,873 uncapped frames
paired, with full control and branch weights. No rejected fits or shared
lateral shifts. The minimum projected opening gap was 9.00 cm.
World minima in course order were +0.67, -2.28, -15.49, -11.09 and
-2.34 cm. World / owner riser counts were 0 / 0, 6 / 6, 42 / 42,
54 / 64 and 0 / 0. Counting frames with either a vertical or riser
failure once per role, WorldBody had 269 and LocalBody 279. The prior
uncapped run had 594 and 600 of 1,869. Playback phases differed.

- Up 30, frame 3078. The Walk to Run transition at 1.267 s put the driver left toe 18.57 cm below tread 3. Leg IK reached the requested ankle within 0.06 cm. The transferred toe reached 0.69 cm across the edge at -15.49 cm. Investigate the requested support before tuning transfer here.
- Diagonal, frame 3472. The right toe cleared tread 2 by 3.43 cm. During transfer the ankle moved 9.00 cm horizontally and rose 1.47 cm. Ankle-to-ball heading changed from 109.72 to 128.73 degrees. The toe reached 1.94 cm beyond the 30 cm boundary. Its limiting vertex at 29.99 cm measured -11.09 on tread 1. Both shared passes preserved the result.
- The hold failed from 3357. Over 199 frames and 90 degrees, initial heel vertices moved up to 49.43 / 46.14 cm. This exceeds the previous uncapped run. At fixed time steps world displacement went from 58.50 to 34.63 cm. The hold fails under both schedules.

`143749_625_Motion` passed 222 paired frames. At run speed 43/48 flat
and 23/45 stair samples played loops, covering all eight treads.
`owner_1804.png` and `world_1804.png` show the view and a deep bend
one frame after impact. The 114 ms tick reached 94.39 cm eye separation.
Head height above root measured 81.25 cm in the raw landing, 69.75
entering Foot Placement, 69.70 on the driver and 72.46 after transfer.
The drop precedes grounding. This playback pass does not accept posture.

ViewContact `143853_967` passed 494 samples with 6.64 cm minimum front
wall near-plane clearance. Minimum world / owner skin clearances were
5.10 / 9.30 cm. Both roles reported zero unresolved contacts in 501
profiled poses each. GrandPa passed WorldCharacter (`boundNPC`).

The [City17 railing regression](../../02_backlog/animation/20261223-1211_gameplay_resolve_animated_body_contact_at_railings.md#shape-and-width-controls)
failed again. At `144125`, 748 views passed. Owner rejections rose from
77 to 121 while world rejections fell from 151 to 106. Free-running
poses varied. Across 763 profiled pairs `boundCity` recorded 1,511 /
1,373 support queries and 6,616 / 2,837 stance sweeps, or 16.17
combined queries per pair under the same counting convention below.

### Footprint control across frame rates

`151437_StairContact` (`walk60`) and `150754_StairContact` (`walkRadius`)
kept the zero interpolation allowance and compared the reference span
to span divided by the sine of the walkable angle (15.152 -> 21.516 cm).
This estimates sphere reach at a lip. It cannot predict UE walkability.
`FindPlantTraceImpact` in `AnimNode_FootPlacement.cpp` uses Character
Movement's `IsWalkable`, which reads the hit surface normal and component
overrides. Sequence, playback time and speed matched for all 458 and
915 paired short-course frames at 60 and 120 Hz respectively.

| Short course | World riser frames at 60 Hz | Owner at 60 Hz | World at 120 Hz | Owner at 120 Hz |
|---|---:|---:|---:|---:|
| Down | 5 -> 0 | 5 -> 0 | 0 -> 0 | 0 -> 0 |
| Up | 1 -> 0 | 1 -> 0 | 1 -> 0 | 1 -> 0 |
| Diagonal turn | 26 -> 4 | 33 -> 12 | 52 -> 16 | 66 -> 29 |

Reject the wider setting. Both radii failed sustained support on the
90 degree turn. World / owner peak displacement from the start of the
turn rose from 34.72 / 27.36 to 59.36 / 58.74 cm at 60 Hz and from
50.07 / 49.51 to 59.77 / 58.72 cm at 120 Hz. This includes deliberate
repositioning and is not a measure of planted sliding alone. The 70 cm
repeats at 60 Hz did not match animation timing. Neither radius cleared
the slow descent. The production adapter keeps the reference span.

The 60 Hz reference run first failed at frame 3384, still in
`M_Neutral_Walk_Stop_F_Rfoot` at yaw 25 degrees. The left heel
cleared tread 3 by 18.14 cm. The right cleared tread 2 by 0.88 cm.
The turn clip `M_Neutral_Stand_Turn_090_R` began 35 samples later.
At frame 3480 the left heel still cleared tread 3 by 17.01 cm.
At both endpoints the shared stance shift was zero. Trace support
selection before pursuing changes to turn speed or retargeting.

### Same-input transfer

`150403_StairContact` (`pairFK`) fed five transient retarget copies from
the same driver at 60 Hz. Both leg settings read back on all 311 frames.
The Interpolated control matched the pre-contact world pelvis, knees,
ankles and balls within 0.0001 cm and 0.000001 rad. Re-skinning used the
same shoes. Counts are frames with a crossing. Motion is the largest
near-ground XY change in the diagonal run.

| FK mode | Up / 147 | Diagonal / 164 | Motion cm |
|---|---:|---:|---:|
| Interpolated | 1 | 26 | 1.72 |
| OneToOne | 1 | 26 | 1.72 |
| MatchScaledChain | 64 | 55 | 6.36 |
| MatchChain | 68 | 52 | 6.41 |
| CopyLocal | 17 | 22 | 9.30 |

At frame 1925 the left toe was already 13.31 cm below the tread on
the driver and 13.02 below on WorldBody. At 2226 the driver right toe
spanned 34.30 to 45.55 cm and cleared the lower tread by 3.72 cm.
All five target shoes extended across the 30 cm edge. Their minimum
gaps to the higher tread ranged from -11.75 to -10.27 cm. Retain the
existing leg profile. No global root shift can distinguish these cases.

### Landing contribution

`150521_AimTrial` (`aimPair`) used seven diagnostic repeats at 60 Hz,
165 frames each. Compare `M_Neutral_Jump_F_Land_Run_Light_Lfoot` at
0.6946 s with head weight 1. Raw head and pelvis heights above root
were 79.635 and 66.694 cm. Pelvis height was unchanged before grounding.

| Frame | Pitch degrees | Mesh-space additive 51 | Pre-ground head cm | Eye to world head cm |
|---|---:|---:|---:|---:|
| 3365 | 0 | 1 | 79.635 | 87.106 |
| 3590 | -79 | 1 | 67.942 | 95.877 |
| 2915 | -79 | 0 | 79.635 | 87.107 |

The low landing is in the source clip. The pitch layer added 11.693 cm
of head drop upstream of Foot Placement. Keep the look response. The
node indices belong to this graph only. Exclude the repeat with another
transition and the attempted node 4 override that still read 1. See
`Engine/Private/Animation/AnimNode_ApplyMeshSpaceAdditive.cpp` under
UE Runtime for alpha evaluation and the LOD early return. These
temporary trials establish attribution, not visual acceptance.

### Visual contact ownership

The previous [contact capability](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation)
provided a turn query while the matching world and owner writers were
bound. [Shared turning](#shared-turning) retired the query and its binding test. In `bindFail`, six stale or missing
binding cases supplied a query. All passed in `bindPass`. In
`filterRed`, both arm and stance reacted to a wall ignored by actor
or component. `filterGreen` passed after using UE's
`UPrimitiveComponent::InitSweepCollisionParams` for both paths and
the diagnostic knee sweeps. The restored blocker still affected both.
See `Engine/Private/Components/PrimitiveComponent.cpp` under UE Runtime.

The final Development editor build (`nativeFilterBuild.log`) passed.
The [standalone regressions](../../../docs/testing/character_parity.md#standalone-captures)
ran with both binding and query changes. Distances are minimum front
clearances in cm while the wall was present.

| Run | Samples | Near plane | World skin | Owner skin | Unresolved / poses per role |
|---|---:|---:|---:|---:|---:|
| ViewContact `151826_648` | 362 | 6.634 | 6.639 | 9.300 | 0 / 369 |
| BlockedStandHitch `152202_936` | 219 | 6.671 | 7.034 | 9.256 | 0 / 226 |

The second capture includes the 328 ms blocked stand under the lintel.
These checks do not exclude an intermittent failure. See the [City17
counterexample](../../02_backlog/animation/20261223-1211_gameplay_resolve_animated_body_contact_at_railings.md#scene-knee-targets)
for the remaining distinction between camera and physical clearance.

All nine exact `reuseFinal-*.log` filters passed. The capability owns
TurnBinding, BlockerFilter, Outcomes, Step and DriverInputs. ClipMatrix
owns SplineContact and KneeReplay. The latter caught component-space
residuals on scaled rigs and now checks world cm at 0.75, 1 and 1.25
scale. The two rendered integration checks were `152444_Grounding`
(418 synchronized rows, two additive controls each, run loop on flat
ground and stairs) and clean `152520_CrouchTurn` (645 samples).

### Contact cost

Controlled ViewContact averages in microseconds per profiled pose. Each
pair is world / owner. The profiler measures game-thread visual contact.

| Run | Poses per role | Free | Contact | Peak arm sweeps | Peak stance sweeps |
|---|---:|---:|---:|---:|---:|
| Before `090024_218` | 347 | 101.8 / 42.0 | 163.0 / 62.1 | 8 / 4 | 22 / 8 |
| Before segment queries `101857_974` | 529 | 56.6 / 30.0 | 109.9 / 49.2 | 8 / 4 | 22 / 8 |
| Segment queries `113520_540` | 481 | 68.2 / 45.0 | 150.0 / 65.8 | 12 / 4 | 22 / 12 |
| Bounded `114923_280` | 235 | 153.3 / 72.6 | 287.9 / 102.3 | 12 / 4 | 22 / 12 |

Different pose mixes and readback pacing preclude a speedup claim.
The old sweep counts excluded overlaps and penetration retries. New reports
list both separately. The editor surface probe
runs outside the measured callbacks and can alter later frame timing.

The `123531_Grounding` trace and Timing Insights export are
`live.utrace` and `live_profile.csv` in the native-reuse scratch directory.
Mean / p95 in microseconds across that session, including warm-up, are shown below.

| CPU scope | Thread | Calls | Mean | p95 |
|---|---|---:|---:|---:|
| ProjectVisualWorldContact | Game | 944 | 59.55 | 79.8 |
| ProjectVisualOwnerArmContact | Game | 945 | 17.66 | 42.4 |
| ProjectVisualStanceFit | Game | 1257 | 17.68 | 26.8 |
| BlueprintThreadSafeUpdateAnimation | Worker | 944 | 170.40 | 209.3 |

Stance includes both roles and nests in world contact. Owner arm time
excludes stance. The worker scope covers Blueprint update only. These
numbers cannot rank solvers or isolate native IK evaluation.

ViewContact `121735_868` and `123152` passed. Between them,
`122557_134` failed seven world fits after a 328 ms frame in the
blocked stand. Both meshes crossed at the left ball by 7.753 cm
at 1133. The next clear frame was 1140. Preserve this intermittent
failure. The passing repeat reported 508 world and 270 owner overlaps
and no fallback penetration queries. The JSON now requires both counts.

ViewContact `133921_367` passed 484 samples after the stair fix.
Minimum camera clearance with the wall present was 6.639 cm and the
minimum measured skin gap was 5.468 cm. An earlier hitch trial
`133828_149` slept for 328 ms but recorded a 673 ms application interval
and a 400 ms world tick. Both bodies cleared that trial. Exclude it from
exact 328 ms evidence. The [controlled probe](../../../docs/testing/character_parity.md#descending-eye)
uses the standalone world's limits for one tick and a distinct test
and artifact name to avoid UE prefix matches. Final Development editor
build `preciseBuild.log` and `134632_930_BlockedStandHitch` passed.
Frame 1557 measured 328 ms game time and 307 ms application time.
Both bodies reported zero unresolved contacts across 443 profiled poses.
The 436 recorded samples had minimum wall camera and skin gaps of
6.637 and 5.894 cm. This reproduces the delay without reproducing
the original penetration.

[City17](../../02_backlog/animation/20261223-1211_gameplay_resolve_animated_body_contact_at_railings.md#weighted-replay)
`134119` had 748 profiled poses per body. The additional step checks
issued 1,543 component traces on WorldBody and 1,120 on LocalBody.
These are separate from 6,160 and 2,365 stance sweeps. Measure matched
captures before drawing a timing conclusion.

After [width and shape checks](../../02_backlog/animation/20261223-1211_gameplay_resolve_animated_body_contact_at_railings.md#shape-and-width-controls)
`141416` issued 1,687 and 1,149 support probes plus 6,425 and 2,829
stance sweeps over 742 paired poses. Combined stance queries rose from
14.96 to 16.29 per pair. Weighted free/contact callback means in
microseconds were 123.84/333.08 world and 67.47/179.86 owner.
The earlier means were 113.45/337.22 and 70.00/193.22. Counts exclude
arm sweeps, overlaps and penetration retries. Callback timing includes
other work. The pose mix differs. Profile matched free, stair, railing
and crowded workloads before accepting cost.

ViewContact `141604_900` passed 501 samples after the shape checks.
With the front wall present, minimum near-plane clearance was 6.636 cm.
World and owner skin cleared by 5.199 and 9.299 cm respectively.
Neither reported unresolved contacts over 508 profiled poses per role.
The Development editor build (`floorBuild.log`) and all six filters in
`supportUnits-*.log` passed, including Step, Floor, Adjustment, StairSurface,
default Grounding and clean `142050_CrouchTurn` (916 samples). The 22
Python controls passed. Replaying `130954_841` and `141656_183` passed
while `141211_941` still failed on missing sustained run playback.

### Shared turning

In `143556_StairContact` frame 3510 the copied ankle moved 6.21 cm
horizontally at unchanged height. The toe went from +4.50 cm on one
tread to -11.42 on the next. The owner added ten crossing frames.
Two repeats added seven and fourteen. A length or height test missed it.

Replay the same lower skin three ways. A is the published owner.
B removes its measured stance translation. C uses the same frame's
WorldBody. This isolates foot geometry. B is a reconstruction, not
a fresh upper body evaluation. The trial switches were removed.

| Fixture | A | B | C | Interpretation |
| --- | ---: | ---: | ---: | --- |
| `160128_StairContact` diagonal, 235 frames | 37 | 37 | 30 | No shift across 1,464 paired course samples. Rotation added crossings. |
| Same uphill, 260 frames | 30 | 30 | 31 | Removing rotation alone cannot fix shared shoes. |
| `155909_CrouchTurn` City17, 649 nearby pairs | 26 | 26 | 26 | 47 pairs shifted. 23 crossings in common, three unique to each lower pose. |

See `abcCity`, `sharedClean` and `lagClean` under
`tmp/character/native-reuse/`. With the old spine input and no local root,
`155635_CrouchTurn` preserved all 656 lower poses but failed 235 views
with shoulder lag reaching 179.15 degrees. Plain CopyPose was insufficient.
Bound the [shared simulation](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#motionmatching-adapter-flow)
and use the residual shoulder angle on the existing two spine nodes.
The trial `160538_CrouchTurn` passed 968 samples. The production build
`161438_CrouchTurn` passed 919 samples across 19 phases with minimum
opening clearance 8.59 cm and no owner stance queries. See
[pose parity](../../../docs/testing/character_parity.md#crouch-and-turn-matrix).

The [split stop](../../../docs/testing/character_parity.md#jump-and-stair-comparison)
now precedes yaw. In `160654_StairContact` frame 3156, the left heel was
12.09 cm above the tread with zero curve speed before turning. Both
bodies had 99 diagonal riser frames. Pivoting heels cannot explain that
failure. Keep the independent triangle and sole checks.

Production run `162109_StairContact` captured 2,026 rows in
`Saved/Validation/ClipMatrix/20261223_162109_StairContact/selection.jsonl`.
All exported pelvis, ankle and ball transforms matched exactly between
shared and owner. Each shoe region had the same tread and crossing flag.
Both bodies cleared the two ordinary descents. The matched descent
penetrated by 2.41 cm. Uphill had two riser frames and 1.65 cm worst
penetration. Diagonal had 138 and 13.86 cm respectively. At stationary
frame 3405 the driver left heel was 11.15 cm above tread 3, the retargeted
heel 12.53 cm above it. The same driver already had low curve speed.
Keep shared contact open. See [the rail result](../../02_backlog/animation/20261223-1211_gameplay_resolve_animated_body_contact_at_railings.md#shared-turn-result)
for the lateral case.

Wall `161809_493` and blocked stand `161900_216` passed 478 and 454
samples. Minimum near clearances were 6.639 and 6.638 cm. Minimum
world / owner skin gaps were 5.253 / 9.287 and 4.926 / 9.287 cm.
No unresolved callbacks or owner stance queries. The measured hitch was
328 ms. Free-space arm directions `161950_220` passed with nonzero
yaw frames included.

On the same City17 course the earlier `boundCity` profile counted
2,837 owner stance sweeps and 1,373 support queries in 763 callbacks.
`ownedCity` counted zero in 768 callbacks. Shared stance sweeps rose
from 6,616 to 7,564. Different contact mixes preclude a timing claim.

### Contact geometry and native grounding

[ContactGeometry](../../../docs/testing/character_parity.md#jump-and-stair-comparison)
passed for both generated definitions (`geometry2/tests.log`). UE's
`FMeshUtilitiesEngine::CalcBoneVertInfos` grouped dominant LOD 0 weights.
Counting only joints missed GrandPa's helper weights. Include each
segment's descendants up to the next joint. Left side, cm in reference pose.

| Mesh | Ankle to ball | Rear | Front | Width | Thigh radius | Calf radius |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Shared driver | 15.152 | 5.749 | 20.594 | 12.056 | 8.914 | 9.055 |
| Hero | 16.105 | 6.737 | 21.461 | 12.403 | 11.342 | 10.343 |
| GrandPa | 15.685 | 5.719 | 21.469 | 10.625 | 12.701 | 7.943 |

The world mesh has no Physics Asset on Hero and uses PHYS_GrandPa on
GrandPa. Both lack `ik_foot_root` and both `ik_foot_*` goals. The driver
has all three. UE 5.9 AnimationWarpingRuntime
`AnimNode_FootPlacement.cpp::IsValidToEvaluate` requires valid hip,
FK, IK, ball and pelvis references. Moving the installed chain to these
targets unchanged cannot work. The [native target trial](#stair-support-and-native-target-trial)
used separate IK Rig goals with the driver placement disabled. Keep one
grounding pass. No target-side timing claim. The editor utility requires CPU-readable render buffers. Do not
put it in a runtime tick or turn the front extent into a larger sphere.
The [width control](#footprint-control-across-frame-rates) already showed
the tradeoff. A generated collision representation still needs validation
against animated clothing and changed footwear before replacing runtime
proxies.

### Shared pose regression results

`sharedUnits2` passed eleven exact filters including TargetRecovery,
ShoulderClearance, DriverInputs, BlockerFilter, Step, Outcomes,
AngleClamp, StairSurface, KneeReplay, SplineContact and Grounding.
In `162826_Grounding`, all 1,075 selections matched evaluation frames.
Looping run playback covered all eight treads. The peak running landing
separation was 83.413 cm at frame 5793 with the light right-foot landing
clip. This remains a [landing review](#landing-contribution) item.

BodyPresentation `163035_932` passed 483 samples and 16 images.
OwnerFraming `162919_225` rejected a visible shirt on the moving turn.
The original color check found 103 of 4,080 lower samples. Counting
lit fabric recovered another 543 in that same frame. The 5% requirement
is unchanged. OwnerGarment passed the [color controls](../../../docs/testing/character_parity.md#matrix-evidence).
Repeat `163319_810` passed 13 phases and 3,369 view measurements.
It found 671 lower garment samples during the turn and zero with
LocalBody hidden.

`162436_TwoClients` passed reciprocal IDs, remote contact and head height
changes of 51.15 and 50.93 cm. `162532_Reflection` passed the two removal
controls. Both use a single editor process. The Development Editor and
Win64 Shipping game targets built. The Shipping build does not verify a
cook, independent clients or a packaged image.

### Stair support and native target trial

The capsule had stopped during a recovery step. In the 23 Dec runs
`162109_StairContact` and `160654_StairContact` the right foot sped up
again inside the old hold. Use the [settled hold](../../../docs/testing/character_parity.md#jump-and-stair-comparison)
and score collisions on the entire course. The unit test covers a
non-looping stop, a swing, a missing signal and the ready pose.

24 Dec, Hero, fixed 60 Hz. `073415_StairContact` recorded the UE 5.9
`FindPlantTraceImpact` foreground lines before draw and the control
inputs after draw. All 1,000 frame IDs matched. On the diagonal, the
higher tread ends at 30 cm along the fixture (world X = 60 cm).

| Frame | Right sweep start X | Hit X / Z | IK height change | Rendered heel rear along | Heel gap |
|---|---:|---:|---:|---:|---:|
| 1271 | 76.14 | 76.14 / 95.81 | -0.15 | 33.92 | 7.16 |
| 1272 | 74.55 | 60.00 / 111.81 | +15.85 | 32.92 | 23.64 |
| 1313 | 68.57 | 60.00 / 111.81 | +15.85 | 24.65 | 3.67 |

The sphere caught the upper edge before the shoe reached it. At idle
the shoe straddled it. Shrinking the sphere alone would ignore the
later overlap. The corrected hold lasted 1.167 s, with no speed release,
then 90 degrees of yaw over 1.600 s of observation. Support already
failed on the first idle sample. The recovery step had obscured a real
support error. Both published skins agreed on tread and crossing
classification across all five courses.

Tested [Epic's solver order](https://dev.epicgames.com/documentation/en-us/unreal-engine/ik-rig-solvers-in-unreal-engine)
on a copy of the pre-contact Hero retarget. Body Mover at the pelvis
followed by Limb IK on each thigh-to-foot chain used the existing FK
feet as effectors. This bypasses the need for the mannequin's IK bones.
The driver graph read back `a.AnimNode.FootPlacement.Enable=false`.
Both IK foot transforms were unchanged across that node on all 1,000
frames per trial.
The diagnostic target was re-skinned and checked against the same
finite treads using indexed shoe triangles. It was never applied to a
live body.

- `073903_StairContact` used vertical line traces through the rear and
  front of each shoe, derived from dominant LOD 0 ankle and ball weights.
- `074155_StairContact` swept both oriented bone-group boxes instead.
  Both used the movement step height for trace range, the highest
  walkable vertical correction per ankle and no lowering during swing.
  The two trials matched each other on all 1,000 incoming samples.

Compare only equal course samples with identical speed, sequence, time
and recorded `pre_*` transforms. Each cell gives crossing frames / worst
signed gap in cm. The matched subset is diagnostic. Full runs still
decide acceptance.

| Course | Matched / total | Driver grounding on WorldBody | Target lines | Target boxes |
|---|---:|---:|---:|---:|
| Fast down 70 | 67 / 125 | 0 / +0.68 | 7 / -8.76 | 1 / -15.05 |
| Down 30 | 147 / 147 | 2 / -0.36 | 69 / -10.36 | 6 / -3.11 |
| Up 30 | 147 / 147 | 1 / -1.46 | 13 / -15.23 | 0 / -1.16 |
| Diagonal before idle | 140 / 308 | 0 / +0.31 | 59 / -14.48 | 1 / -0.36 |
| Slower down 70 | 245 / 273 | 0 / -2.37 | 55 / -12.85 | 2 / -5.37 |

On the two 30 cm traversals the line-trace ankles reached the goals
within 0.011 cm. At descent frames 905 (line) and 906 (box) the same
left toe vertex lay at 209.85 cm on a tread ending at 210. The requested
lift changed from 0 to 7.25 cm. Both goals were reached and the gaps
were -10.36 and -3.11 cm. Check coverage before changing the solver.

The diagonal idle had a separate reach problem. At frame 1315 the boxes
requested -16.70 and +14.57 cm. The left ankle missed by 10.54 cm and
the heel floated by 10.35 cm. Idle playback differed by 0.8 s from
the driver control. Do not compare the control's 58 turn crossings
directly to the trials' zero. Both trials failed split support.

Keep one driver pass. The trials, debug capture, timing overrides and
extra dependencies were removed. The next candidate needs to account
for shoe edges and reachable split support together. A more expensive
solver given the same point targets cannot fix their missing coverage.

The uninstrumented editor build and `ProjectIntegrationTests.Unit.ClipMatrix.StairSurface`
passed. `074509_StairContact` failed at normal cadence (1,979 samples,
8.31 ms median). World and owner agreed on all tread and crossing flags.
Fast 70 and normal 30 cm descents cleared. The 30 cm ascent crossed
once (-11.58 cm). The slower 70 cm descent reached -2.39 cm. The
diagonal hold began at frame 3435 on the first idle loop after the
stop. Both feet stayed below threshold for all 141 hold samples,
but the right heel started 3.72 cm high. All 124 diagonal crossings
occurred during the turn (-13.97 cm worst). Keep stair acceptance open.

### Rendered shoe clearance

The [shared shoe fit](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#shoe-clearance)
keeps the existing driver placement. The correction runs on the target
skin after transfer, before CopyPose. Compare `arms` (before shoes) to
`world` and `owner` on identical frames with the independent skin test.

24 Dec negative controls are in `Saved/Validation/ClipMatrix`.

- `080620_StairContact` cleared 135 diagonal crossings but pitched
  boxes left the uphill toe 1.02 cm inside a tread. Horizontal box
  bases cleared all 31 uphill crossings in `081101_StairContact`.
  Releasing at one ankle-to-ball length caused a 16.86 cm jump.
- `081627_StairContact` held the ball but left the other shoe 21.41 cm
  high after yaw. The regression now requires both feet back on
  support at the end. `082319_StairContact` still failed this check
  when a moving foot caught the edge of its box too early.
- In `081952_StairContact` frame 1563 the horizontal calf sweep started
  inside the current tread at Z 127.806 with an upward normal. Start
  above the confirmed horizontal floor. Preserve initial overlap
  rejection elsewhere.
- Before the knee guard, `082751` and `082938` cleared 64 and 104
  incoming stair crossings. Clean `083742_CrouchTurn` still failed
  at frame 1214. Driver knee rise was +5.92 cm, world -1.19 cm.
  City17 `083343_CrouchTurn` had six leg errors and rail intersections.
  In a temporary trace on City17 `083949`, the spline hit at frame
  1287 requested 33.76 cm of lift. The incoming knee was 26.89 cm
  above the ankle and ended 7.44 cm below it. On `084210_StairContact`
  all 11 uphill candidate lifts that exceeded the remaining shin
  height had clear incoming vertices and no riser crossing.
- Rejecting the entire lift failed the normal cadence uphill trial
  `084441_StairContact` at frame 2865. The left toe was 1.16 cm inside
  the lower tread on both bodies. Keep a limited toe correction during
  swing when the knee still has room.
- Limiting lift alone passed `085403` at 60 Hz. In the normal
  `085118` uphill run it still crossed on 36 frames. At frame 2546
  the toe began at 89.11 cm against a 90 cm edge. Moving 0.89 cm
  horizontally clears the leading vertex, while vertical clearance
  requires 16.41 cm. Use the actual UE box separation for the swing.
  The [shoe test](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/Tests/VisualContactProfileTest.cpp)
  requires full horizontal exit from a shallow overlap.
- In `090119` the side exit cleared four of five incoming uphill
  crossings. Frame 2755 still cut a triangle through the riser despite
  a +0.023 cm minimum vertex gap. The toe extended 0.29 cm across
  the edge. For a shallow top corner with no room to lift, request
  horizontal separation by extending the penetration query in Z.
  Keep the original shoe boxes for finding the floor.

The final build used the same map, generated Hero and 960x540 game
viewport. For fixed cadence add `-UseFixedTimeStep -FPS=60` to the
[standalone test](../../../docs/testing/character_parity.md#jump-and-stair-comparison).
The [release check](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#shoe-clearance)
uses anchor proximity. These captures do not establish ball speed at replant.
A swing is allowed to leave support. Every frame still checks penetration.

| Run | Samples | Incoming crossings | Published crossings per body | Worst incoming / final gap cm | End contact L / R cm |
|---|---:|---:|---:|---:|---:|
| `091347_StairContact` 60 Hz | 1,004 | 64 | 0 | -13.92 / +0.28 | 0.29 / 0.52 |
| `091120_StairContact` normal (8.30 ms median) | 1,852 | 120 | 0 | -13.98 / +0.25 | 1.32 / 0.58 |

Both passed all five courses. All 2,856 world and owner samples agreed
on treads and crossings. No whole-body shifts or rejected stance fits.
Recorded thigh and calf lengths matched the incoming pose to CSV precision.
The maximum uphill ankle retreat was 1.72 cm at 60 Hz and 5.32 cm at
normal cadence. Both 90 degree turns had zero reported planted ball drift.
The stationary pivot held one ankle up to 36.75 cm from its incoming
position. During release the left ball moved up to 8.28 cm per frame at
60 Hz and 6.06 cm at normal cadence. Inspect motion quality separately
from geometric clearance.

The editor build, eight focused contact tests and 22 capture validator
tests passed. Clean `091536_CrouchTurn` passed 19 phases with 872
samples and no view or leg errors. `091615_818_ViewContact` passed
435 samples and six captures. Minimum active wall clearances were
6.64 cm for the camera and near plane, 4.80 cm for WorldBody and
3.72 cm for LocalBody.

[City17 091813](../../02_backlog/animation/20261223-1211_gameplay_resolve_animated_body_contact_at_railings.md#after-shoe-clearance)
failed rail contact and three leg comparisons. Keep those checks open.
Separate footwear, matched cost and cooked buffers remain unverified.

## Verified work

- [x] Publish one snapshot before immediate or deferred consumption and verify moving playback in both schedules.
- [x] Exercise interrupted crouching, a blocked stand at a measured 328 ms game tick and recovery.
- [x] Isolate lateral stance interference and remove shared obstacle shifts from the five open courses.
- [x] Compare the [native footprint and FK modes](#native-footprint-and-leg-transfer) against the installed controls. Keep the driver change as a development improvement.
- [x] Compare five FK modes on [identical inputs](#same-input-transfer) and isolate the [landing contribution](#landing-contribution).
- [x] Remove owner stance and turn work. Verify [lower pose parity](#shared-turning) and independent owner framing.
- [x] Measure both target skins and check the installed grounding chain's [required goals](#contact-geometry-and-native-grounding).
- [x] Compare [native target grounding](#stair-support-and-native-target-trial) against the driver on matched inputs. Reject both tested goal policies.
- [x] Clear the five Hero fixtures and require a sustained split stop and final support on both [published bodies](#rendered-shoe-clearance).
- [x] Test [scene knee targets](../../02_backlog/animation/20261223-1211_gameplay_resolve_animated_body_contact_at_railings.md#scene-knee-targets) against every nearby rail.

Keep the sample assets unchanged during rollback. Restore removed contracts
and their dependency declarations together only if a real consumer is found.
Keep the negative controls and rerun the affected character paths after a fix.
