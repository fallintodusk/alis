# Resolve animated body contact at railings

**BACKLOG - contact unresolved** | Animation | [ProjectSkeletalCapabilities](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation)

## Contents

[Goal](#goal) | [Authority](#authority-register) | [Evidence](#verified-evidence) | [UE reuse](#ue-59-reuse-audit) | [Owners](#current-architecture-and-source-of-truth) | [Diagnosis](#problem-and-root-cause) | [Decision](#decision) | [Tasks](#implementation-tasks) | [Verification](#test-first-and-verification-plan) | [Completion](#completion-criteria)

## Resume here

Start with the [post-fit City17 failures](#after-shoe-clearance).
Capture the pose immediately before and after shoe fitting on the
same frame. Separate missed rail contacts from rejected fits and
driver-to-world leg differences before choosing a correction.
Use the [implementation tasks](#implementation-tasks) and keep the
[completion criteria](#completion-criteria) unchanged.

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
- **D5** Maximize reuse of existing engine and project capabilities. Prefer a solution without custom code, keep only a small policy layer if needed and remove redundant implementation where reuse permits. Reason - simplify the existing implementation. 2026-12-23.

### Operator gates

The operator authorized the native reuse changes. Contact acceptance stays open until the controlled fixture and the live railing both pass.

### Working assumptions

- **A1 [ACTIVE]** Use Recover and LowSettle as stationary controls for the moving failures.
- **A2 [ACTIVE]** Use City17 as the reproduction map. Confirm whether collision, the sampled envelope or the animated surface fails before selecting an owner for the fix.
- **A3 [ACTIVE]** Compare native options only for the first demonstrated failure. No specific solver is selected.

## Non-goals

No change to camera placement, player collision, targeting, replication or
movement rules. No map-specific offsets or blanket collision exclusions.
Landing posture, door targeting and release comfort remain separate reviews.

## Verified evidence

### Shared turn result

On City17 `161619_CrouchTurn` both roles passed the view and lower
pose checks across all 754 samples. Among 579 nearby samples, each
published body crossed 143 rail pairs in eight phases. At LowMove 1097
both crossed spline 21 at the left thigh, 42 segments with a maximum
measured distance of 0.690 cm outside simple collision. The shared fit
reported 153 unresolved callbacks. One crossed pair had no shared
rejection. The owner arm callback rejected none. Its 143 missed pairs
include the inherited leg failures. They are not 143 additional failures
caused by the arm pass. See `tmp/character/native-reuse/ownedCity/tests.log`.

The same-input native Two Bone replay found 89 target frames, 70 blocked
starts and 21 crossing pairs without a goal per role. It cleared 111 of
143 pairs and introduced none here. Ankle and segment errors rounded to
zero while heel skin moved up to 2.119 cm. Preserve [the other trials](#scene-knee-targets)
and require all nearby triangles, shoe contact and temporal stability
before promotion. The [shared turn](../../01_done/animation/20261223-1253_gameplay_reuse_native_character_animation.md#shared-turning)
removed duplicate stance work. Earlier measurements below include that work.


The [closed camera record](../../01_done/animation/20260921-1208_gameplay_investigate_first_person_camera_and_animation.md#validation-review-and-development-decision)
contains the source digest, binary hashes, capture IDs and control results.
Its [packaged evidence](../../01_done/animation/20260921-1208_gameplay_investigate_first_person_camera_and_animation.md#previous-packaged-evidence-after-the-railing-correction)
predates the validation patch. It establishes standing and crouched peer
presentation and two Shipping views. It does not cover this railing.

### Animated surface evidence

The [current test](../../../docs/testing/character_parity.md#crouch-and-turn-matrix)
checks both bodies regardless of the runtime result. The bounded baseline
`20261223_115206` failed nine of 19 phases. All 719 camera samples cleared.
The 553 nearby samples per body included five world and three owner
frame/rail pairs with crossings despite no corresponding rejection.
WorldBody crossed in six phases and LocalBody in seven. Both roles
crossed at LowMove 852 around the right calf and knee on spline 22.
The first reported Recover crossings were WorldBody 1071 and LocalBody
1074 on spline 19. Inspect these before tuning a rig. They separate a
missed envelope from an explicitly rejected displacement.

| Role | Unsafe shift | Disjoint footprints | Out of passes | Query cap | Peak stance sweeps |
|---|---:|---:|---:|---:|---:|
| WorldBody | 127 | 5 | 12 | 0 | 33 |
| LocalBody | 66 | 8 | 0 | 23 | 12 |

Use `tmp/character/native-reuse/rail9/tests.log` and the run's CSV.
Add `Log LogProjectSkeletalCapabilities Verbose` after the module load
in `-PreExecCmds` to collect `Stance rejected` with frame, mesh, proposed
shift and reason. Median unsafe world shift was 23.14 cm. Keep the chest
and footprint limits. The next controlled comparison needs a reachable
leg target that preserves foot height and camera clearance. The shared
and owner poses cannot both be declared clear from a single proxy.

#### After shoe clearance

City17 `20261224_091813_CrouchTurn` failed after the
[shared shoe fit](../../01_done/animation/20261223-1253_gameplay_reuse_native_character_animation.md#rendered-shoe-clearance).
All 716 views cleared. Of 574 nearby samples per body, the triangle
replay found 103 crossing pairs across seven phases per body. WorldBody
missed 16 pairs and LocalBody missed 103. World stance and owner arm
rejections are independent. Compare the accepted WorldBody poses at
LowMove 1175 (left thigh, 0.652 cm outside simple collision) and
MoveTurn 1265 (left knee, 0.000 cm outside) on spline 21.

The 1,432 leg samples had no knee reversals. Driver to world knee
rise differences exceeded 9 cm on LowMove 1178 (left 10.00 cm, right
9.85 cm) and LowLevel 1453 (right 10.81 cm). World and owner positions
matched at the root, pelvis, thighs, calves and feet to CSV precision.
The turn CSV lacks the pose before shoe fitting. Isolate that stage
before attributing these differences to retargeting or contact.

#### Same-pose native replay

The floor-plane change preserved the nine failing phases in `121934`
despite 736 clear camera samples. In `123309`, all 860 views cleared.
Of 620 nearby samples, the surface probe found five missed frame/rail
pairs per body. WorldBody crossed in eight phases and LocalBody in seven.
Nine phases failed the combined checks. Inspect `rail11/tests.log` under
`tmp/character/native-reuse/`. The solver comparison runs after capture.

The older CSV omits the skin matrices, so it cannot reproduce 852 and
1071/1074 exactly. The [native replay](../../../docs/testing/character_parity.md#crouch-and-turn-matrix)
uses the first new LowMove and Recover crossings. Each candidate gets
the same input pose and inward point. Two Bone treats the point as
a knee pole and keeps the ankle fixed. PBIK treats the point as a knee
position goal competing with two weighted foot goals. The comparison
below applies only to these configurations. PBIK uses the UE default 20 iterations
with stretching disabled. The two numbers in each cell are nearby rail
components still in contact and maximum foot drift in cm.

| Frame and mesh | Two Bone IK | PBIK pinned | PBIK pre-pull |
|---|---:|---:|---:|
| LowMove 1356, both | 0 / 0 | 0 / 9.684 | 0 / 10.009 |
| Recover 1615, world | 2 / 0 | 1 / 8.309 | 0 / 14.311 |
| Recover 1615, owner | 2 / 0 | 0 / 8.756 | 0 / 14.054 |

Segment errors rounded to 0.0000 cm. Pre-pull moved the pelvis 12.570
and 11.977 cm at Recover. Two Bone IK warrants a controlled knee trial.
A trapped boot needs a different foot target or a step. Keep the replay
out of gameplay. It uses intersecting skin as an oracle, moves descendants
rigidly and lacks authored joint limits, hand targets and temporal balance.
It cannot estimate the cost of obtaining those goals in production.
The next input comparison needs actual scene queries and a calibrated
native body or authored proxy against the same indexed skin.

#### Scene knee targets

The [scene replay](../../../docs/testing/character_parity.md#crouch-and-turn-matrix)
applies UE Two Bone IK to copies of already published poses. Unlike the
intersection centroid, a sphere sweep supplies a pole before the outcome
is known. Recheck the recomputed skin against all nearby rails, including
pairs that started clear. Counts refer to frame/rail pairs. The three
runs have different timing. Compare each candidate to its own input.

| Run / role | Nearby frames | Frames with pole | Crossings | Without pole | Cleared | Introduced | Peak heel motion cm |
|---|---:|---:|---:|---:|---:|---:|---:|
| 145834 world | 425 | 103 | 198 | 16 | 39 | 0 | 1.813 |
| 145834 owner | 425 | 81 | 152 | 13 | 0 | 0 | 1.934 |
| 151202 world | 511 | 97 | 115 | 21 | 85 | 0 | 1.442 |
| 151202 owner | 511 | 60 | 105 | 30 | 20 | 3 | 1.123 |
| 152025 world | 540 | 108 | 65 | 5 | 55 | 0 | 1.259 |
| 152025 owner | 540 | 66 | 69 | 5 | 9 | 0 | 1.253 |

Read `legCity/tests.log`, `sceneFinal/tests.log` and `nativeCity/tests.log`
under `tmp/character/native-reuse/`. Respectively 23, 37 and 13 sweeps per role
started blocked and produced no pole. Ankle drift and length residual
rounded to 0.0000 cm. Toe motion rounded to 0.000 cm. Camera checks
passed on all 645, 699 and 706 samples. All three failed physical acceptance.
The last run used the capsule's full sweep settings. At frame 1046
the right thigh and pelvis intersected component 21 on WorldBody.
None of the four centroid trials cleared every nearby rail. At 1134
the physical check found a world knee crossing despite a resolved fit.
Keep this target policy out of gameplay. A fixed ankle cannot withdraw
a shoe already intersecting the rail, and even a pinned ankle permits
heel skin motion. This does not exclude other goals or other UE solvers.

#### Weighted replay

City17 `132822_CrouchTurn` in `tmp/character/native-reuse/supportCity/tests.log`
replayed the first measured crossings in LowMove and Recover. Keep the two
original PBIK configurations for comparison. Guided pins the root, keeps
full foot strength, uses a quarter-strength knee effector without chain
pull and takes the relative knee rotation delta from Two Bone as the
preferred angle. The strength is an experiment, not a character setting.
`kneeError` measures distance to the original pole point.
`reachableError` measures distance to the knee produced by Two Bone at
the original ankle. A pole constrains direction, so a pole residual is
not itself a failed solve.

| Frame and mesh | Remaining rails, Two Bone / Guided | Ankle drift cm | Maximum heel drift cm | Guided reachable error cm |
|---|---:|---:|---:|---:|
| LowMove 1263, both | 1 / 1 | 0 / 7.886 | 0.497 / 8.128 | 3.544 |
| Recover 1479, world | 2 / 1 | 0 / 2.566 | 1.255 / 3.304 | 10.866 |
| Recover 1479, owner | 1 / 1 | 0 / 2.516 | 1.229 / 3.238 | 10.623 |

Ankle rotations rounded to zero. Toe drift matched ankle drift in these
two trials. Even a fixed ankle permits motion at blended heel vertices.
No trial justifies a gameplay solver. The next comparison needs consecutive
poses from approach through recovery and targets from scene queries.

Final stair-support build `134119_CrouchTurn` in
`tmp/character/native-reuse/finalCity/tests.log` had 734 clear view
samples. Of 534 nearby frames, both roles had crossings in seven phases.
Three world and four owner frame/rail pairs crossed despite a resolved
fit. Two Bone cleared both LowMove poses (1109) and the world recovery
(1335), but the owner recovery (1333) still intersected. Guided also
left that crossing. Its LowMove ankle displacement was 10.267 cm.
The first crossing can differ by role. Compare candidates on the same
role and frame and retain the other failed inputs above.

#### Prior controls

Run `112856`
(`rail1/tests.log` in the native-reuse logs) captured 870 samples, 639
near the fixture. The original implementation missed 9 world and 12 owner
frame/rail pairs with crossings despite reporting no rejection. WorldBody
crossed in seven phases and LocalBody in eight. LowMove 1381 included
left thigh intersections on both. LowLook 1418 included only owner fingers
in the first reported contact. MoveTurn 1493 included both left calves.
Both visual meshes reported no Physics Asset. The live railings blocked
Pawn and supplied one simple shape with separate complex geometry and
86 render triangles per component. This does not establish that the shapes
match. A positive `outsideSimpleCm` proves a sampled intersection midpoint
lies outside simple collision. Zero is inconclusive.

With native segment sweeps and initial overlap resolution, `113838`
(`rail7/tests.log`) had 721 valid camera samples, 517 near the rail and
nine failed combined phases. WorldBody missed one pair and LocalBody
three. LowMove 1237 measured crossing midpoints 0.678 and 0.651 cm
outside simple collision on spline 21. Several calf crossings on other
splines reported zero distance. This establishes a shape discrepancy
for one contact only. The owner reached 18 stance queries, exceeding
the 12-query contract. The clean control `114153` passed 19 phases.
ViewContact `113520_540` passed all 474 wall samples.

The detailed stance collision trial `114553` (`rail8/tests.log`) had
752 valid camera samples and nine failed phases. It missed four world
and 22 owner pairs. WorldBody rejected 213 poses, including 188 without
confirmation and 25 unsafe shifts. The owner rejected 183, including
164 at the query cap. At frame 1233 the world fit proposed a shift of
more than 11 m and discarded it. These runs differ in timing and
trajectory. They do not prove a relative performance or accuracy ratio.
They rule out enabling detailed collision as a complete fix. Retain the
capsule's simple query policy and reject a disjoint footprint before
any follow-up sweep.

`geocontrol/tests.log` covers mirrored and scaled triangles, containment
in both directions and unavailable data. The earlier rejection-only
diagnostic below established the original defect but cannot prove clearance.

City17 `20261223_102518` passed 717 view samples and failed nine of 19
combined phases. The clean control `101819` passed all 19 with 1,041 samples.
The earlier City17 pass through this route, `101703`, had six failing phases
and 735 valid views. Timing and sample counts change across runs. Compare
individual poses before attributing a change in totals to the animation.

Match `Contact rejection`, `SplineContact` and `TurnContact` in
`tmp/character/native-reuse/cityBones/tests.log` to the same run's CSV.
The earlier editor probe used the capsule's collision filters for
candidate splines. It compared
the published indexed skin to deformed LOD 0 triangles with GeometryCore.
Both bodies were at LOD 0. The table counts intersection segments with
`SM_Rail_Steel_Green`. Road hits are excluded from the table. The bone
labels summarize the strongest influence at each crossed face's vertices.

| Phase | Frame / source revision | Spline suffix | WorldBody | LocalBody |
|---|---|---|---|---|
| LowMove | 1235 / 284 | 21 | 146, left calf | 73, left calf |
| DropTurn | 1394 / 445 | 19 | 182, right fingers | 0 |
| LowSettle | 1396 / 447 | 19 | 81, right knee and calf | 150, right fingers |
| Recover | 1453 / 505 | 19 | 83, right knee and calf | 0 |

LowSettle recorded 57 unresolved world results and zero unresolved owner
results. At 1396 the owner fingers still intersected the rail. A successful
proxy fit cannot certify clear skin. Prioritize this stationary pose and
include fingers and the full lower leg in any replacement comparison.
One ankle target cannot account for both crossings.

The probe samples the first shared rejection and first turned stance
rejection per phase. It does not measure continuous clearance, signed
depth, containment or the exact rendered surface. LowLook 1271 had no
matching spline in the queried bounds and remains unknown. Some rejections
had zero rail segments. Keep the existing gates and separate the diagnostic
from the [remaining controls](#red-evidence).

### Prior comparison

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

The [earlier wall and railing controls](../../01_done/animation/20260921-1208_gameplay_investigate_first_person_camera_and_animation.md#live-motion-extreme-lenses-and-wall-surfaces)
show why skin measurements matter. In 071416_405 the joint checks missed
21.28 cm of shoe penetration and 7.43 cm of finger penetration. Reuse
this case to check that the surface probe can detect a real failure.

### Stationary controls

Recomputed from the two final CSVs. For each phase take the median XY
distance between the left and right foot joints in each sample. Both
phases recorded zero planar speed. Pairs below are WorldBody / LocalBody.
Peak time is the largest reported contact cost per role in microseconds.
The owner measurement includes the turn fit before pose publication.

| Map and phase | Rows | Foot spacing in cm | Peak stance sweeps | Peak time |
|---|---:|---:|---:|---:|
| City17 LowSettle | 47 | 49.5 / 49.5 | 22 / 8 | 512.2 / 351.2 |
| Clean LowSettle | 74 | 52.0 / 52.0 | 0 / 0 | 78.0 / 57.6 |
| City17 Recover | 39 | 55.2 / 55.2 | 27 / 8 | 360.0 / 219.5 |
| Clean Recover | 52 | 57.3 / 57.3 | 0 / 0 | 88.9 / 77.7 |

The failing runs had narrower median stances. Spacing alone misses absolute
foot position and orientation relative to the rail. The runs have different
sample counts and animation timing. Use the same input pose for comparisons.
These timings identify where to profile. They do not predict solver cost.

### Shape and width controls

`141416_CrouchTurn` in `tmp/character/native-reuse/newCity/tests.log`
followed the [leg support change](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation).
All 727 recorded views passed in 19 phases. Both bodies crossed visible
rail geometry in five phases. Of 742 profiled poses each, WorldBody
reported 151 unresolved and LocalBody 77. The previous free-running
comparison reported 107 and 101 out of 748. WorldBody rejected all
55 LowSettle and 43 Recover poses this time. The old 57-pose LowSettle
failure also predates this classifier. Changing the support test alone
does not establish the cause.

Keep frame 1040 as a missed-contact control. Both roles accepted
LowMove but the left thigh crossed spline 21 outside simple collision
by up to 0.694 cm. In contrast the right knee and calf intersected
spline 19 at 1201 on a rejected WorldBody pose. Use consecutive scene
targets around both cases for the [native replay](#same-pose-native-replay).
Distinguish a missing target from an infeasible correction.

After the [native footprint change](../../01_done/animation/20261223-1253_gameplay_reuse_native_character_animation.md#native-footprint-and-leg-transfer),
`144125_CrouchTurn` (`boundCity`) passed all 748 views across 19 phases.
Both bodies crossed the rail in six phases. Unresolved counts were
106 world / 121 owner over 763 profiled poses each. This free-running
comparison changed the pose mix. It cannot isolate the footprint's effect
on rails. Owner failures increased. Keep both runs as controls.

- LowMove again missed the left thigh at spline 21 on accepted poses at 1310 world and 1312 owner. The surface extended 0.531 / 0.534 cm beyond simple collision at those intersections.
- At MoveTurn 1402 both accepted poses crossed spline 21 around the left calf and knee. Check actual skin even where simple collision covers the crossing.
- No knee reversals or excess rise differences in 1,496 leg samples under the [retarget checks](#retarget-controls). The 121 owner rejections matched the per-phase `badLeg` counts. That counter includes invalid stance.

### Retarget controls

Rechecked the [earlier crouch trials](../../01_done/animation/20260921-1208_gameplay_investigate_first_person_camera_and_animation.md#crouch-and-turn-follow-up)
against `20261222_<id>_CrouchTurn.csv`. Apply the [leg checks](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonPlayInEditor.cpp#L273-L281)
to each side of each recorded frame. Rise is knee Z minus ankle Z in cm.
Count a reversal when driver rise exceeds 5 and world rise is at most
zero. Count absolute rise differences over 9 separately. Counts can overlap.

| Run and historical configuration | Leg samples | Reversals | Excess rise differences |
|---|---:|---:|---:|
| 104212 original | 1284 | 219 | 795 |
| 104425 ankle endpoints alone | 954 | 206 | 800 |
| 104935 extra solve disabled alone | 994 | 0 | 13 |
| 104750 both corrections | 1058 | 0 | 0 |

Keep Hero's FK transfer intact. This comparison rules out blindly enabling
Run IK Rig on that profile. A later solver with measured targets is a
different experiment. The [asset inspection](../../../scripts/ue/editor/blueprint/tests/inspect_retarget_assets.py)
checks the live profile. The saved `Saved/Inspection/retarget_asset_report.json`
identifies the Hero and GrandPa bindings only.

### Evidence locations

Read the [capture instructions](../../../docs/testing/character_parity.md#crouch-and-turn-matrix) for fresh runs.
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
Start with the [phase table and diagnostics](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonPlayInEditor.cpp).
The CSV contains joint positions. A phase screenshot need not show the
failing frame. The final profiles cannot associate every rejection with a vertex.

### UE 5.9 reuse audit

Inspected launcher 5.9.0 CL 61469031, ALIS `26a6823eee`. Resolve the
[configured engine](../../../scripts/config/ue_path.conf) and search the named
files and symbols under `Engine/Source/Runtime` or `Engine/Plugins`.
The live probe now uses GeometryCore. A controlled rail fixture and solver trials are pending.

| Need | Epic implementation and source evidence | Fit for this problem |
|---|---|---|
| Identify the actual blocker | [Spline mesh](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/USplineMeshComponent), `SplineMeshComponent.cpp`, `GetPhysicsTriMeshData` deforms vertices. `RecreateCollision` treats simple shapes separately. [Collision complexity](https://dev.epicgames.com/documentation/en-us/unreal-engine/simple-versus-complex-collision-in-unreal-engine) can route both requests to one shape. | Inspect the live component, effective trace flag, body setup and Pawn filter. Compare collision with the deformed visible surface. Two trace modes can agree and still miss a mismatch. |
| Check a suspected overlap | `PrimitiveComponent.cpp`, `UPrimitiveComponent::ComputePenetration` calls `FBodyInstance::OverlapTest` with an optional separation result. [Closest point](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/UPrimitiveComponent/GetClosestPointOnCollision) needs simple collision and zero is ambiguous. | Use supported shapes to check the endpoint. Keep a path test for a thin rail crossed en route. Neither query establishes signed skin depth. |
| Measure visible contact in tests | `GeometryCore/Public/Spatial/MeshAABBTree3.h`, `TMeshAABBTree3::FindNearestTriangles` and `FindAllIntersections` operate on mesh pairs. This tree reports no point containment support. | Reuse indexed skin capture and these queries for separation and crossings. Include triangle interiors. Test containment separately on closed controls. An unsigned distance alone cannot certify clearance. Keep this work out of the runtime pose callback. |
| Trace from a rig | [Control Rig sphere trace](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/ControlRig/FRigUnit_SphereTraceByTraceChann-), `RigUnit_WorldCollision.cpp`, `FRigUnit_SphereTraceByTraceChannel` requests complex collision. | ALIS calls the world sweep API with the [capsule movement settings](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation). A rig graph would have to prove filter, frame and start-overlap parity. |
| Plant a foot | [Animation Warping](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/AnimationWarpingRuntime/FFootPlacementTraceSettings), `AnimNode_FootPlacement.cpp`, `FindPlantTraceImpact` checks walkability and falls back to the floor plane. | Evaluate only for a demonstrated ground or step error. A vertical railing needs a separate lateral target. |
| Reposition one limb | [Two Bone IK](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-blueprint-two-bone-ik-in-unreal-engine), `AnimationCore/Private/TwoBoneIK.cpp`, `SolveTwoBoneIK` derives segment lengths from transforms. The transform overload leaves end rotation unchanged. | First limb trial with stretching off, measured reachable target and animated bend plane. Check toe, twist and child transforms after publication. An ankle target cannot certify a clear knee. |
| Coordinate conflicting goals | [IK Rig Full Body IK](https://dev.epicgames.com/documentation/en-us/unreal-engine/ik-rig-solvers-in-unreal-engine), `IKRigFullBodyIK.cpp` passes blended goals to `FPBIKSolver` in `PBIKSolver.cpp`. Root behavior, limits and iteration cost remain explicit. | Compare only for coupled constraints. Supply measured goals, protect planted contacts and bound pelvis motion. The solver receives no rail geometry through those goals. |
| Preserve proportions during transfer | [Body Intersect Goals](https://dev.epicgames.com/documentation/en-us/unreal-engine/retargeting-operation-stack-in-unreal-engine-5-8), `BodyIntersectIKOp.cpp`, `GetTotalIntersectDelta` uses configured physics bodies. `ProximityIKOp.cpp`, `FIKRetargetProximityIKOp::Run` uses tracked volumes and a ground plane. Both are in the experimental `RelativeIKOp` plugin in this installation. | Investigate if the first defect is self-intersection or transfer. Neither inspected path discovers a level spline by itself. |
| Simulate contact | [Physics Control](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/PhysicsControl/UPhysicsControlComponent), `PhysicsControlComponent.h` manages controls and body modifiers. The [pose callback](../../../Plugins/Gameplay/ProjectObjectCapabilities/Source/ProjectObjectCapabilities/Public/ProjectVisualBodyMeshComponent.h) skips a simulating mesh. | A simulation lifecycle changes ownership and timing. Exclude it from this kinematic fix. |

## Current architecture and source of truth

- [Pose flow](../../../docs/animation/diagrams/main.md) and [eye placement](../../../Plugins/Gameplay/ProjectCharacter/docs/design.md#first-person-eye) define the direction of control.
- [VisualBodyContact](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/VisualBodyContact.cpp) adjusts the shared pose before publication. WorldBody supplies the leader pose for Head and the source for LocalBody. A shared error can affect peers, shadows and reflections.
- [LocalBodyAnimInstance](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyAnimInstance.cpp) copies the shared lower body without a local turn or stance query before [AngleClamp](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyCorrectionAngleClamp.cpp) fits the torso. An owner-only failure cannot move WorldBody or the camera.
- [Hero retargeting](../../../Plugins/Resources/ProjectObject/docs/layer_contract.md#hero-retargeting) owns mapping errors already present before environmental contact. [Mesh policy](../../../Plugins/Resources/ProjectObject/docs/layer_contract.md#skeletal-assembly-extensions) owns external and owner visibility.

## Problem and root cause

[Fit](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/VisualStanceContact.cpp) sweeps proxies horizontally from
the capsule axis. One translation must clear every support while satisfying
[CanShift](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/VisualStanceContact.h). A blocked start, an unsafe
translation or exhausted confirmation can return zero displacement and
an unresolved result. The old check missed failed fits with zero displacement.

The original toe and knee shared the ankle-to-ball length as their radius. Fit clamped
their height to the cylindrical part of the capsule and tested a radial path.
That path can differ from the animated limb trajectory. The
[arm estimate](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/VisualArmContact.h)
uses one seventh of the combined segment lengths. These approximations can
overstate or miss contact. Verify them before changing the pose.

The diagnostic trace associated failures with spline collision. Testing step
tops and sliding the correction along the wall still left a turned foot proxy
requesting 62.62 cm of displacement in the trial, beyond the capsule diameter.
The trial was removed. That distance describes the proposed shift. The live probe now identifies crossed skin regions.
Signed depth and visibility to remote players remain unmeasured. No gameplay collision or networking defect was demonstrated.

## Decision

### Premise / KISS gate

Apply D5 at the first incorrect result. Prefer a correction to existing
data or an engine setting that passes the controls with no extra runtime
code. Keep [pose publication](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/VisualBodyContactCapability.cpp)
as the integration point for any necessary contact policy. Add no tick,
parallel solver, service, network state or second camera writer. Remove
temporary tracing after capturing the regression. This leaves arbitrary
trapped poses explicitly unresolved.

### Alternatives considered

For the observed fault, stop at the simplest option that passes the same
paired controls. If only the test is wrong, fix the measurement
and leave the animation unchanged.

| First demonstrated fault | Change to test | What it could replace |
|---|---|---|
| Wrong collision or transferred pose | Reproduce on the same asset away from the original map. Use the existing asset owner. If correcting collision would change player movement, isolate that decision before changing the asset. | No added runtime mechanism. Drop any trial compensation for the bad input. |
| The proxy misclassifies contact | Compare existing UE body shapes against the evaluated skin for each support. Use a matching shape and transform through existing queries. Verify coverage and scale for the actual outfit first. | Retire the corresponding estimated radius or height clamp where the replacement passes the missed-contact controls. |
| One shared swinging limb crosses a valid surface | Compare a reachable native Two Bone IK target against the original pose. Derive the goal from the actual swing and contact surface, preserve end orientation and propagate dependent bones. | Remove that limb's competing whole-pose push if the other supports stay clear. Keep one writer for the correction. |
| Multiple real contacts conflict | If one limb cannot satisfy the measured constraints, compare PBIK goals with the same input, planted feet and body limits. Measure the effect on head, arms and cost. | Replace only the redundant correction pass proven unnecessary. Discard the candidate if it needs a second corrective pass to restore the pose. |
| Only the owner legs create contact | Check the copy source, required bones, LOD, skin and sampling frame. Compare the same published pose and triangles. | Reject lower pose divergence. A local turn or stance adjustment violates the [copy contract](../../../docs/testing/character_parity.md#crouch-and-turn-matrix). |

The [skeletal module](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/ProjectSkeletalCapabilities.Build.cs)
already links AnimationCore and AnimGraphRuntime. [ChainIK](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyCorrectionChainIK.cpp)
uses UE arm nodes for a different correction strategy. Keep AngleClamp
selected. [ProjectAnimation](../../../Plugins/Resources/ProjectAnimation/ProjectAnimation.uplugin)
enables IKRig, whose `IKRig.Build.cs` references PBIK. A direct PBIK call
from the skeletal module still needs its own declared dependency.

### Policy and cleanup boundary

If engine settings alone fail, limit project policy to eligible Pawn
blockers, planted versus swinging contacts, reachable goal selection and
rejecting unsafe output. Obtain lengths, scale and bend direction from the
evaluated rig. Check the actual physics asset and footwear before assuming
coverage. Missing shapes, stale poses and degenerate joints need explicit
evidence. Never substitute a Hero dimension. Keep numerical tolerances and
query limits separate from anatomy.

Retire a production branch only after replay without it passes the same
positive and negative controls. Check the [shoulder rotation and retained planes](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/VisualBodyContact.cpp#L17-L80)
against the [corner regression](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/Tests/VisualArmContactTest.cpp).
A foot fix alone cannot justify deleting that protection. Remove superseded
helpers, callers, options and temporary switches together. Record the
remaining responsibilities, dependencies, callbacks and measured costs.

## Required invariants

1. Preserve D2 and D3, segment lengths, joint orientation continuity and planted foot height. Measure horizontal drift and abrupt shifts.
2. Keep the existing turn, projection, contact and sample validity gates. Missing evidence invalidates the run. Keep rejected fits observable.
3. Preserve the [query budgets and cost reporting](../../../docs/testing/character_parity.md#descending-eye) and independent world and owner results.

## Implementation tasks

- [x] Test crossing and separated triangle controls. Identify crossed skin regions in the live route with the [paired probe](#animated-surface-evidence).
- [ ] Replay A1 on both maps plus LowMove, MoveTurn and LowLevel in motion. At each rejection record actor tick, source revision, role, support, actual and clamped center, radius, blocker, trace settings, sweep start, hit, candidate offset, rejection reason and published pose. Separate arm failures from stance failures and pose-copy errors.
- [ ] Synchronize owner and external views with the exact failing frame. Compare driver, shared pose before and after contact, and owner copy. Inspect the deformed rail, its effective collision and the published skin independently. Record LOD and transforms in the same world frame. Verify render geometry against the images before treating it as evidence. Measure foot drift and hand direction.
- [ ] Build a deterministic regression from the observed pose and component. Include the mirrored approach, another proportion or footwear profile, different animation timing and a scaled control. Show the failure before production edits. Never load a disposable capture from a committed test.
- [ ] Compare the unchanged input, existing correction and the smallest applicable option above on identical poses. Recheck all supports after publication. Exercise blocked starts, unsafe shifts, unreachable goals and exhausted confirmation. Reject stale or incomplete observations.
- [ ] Remove only proven duplication, repeat the verification plan on the retained path, update the affected owners and review the scoped diff.

## Test-first and verification plan

### Red evidence

- Use the exact [two CrouchTurn commands](../../../docs/testing/character_parity.md#crouch-and-turn-matrix) after the [editor build](../../../docs/build/workflow.md). Preserve the full route, including the approach to the railing. Retain all 19 phases and 38 profiles per run.
- Use [ContactSurface](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ContactSurface.cpp) for the existing finite box control. Its two planar faces cannot represent an arbitrary spline. Validate the rail measurement with known clear and intersecting poses before using it to judge a fix.
- Keep the [turn and profile controls](../../../docs/testing/character_parity.md#crouch-and-turn-matrix) rejecting a zero-offset failure, missing observations, initial overlap and unresolved results. A genuinely trapped control must still report failure.
- For the rail, calibrate against known separation, tangency, a crossing through a triangle interior, a fully enclosed control and a clear endpoint reached through a thin blocker. Include a proxy hit with clear skin and a missed shoe contact. Record the limiting triangle pair, frame, component and role. Report unknown when geometry or timing cannot be verified.
- Keep the existing [arm envelope](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ArmContactEnvelope.h) as a regression control. It reconstructs the same length ratio from published joints, so it cannot independently prove garment clearance.

### Validation dependencies

The [capture validator](../../../scripts/ue/test/character/validate_capture.py)
requires positive WorldBody stance sweeps in the wall fixture and zero
owner stance work. The [shared turning comparison](../../01_done/animation/20261223-1253_gameplay_reuse_native_character_animation.md#shared-turning)
retired the local root and stance adjustment. It changed which rail
crossings occurred without eliminating the shared failures.
The [peer check](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonPresentationPIE.cpp)
expects visited bones. The turn matrix requires matching lower transforms on both bodies. Keep these checks for the current
path. If a replacement removes a counted operation, prove equivalent
coverage on a known contact and reject a bypassed correction before
migrating the [profile](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Public/VisualContactProfile.h),
[report writer](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonHeroProbe.cpp)
and affected assertions together. Never synthesize counts or relax clearance
limits. Compare total pose time, including work moved outside the callback.

### Green evidence

| Check | Required result |
|---|---|
| Same controlled reproduction and mirrored, scaled controls | Clear published surfaces, continuous limbs and no new sliding or abrupt pose jumps on paired footage |
| Paired comparison | Record native settings, retained policy, deletions, CPU cost in free space and contact, query maxima and foot drift. Reject new discontinuities, lost controls or work beyond the existing budget |
| Both CrouchTurn maps | All phases pass with complete profiles, zero missing arms, initial overlaps, unresolved results, bad view or leg samples |
| [Wall and surface checks](../../../docs/testing/character_parity.md#descending-eye) | ViewContact, ContactEnvelope, ContactSurface and VisualArmContact.Corner pass with the existing thresholds and costs recorded |
| [Owner captures](../../../docs/testing/character_parity.md#standalone-captures) | OwnerFraming, ClipMatrix.Default and SprintStopOnly preserve motion, garment and opening checks. Run `python -B scripts/ue/test/character/test_validate_capture.py` |
| [World presentation](../../../docs/testing/character_parity.md#network-and-reflection-checks) | For shared changes compare the same contact from both clients, inspect shadows and run TwoClients and BodyPresentation. The remote hand corner alone cannot prove rail clearance |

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
above and an explicit review of motion quality. Identify the code retired or the
failing control that requires each retained custom step. D4 applies.

## Review record

### 2026-12-23 - Scope split

D1-D4 recorded. The camera work closed with the failed contact verdict
preserved. The next investigation starts at the animated surface.

### 2026-12-23 - Reuse review

D5 and A3 added. Rechecked four retarget controls, two turn captures and
installed UE source. The independent measurement reproduced false clears.
The first segment trial failed the wall control at frame 1508 in
`113144_618` and crossed in two world and three owner phases in `113339`.
A long rotated capsule can overlap at the start of a radial sweep. The engine's separation vector restored wall clearance. The live rail
still requires [contact verification](#animated-surface-evidence).
