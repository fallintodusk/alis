# Fit the first-person camera and body to the player

**DONE - camera refactor closed 2026-12-23** | Gameplay, Hero view and animation | [Character design](../../../Plugins/Gameplay/ProjectCharacter/docs/design.md)

## Outcome

The capsule owns eye placement and collision. The fitted view guides the
owner copy. The shared animation drives the complete external body, head
and shadows. See [the runtime owners](../../../docs/animation/README.md#first-person-hero)
and the [final captures and build identities](#validation-review-and-development-decision).

D11 closes this scope. All 678 City17 view samples passed. The combined
turn test **failed** on unresolved animation contact in seven phases.
The current gameplay task for animated body contact at railings owns
that failure. The [release checks](#release-checks-outside-development-closure)
remain separate. This record preserves the original goals, trials and
acceptance criteria as history.

## Contents

[Candidate evidence](#candidate-evidence) | [Goal](#goal) | [Authority](#authority-register) | [Evidence](#verified-evidence) | [Owners](#current-architecture-and-source-of-truth) | [Diagnosis](#problem-and-root-cause) | [Decision](#decision) | [Tasks](#implementation-tasks) | [Tests](#test-first-and-verification-plan) | [Review](#review-record)

## Goal

The player can press against a closed door, turn, crouch, look down, land and descend stairs
from a believable eye position with a continuous body, natural hands and a complete shadow.

## Authority register

### Operator decisions

- **D1** Investigate the camera and animation together in Current. Compare a camera offset change with a system change. Reason - close-contact visibility is a priority. 2026-12-21.
- **D2** Keep location-specific reconstruction in City17 and combat separate. Reason not stated. 2026-12-21.
- **D3** Provide fast, reviewable evidence of a human perspective and camera clearance when movement is blocked by a wall. Reason - verify camera fit in play. 2026-12-22.
- **D4** Show the outside of the owner's body without their own head or body interior. Other players and the world shadow must see the complete character including the head. Reason - the local view previously exposed the body interior. 2026-12-22.
- **D5** Keep the setup simple with clear ownership. Recheck completed work, UE 5.9 and Lyra, including whether the current solution needs refactoring. Reason not stated. 2026-12-22.
- **D6** Investigate the unusual head position and hand directions across movements with animation evidence. Reason - the current pose looks wrong. 2026-12-22.
- **D7** Keep the fitted camera. Guide the owner's animated body from the view and reproduce the visible open neck and missing body in motion. Reason - the previous candidate exposed a neck stump in play. 2026-12-22.
- **D8** Fix the crouched legs and the owner body crossing the eye while turning. Exercise both cases in a movement matrix. 2026-12-22.
- **D9** Close the review gaps with the architect and relevant specialists. Retain the fitted view and shared animation, verify replacement measurements against controls and test the rendered player paths. 2026-12-22.
- **D10** Derive fit and contact from live proportions and the player lens. Keep the approved Hero framing without offsets per character or animation. 2026-12-22.
- **D11** Close the camera refactor with its evidence and track the unresolved body contact in a separate current task. Keep release checks independent of development closure. Reason - avoid blocking development on release checks. 2026-12-23.

### Operator gates

No blocking question for the proposed camera, presentation and diagnostic work.

- **Q1 [OPEN - NON-BLOCKING]** If the existing close-range targeting exception independently admits a target behind a closed door, should that exception change? Use A3 until a real case is demonstrated.

### Working assumptions

- **A1 [ACTIVE]** Start with the existing full-body presentation and measure the smallest viable change. Camera placement and correction remain subject to the combined gate.
- **A2 [ACTIVE]** Use the current desktop projection and Hero proportions as the starting reference. Trial offsets and motion tolerances require measurement and visual review.
- **A3 [ACTIVE]** Preserve targeting policy and test for regressions. Isolate an existing policy conflict for separate review before changing interaction behavior.

## Non-goals

D2 applies. Keep capsule dimensions, locomotion rules, global near plane and look limits.
Exclude a new camera framework, weapon system, character customization, replacement rig or network protocol.

## Candidate evidence

### Validation review and development decision

December 23 UTC. Release checks are independent of development closure.
Keep the [turn matrix](../../../docs/testing/character_parity.md#crouch-and-turn-matrix)
contact check mandatory. The earlier City17 pass at 080214 covered the
view and copy measurements. It could not detect a rejected zero-offset
stance. The earlier 12-shot OwnerFraming runs did not establish Walk.
Shot 1 in 074950_982 was Run at 500 cm/s.

The original solver with both contact profiles enabled failed City17
084830. In 821 samples the view stayed clear but 835 evaluations per
body recorded 134 unresolved world contacts and 43 owner contacts.
LowSettle alone accounted for 59 world failures. Clean 084946 passed
all 19 phases with 879 samples. TurnContact rejected the zero-offset
failure, absent profile, initial overlap and unresolved result.

The diagnostic run 085143 traced rejected shifts to spline collision
at the railing. A trial used walkable step tops and slid the correction
along the wall to preserve chest clearance. It still failed LevelDrop
and LowLevel in 085448. At frame 1383 the turned foot proxy proposed a
62.62 cm push, larger than the capsule diameter. The trial and tracing
were removed. Keep the footprint, chest, leg and view checks. The profiles report
unresolved contact. City17 has no per-vertex penetration measurement.

Final regression inputs before this record update, base
`fef10eecb754d8426ec2c9dd2b4ad0a2091ce00e` with local changes.
The source-state digest includes documentation.

| Input | SHA-256 |
|---|---|
| Source state | `72b6804d0394decf95d2a1814a6d4e385cd15ec361e22d83ae05c58b184c32e2` |
| UnrealEditor-Cmd.exe | `54813a1029d6cf72e4dbb5306511001a095297ad9ba9ed5a088969ec0320cd60` |
| UnrealEditor-ProjectIntegrationTests.dll | `8e38c1b3a25620639431d73622a0f250b013e1510f8a04ed4f1a7fdb16bcd664` |
| UnrealEditor-ProjectSkeletalCapabilities.dll | `9b2467f7e324ed8bdc1d395cf25c344d52020afdbd477c69b5c4157f205499e4` |
| UnrealEditor-ProjectCharacter.dll | `68673b222f172b4992d12b6b561d3967e251d0347dd6f5267203b617b64f17cf` |

| Capture on 20261223 | Result |
|---|---|
| OwnerFraming 085657_451 | 13 shots, 1371 measurements, minimum 8.99 cm. Walk, Run and Sprint matched graph gaits 0, 1 and 2 at 200, 500 and 700 cm/s. |
| Default 085757_374 | 15 phases, 1895 samples. Touchdown velocities matched the previous airborne velocities at frames 1419 and 1716. |
| SprintStopOnly 085923_638 | Five phases, 971 samples. Both sustained sprints reached the sprint loop database. As in Default, the top sequence was a Run-to-Sprint transition. |
| ViewContact 090024_218 | 340 samples, 347 poses per mesh, zero unresolved or initial overlaps. Minimum sampled skin clearance 1.79 cm. |
| JumpAndStairs 090119_507 | 205 frames and eight treads. All three landing pulses matched. Peak head separation 80.43 cm at frame 1377. |
| City17 CrouchTurn 090328 | Failed seven of 19 phases. 678 view samples passed. In 692 poses per mesh, the profiles reported 103 unresolved world results and 57 owner results, zero arm initial overlaps and no missing arms. |
| Clean CrouchTurn 090447 | Passed all 19 phases. 920 samples, 938 poses per mesh, no unresolved contacts, initial overlaps or leg and view failures. |

The failing phases were LowMove, MoveTurn, DropTurn, LowSettle,
Recover, LevelDrop and LowLevel. Recover reported 39 world and 36 owner
failures. D11 transfers investigation of these results to animation contact.

The 18 Python tests passed. Replacing Walk with the real Run shot, the
sprint selection with a Run bank and clip, a database with `None` or
touchdown velocity with -0.01 cm/s each failed independent validation.

### Previous packaged evidence after the railing correction

These earlier runs used source state
`6ec43410cf365801ce8dc618a5f567a371f75f9c7b5994b4f0e45c00338fea43`.
They predate this validation patch. No new release gate was requested.

- Development loopback `59fa9cdc7fce452c99065ffb88818d82` showed reciprocal
  player IDs 256 and 257. Remote head Z went from 153.25 to 100.29 cm
  on the host and 152.48 to 100.22 cm on the client. Alis.exe SHA-256
  `a5b04d5cc85c301bc12d6d190d7e4e2d23fd2a1c3d95b48beab18252d803ef6c`.
- Shipping player viewport receipts `fixed_view_20261223_080949_681`
  and `fixed_view_20261223_081011_580` accepted the City17 down and
  level views at 1920x1080. Retained Shipping executable SHA-256
  `9274daa0f8c5fe02bbc60d72455685faeebddc83d5c7aa4ac15041c6ecd876dc`.

### Live motion, extreme lenses and wall surfaces

December 23 UTC, [test route](../../../docs/testing/character_parity.md#first-person-captures).
SprintStopOnly 071034_222 alternated sprint-to-run transitions from a run
database at 700 cm/s. Default 071509_581 missed both landing pulses.
After the [bridge change](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#motionmatching-adapter-flow),
072000_310 selected sprint loops and both stops reached the same low
posture. The unblended head height fell from 149.54 cm at idle to 96.47
cm in the stop. The evaluated driver reached 84.36 cm above its root.
Default 072624_686 passed 15 phases in 2813 samples including both
touchdowns. Minimum opening clearance rounded to 9 cm. Keep the older
proxy failures for comparison.

JumpAndStairs 073047_556 paired owner and side views with sequence and
pose data. In the same backward jump start the head was about 104 cm
above the sequence root for both views. The driver measured 104.04 cm
level and 92.66 cm looking down. On the forward landing, frame 1548,
the light running landing clip reached 93.33 cm and the driver 81.53 cm.
Eye height stayed 73 cm. Separation reached 82.30 cm. The first run loop
frame still showed a low blended pose. Keep transition quality under
visual review. The flat and descending runs covered 46 and 44 frames,
all eight steps, temporal AA method 4 and blur off at 640x360.

ViewScale 071707 exposed four unsafe corners at 150 degrees. With just the
near-plane correction, 071935 still exposed the collar. The final ten
views include 140 and 150 degrees at 0.75 scale. All 40 corners fit.
The owner opening cleared 8.01 and 8.62 cm at those settings. Restoring
90 degrees restored the original framing and neutral projection.

ViewContact 071416_405 exposed shoe penetration of 21.28 cm and finger
penetration of 7.43 cm despite clear joint spheres. With the stance check,
073145_545 measured 509 frames, minimum body gap 1.82 cm and zero contact
fallbacks. Peak arm and stance sweeps were 8 and 22 on WorldBody, 4 and
20 on LocalBody. At frame 1711 both opening joints were 19.82 cm behind
the level eye with a 5.91 cm extended bottom-plane gap. The
[wall check](../../../docs/testing/character_parity.md#descending-eye) includes
that control. The original penetrating surface still fails.

City17 074819 caught a regression at the railing. The stance pass could
push the shared chest forward and translate the local pose after the
camera fit. Removing the latter cleared City17 075313 but let a rotated
toe through the side wall by 1.76 cm in ViewContact 075118_045. The
[stance correction](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation)
now bounds the shared displacement and checks turned feet before the
torso fit. ViewContact 075500_590 passed 482 samples. Minimum front,
side and lintel camera gaps were 6.64, 9.73 and 11.00 cm. Body surfaces
cleared 1.92 cm and the opening cleared 7.53 cm. No fallback in 489
poses per mesh. Peak stance sweeps were 22 world and 8 owner. Mean
contact costs were 113 and 46 microseconds in this Development run.

City17 075655 passed the pose checks but the character stayed crouched at
Recover and stood during LowLevel. UE ignores a crouch request while
already crouched. The [mapped action](../../../Plugins/Gameplay/ProjectCharacter/docs/design.md#mode-aware-traversal-input)
now cancels a pending stand under a blocker. ViewContact 080001_121
exercised both Ctrl presses in 294 samples. Camera clearances were 6.66,
9.83 and 11.00 cm. Minimum body surface gap was 1.73 cm with no fallback.
In 18 level-view frames the extended bottom plane alone read under 6 cm.
Both endpoints were at least 12 cm behind the eye. City17 080214 passed
all 19 phases in 690 samples including Recover and LowLevel. TwoClients
passed both remote corners after the stance fit. Reflection 074931 showed
the complete player and each removal control.

The [two-process test](../../../docs/testing/character_parity.md#separate-packaged-players)
ran in a cooked Win64 Development game before the railing change. An initial capture outside the
draw returned four black images. Reading at the end of the player draw
showed a complete standing and crouching character in both processes.
The remote head went from 153.25 to 98.60 cm on the host and 152.33
to 99.62 cm on the client. Both recorded IDs 256 and 257 in reciprocal
roles and shut down cleanly.

### Client recovery, lens and motion controls

December 22 UTC, [test route](../../../docs/testing/character_parity.md#first-person-captures).
ClientPresentation first exposed a stale driver post-process instance after
a rejected request. The same pawn now survives all three refusals, accepts
one valid build with a runtime slot and rejects duplicate installation.
TwoClients 184029 showed both remote heads standing and crouched. Each
client recorded 49 remote corner contact poses with zero unresolved.

ViewContact 182638_589 caught the FOV change slowing descent. In 183908_725
all 558 heights matched within 0.001 cm. Minimum front, side and lintel
clearances were 6.63, 9.73 and 11.00 cm. Without the sweep the free eye
would give -30.95 cm. Neither mesh reported unresolved contact. The reader
rejected 8550 individual camera or joint penetrations injected into these
rows. Garment surfaces still need visual review.

OwnerFraming 183156_872 passed 12 shots. Default 183454_380 reached all
15 motions in 3518 samples with 9.00 cm minimum opening clearance. At
frame 2193, 0.532 s into braking, WorldBody head separation peaked at
78.71 cm with zero velocity and zero eye height error. The source head
was 74.09 cm below the eye. SprintStopOnly 184048_040 reached all five
phases. The first stop peaked at 49.51 cm and the second at 78.72 cm.
Keep shared motion selection open.

### Character scale and player FOV

The original shoulder fit failed both mirrored crouch turns at 0.75 and
1.25 scale. The [proportional fit](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#hero-turn-and-downlook)
passed all four. Changing component FOV alone in 143843 left the rendered
view locked at 90 degrees. Changing the manager to 105 in 144017 exposed a
4.34 cm opening margin on the smaller standing Hero. After sharing the
[effective lens](../../../Plugins/Gameplay/ProjectCharacter/docs/design.md#first-person-eye),
[ViewScale](../../../docs/testing/character_parity.md#character-size-and-lens) 144133
cleared 6.75 cm standing and crouched at that setting. All 28 near corners
fit. All seven views showed the garment exterior. Measured arm length ranged
from 36.91 to 61.52 cm. This covers one rig at three uniform scales.

After scaling the arm proxy, ViewContact 144221_815 had 6.64 cm front,
9.73 cm side and 9.00 cm ceiling clearance with blockers present. Minimum
joint distance was 7.05 cm. No contact fallback in 482 poses per mesh.
TwoClients 144605 passed both views and remote corners. OwnerFraming
144436_223 passed 12 shots. Default 144623_811 passed all 15 phases in
3288 samples. Jump frame 2297 had 68.82 cm head separation, 9.00 cm
opening clearance and zero eye height or neck length error.

City17 144406 stopped in LowLevel with pose 1722 at editor frame 1724.
That run lacked an independent gameplay stamp. The [PIE checks](../../../docs/testing/character_parity.md#city17-play-in-editor)
now require an exact actor tick and matching source revision. Clean 144834
and City17 145012 passed 19 phases in 1079 and 870 samples. City17 recorded
gaps between sampled actor frames, including 1391 to 1394. No pose from a
previous actor tick counts as current.

### Client and acceptance follow-up

Use the [case commands and acceptance rules](../../../docs/testing/character_parity.md#first-person-captures).
IDs below use December 22 UTC in `Saved/Validation/ClipMatrix/`. The prior matrix
verdicts below remain historical comparisons.

- **TwoClients** 134422 reproduced missing client meshes despite the server
  assembly and replicated definition ID. Building the visual subset from
  that ID before binding the client view restored both players. In 140003,
  both clients saw the other player's head follow the crouch (151.87 to
  102.13 and 152.58 to 101.70 cm). The remote local copy stayed inactive.
- **Reflection** 135100 showed the complete character in a ray-traced
  mirror. Removing the head and then the body separately changed the
  corresponding reflected regions. Restrict PIE screenshots to the game
  viewport. The first attempt captured the editor.
- **BodyPresentation** 135809_979 showed a headed shadow under both lights
  and a complete external player. Raw shots 11 and 15 exposed the opening
  (-2.58 and -3.91 cm). All six corrected trials cleared 6 cm.
  City17 PIE 135705 measured 9 cm standing and at 500 cm/s.
- **JumpAndStairs** 134539_757 paired 46 owner and external jump frames.
  Peak separation reached 55.71 cm level and 67.03 cm looking down. At the
  downlook peak the driver head had dropped 51.64 cm and the pelvis 27.73 cm.
  Retarget displacement at the head was 4.95 cm. The eye stayed 73 cm above
  the capsule center. The large separation originates in the shared jump
  pose. Driving the camera from the head would inherit that excursion.
  The 44 flat and 42 descending frames showed no duplicate hands at 500 cm/s
  through stopping. Temporal AA method 4, blur off, 640x360 readback at about
  20 fps on the stairs. This comparison cannot certify normal frame pacing.
- **Contact cost** in Development, measured per callback. ViewContact
  134750_501 recorded 290 poses per mesh. World free/contact means were
  48.83/109.97 us, owner 34.29/35.88 us. Peaks were 431/149.6 us, maximum
  sweeps 8/6 and bone visits 45360/4590. Remote free means were 16.16-18.91 us.
  TwoClients added 49 corner poses per client at 44.03/34.20 us mean with
  eight sweeps and 13230 bone visits each across those poses. No initial
  overlaps, missing arms or unresolved contacts. The fallback still retains
  the incoming pose and can penetrate outside these fixtures.
- **Matrix controls** failed with the old verdict on the corrected pose.
  The new regression rejects one bad frame for the raw opening, leading
  shoulder, changed attachment direction or stretched chain. Keep every
  legacy counter and the old verdict for other strategies. The 135200_546
  and 135438_099 replays identified two harness defects. The central shirt
  check missed an off-center leg, and a measurement at 2.002 s could outlast
  the 2 s replay. Use the wider garment sample and cap the request at the
  last phase frame while retaining both timestamps. The empty-floor control
  094844_960 still fails. FirstPersonHeroProbe owns the contact profile for
  its fixture lifetime. The next extraction is the contact fixture.

Final matrices passed all 15 phases in Default 140022_417 (3261 samples)
and AngleClamp 140145_267 (3170). The original verdict still flags 15 and
14 phases. Both runs measured 9.00 cm minimum opening gap at displayed
precision, zero neck length error and under 0.001 cm attachment error.
Closest shoulders were 15.55 and 15.24 cm. All 28 downlook images showed
clothing without an exposed opening. The level views showed the horizon.
AngleClamp reproduced 68.86 cm in Jump at frame 2244. Default reached
78.69 cm braking from sprint at frame 1973 with zero planar speed, 74.04 cm
vertical head displacement from the eye and zero eye height error.
OwnerFraming 140311_741 passed all 12 shots. JumpAndStairs 140418_191
recorded 178 frames including all eight treads and a paired 700 cm/s
sprint. The sprint and stop peaked at 51.72 cm in this slower readback
run. It did not reproduce the largest stop pose. Keep that excursion
separate from jump and owner visibility findings.

The first Shipping fixed view reproduced the back of the head at the
correct camera transform. It used a separate scene capture. Keep that
control and require [player viewport evidence](../../../docs/testing/character_parity.md#packaged-owner-view)
for owner framing. The existing fixed-view gate owns the end-of-draw
subscription and its bounded timeout. The next split is capture output.
Shipping downlook 142511_450 and level 142527_741 used the real viewport.
The external control 142544_160 showed the head at the same transform.

### Review regression evidence

December 22 UTC run IDs under `Saved/Validation/ClipMatrix/`. The Development
editor build and `Project.Gameplay.SkeletalCapabilities.VisualArmContact.Corner`
passed. The previous two rotations put the review fixture's wrist at
(7.00, -3.78, -44.87) cm. With both planes retained, the regression requires
at least 7 cm at both joints on both axes. It also checks rigid lengths, the
two-query free path, initial overlap and an unresolved obstacle.

- The original reader accepted sample frames 120-125 with all evaluations
  frozen at 10. The regression rejects that fixture, one-frame-old evaluations
  and future evaluations. Standalone copy and evaluation match the sample
  frame. Corrected samples also require a matching consumed target.
- City17 131304 caught a leading shoulder at 11.36 and 11.34 cm on frames
  1665-1666 of LowLevel despite a clear neckline. The
  [torso fit](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#hero-turn-and-downlook)
  now accounts for the clavicle offset. The mirrored ShoulderClearance
  regression passed. Run 131940 stopped on an invalid pose or projection
  after LevelDrop. Its combined check did not isolate the cause. The probe
  now reports the eye error, pose validity and frame numbers separately.
- The clean map 132137 (952 samples) and City17 132316 (826 samples) passed
  all 19 phases each. Shoulder minima were 13.005 and 13.001 cm. Maximum
  knee rise differences were 4.55 and 4.66 cm. None of the 38 images showed
  the neck opening. City17 still shows possible boot overlap at a railing.
- In the temporary no-sweep build, ViewContact 130143_253 failed at frame
  773 with -24.69 cm ceiling clearance. ViewContact 131027_688 passed
  393 samples after restoring the sweep. The final run 132640_623 passed
  457 samples. After an interrupted crouch the second descent hit the
  lintel. The unconstrained step would have crossed by 29.91 cm. Minimum
  clearance across 144 covered samples was 9.00 cm. Front and side minima
  were 6.64 and 9.73 cm. The right wrist stayed 7.07 cm from the side
  on the owner and 7.10 cm on WorldBody at closest approach.

PoseDirections 132725_407 passed 778 samples with raw copy error below
0.001 cm. BodyPresentation 132810_153 showed a complete head in both
external views and both lighting controls. Disabling correction exposed
the neck in shot 15. OwnerFraming 132906_652 passed all 12 motions with
1427 projection checks and 9.00 cm minimum opening clearance.

Before the shoulder change, Default 130726_445 (2941 samples) and AngleClamp
130857_474 (2980) failed 15/15 phases. Both final runs below also failed
under unchanged thresholds. Artifact validation passed for every timeline
row and all 30 measurement and replay pairs.

| Case | Run | Samples | Failed phases | Minimum downlook opening gap cm | Closest shoulder cm |
|---|---|---:|---:|---:|---:|
| Default | 132355_583 | 3259 | 15/15 | 9.00 | 15.31 |
| AngleClamp | 132518_373 | 2099 | 14/15 | 9.00 | 13.98 |

- The source neck-to-target gap triggered in all 14 downlook phases.
  The source head distance triggered in 11 and 12 phases respectively.
  The eye and world head joint separated by up to 68.87 and 67.67 cm in
  Jump. Review that motion independently of whether the owner sees an opening.
  Both runs flagged 12 phases for relative upper-chain displacement. This
  compares camera-space components of a rotated segment. Neither exceeded
  the corrected chain length limit.
- All forward bone-ray hits were on the 25 cm spine sphere. Crouch,
  crouch-run and stand-up also triggered the torso approximations.
  Both runs used AngleClamp. Only Default failed Settle, on the 15 cm
  proximity test alone. Closest head distances were 14.91 and 15.83 cm.
- The [projection measurement](../../../docs/testing/character_parity.md#matrix-evidence)
  uses the actual lower frustum plane. All 28 downlook replay images
  showed the exterior without an exposed opening. Both level views showed
  the horizon. A replay is a separate pass. These observations cannot rule
  out a transient visible defect on every flagged frame. Keep the matrix
  failures open pending review of the thresholds.

### Crouch and turn follow-up

The [PIE movement matrix](../../../docs/testing/character_parity.md#crouch-and-turn-matrix)
records the actual pawn, lens and poses. Run IDs below are UTC on 2026-12-22.

- Initial 14-phase run 104212 reproduced two failures. At frame 1113 the right knee
  was 4.81 cm above the ankle on the driver and 16.51 cm below on WorldBody.
  The owner inherited that bend. At frame 841 the neck was 14.97 cm outside
  the lower edge but the nearest shoulder came within 2.36 cm of the eye.
- Matching the ankle endpoints alone (104425) still left a knee 16.6 cm below
  the ankle. Disabling the extra full-body solve alone (104935) left up to
  12.5 cm of ankle height error in DropTurn. Using both changes (104750)
  restored the bend on the [shared retargeter](../../../Plugins/Resources/ProjectAnimation/README.md#world-body-retargeting).
  A camera or owner-only leg fix would leave the external crouch broken.
- The [owner correction](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#localbody-first-person-correction)
  measures shoulder yaw on the copied pose and allows a small delay before
  carrying the pose around the component axis. Horizontal boot placement can differ
  from the world view during a turn. The camera, physical contact and
  shadow stay on their original owners. Initial downlook run 105210 passed
  14 phases. The expanded test adds five shallower pitch cases.
- With the animated pelvis as pivot, 105619 passed on the clean floor. In City17
  run 105800 the pelvis led the capsule by 20.3 cm during reversal. Frame 1609
  put a shoulder 10.03 cm from the eye. The opening also missed its 6 cm
  clearance at frame 1564. Use the component axis and the larger shallow
  pitch margin. Start measuring yaw after the camera cache warms up. City17
  reported 40 degrees of startup rotation before any commanded turn.
- The Development editor build and the Hero and GrandPa binding check passed.
  The 19-phase runs passed on City17 (110108, 768 samples) and the clean
  floor (110222, 956 samples). The minimum neck segment clearances were 9.00
  and 8.70 cm. Shoulder minima were 13.96 and 12.19 cm. The largest driver to
  WorldBody knee-minus-ankle height differences were 4.48 and 4.43 cm.
  Both owner legs matched the rigidly turned world pose. Reviewed all 38
  phase images for the open collar and garment interior. This evidence samples
  rendered phases and measures joint positions throughout. It cannot certify
  every skin vertex or contact. The two runs select different animation frames.
- BodyPresentation 110307_401 passed. In shots 6 and 7 the crouch retains
  the driver's asymmetric stance, with a complete head and the rear leg
  bent under the character. Shot 15 is the deliberately uncorrected control.
  PoseDirections 110453_132, OwnerFraming 110538_468 and TargetRecovery
  110631_300 passed on that build.
- ViewContact 110407_548 caught a right wrist 3.80 cm through the corner at
  the start of phase 2. WorldBody had 7 cm clearance. The owner turn had
  carried the copied arm past the barrier. Reuse the visual contact adjustment
  on changed owner arms and keep the original wall and corner assertions.
  The rebuilt ViewContact 110739_449 passed 457 samples. Minimum right wrist
  clearance at the side was 7.00 cm in each view. Front, side and ceiling
  minimum camera clearances were 6.64, 9.73 and 18.47 cm.
- After the contact change, both [19-phase runs](../../../docs/testing/character_parity.md#crouch-and-turn-matrix)
  passed again. Reviewed all phase images. No exposed interior was visible
  in those captures. Railings can still intersect boots. The joint checks do
  not establish skin clearance or foot planting on arbitrary obstacles.

| PIE map | Run | Samples | Min neck clearance cm | Nearest shoulder cm | Max knee rise difference cm |
|---|---|---:|---:|---:|---:|
| City17 | 110928 | 789 | 8.08 | 14.60 | 4.69 |
| Clean floor | 111041 | 930 | 8.66 | 12.52 | 4.53 |

PoseDirections 111120_151 passed 681 samples. BodyPresentation 111205_967
and OwnerFraming 111301_706 passed. Checked the external crouch pair and
all 12 motion captures. The head remains in the world shadow. These focused
checks preceded the [full matrix reruns](#review-regression-evidence).

### City17 PIE startup

The [PIE regression](../../../docs/testing/character_parity.md#city17-play-in-editor)
uses the editor startup map and the real player spawn. The standalone captures below
exercise a different startup order. The original City17 session started the character
before object setup, installed LocalBody, then logged a missing camera. The local pose
rejects that missing input and leaves the copied body uncorrected.

- `20261222_101900` reproduced the operator's image on City17. Both shots reported
  `camera=None`. The neck joint lay 8.64 cm inside the lower frame edge at rest and
  19.32 cm inside at 500 cm/s. The actual eye, current target and projection checks failed.
- [Character view binding](../../../Plugins/Gameplay/ProjectCharacter/docs/design.md#first-person-eye)
  now handles possession after BeginPlay. It reuses the existing subscription, observes
  an already-ready assembly and applies the camera limits to the current controller.
  No change to lens, fitted offsets or animation math in this repair.
- `20261222_102106` passed the same exact editor test after a Development build. The two
  1914x1008 shots show the exterior. Both neck endpoints measured 9.00 cm outside the
  lower edge at -79 degrees with the assembled camera. The moving shot reached 500 cm/s.
  These are two samples on the street. The independent movement matrix stays open.
- On the same build, standalone `BodyPresentation` 102124_406 passed 500 samples
  plus eight controls, including re-possession. `ViewContact` 102218_424 passed
  446 samples with front, side and ceiling minimums of 6.64, 9.73 and 18.47 cm.

### Owner framing follow-up

D7 keeps the stable eye. The [local correction](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#localbody-first-person-correction)
uses the lower edge of the view to turn the copied torso. Each clavicle cancels that turn
for its descendants. Wrist positions follow the shoulder pivots. The world pose, head,
contact, feet and camera do not take this local turn.

- 094844_960 reproduced the open neck walking, sprinting, jumping and strafing. Shot 9 showed only floor and shadow. The mesh reported visible and recently rendered. In diagnostic 095317_771 shot 10, expanding the bounds alone recovered the legs and hand. That diagnostic used extra phases outside the permanent census. The owner now includes the component origin in the animated bounds. No constant scale multiplier remains.
- 095149_741 moved the torso by translation. The wrists shifted with it and the moving crouch still vanished. Discarded. A skin-color counter also caught the sprinting hand. Keep that count as context. The permanent test measures the neck segment against the actual projection every sampled frame and checks dark clothing in the lower image. Inspect the images for exposed skin, hands and garment shape.
- 095706_826 at a 45 degree turn limit exposed the collar during jump. The neck center crossed the bottom plane by 1.72 cm. At 65 degrees, 100223_900 still put 22 frames below the 6 cm test margin during sprint-stop and run-jump recovery. The bounded turn now allows up to 75 degrees only as required by the pose. This limit applies only to the owner copy.
- 100517_313 proved that launch arguments alone did not set the requested aspect. The 1298x600 request returned 1920x1080 images. The probe refused them.

Final D7 measurements from [the standalone runner](../../../docs/testing/character_parity.md#first-person-captures)
use UTC run suffixes after `20261222_`.

- `OwnerFraming` 100614_613 passed 12 shots at 1920x1080 and 1441 projection measurements. Minimum clearance rounded to 9.00 cm for each endpoint. The turn covers 120 degrees while pitch travels from -79 to -60 and back. Shots 1, 2, 6 and 9 show forward movement, sprint, left strafe and moving crouch controls from 094844_960. The first forward shot did not toggle Walk. Movement phases match. Animation frames vary.
- `OwnerFraming -ViewSize 1298x600` 101143_218 passed with 12 verified wide images and 1410 projection measurements. Minimum clearance was above 8.99 cm for both endpoints. These two runs use the clean test map, not the original street.
- `ProjectSkeletalCapabilities.LocalBody.TargetRecovery` 101055_729 passed including zero weights on missing input and inverse turns for both clavicles.
- `ClipMatrix.Default` 100707_347 failed 14/15 phases under unchanged rules. 2764 valid samples, 2658 downlook. In those downlook samples, projecting the logged camera-space positions against the 16:9 bottom plane puts both neck endpoints outside the frame by about 9 cm or more. At this lens the signed clearance in cm is `-(Z + 0.5625 * X) / sqrt(1 + 0.5625^2)`. The stop, recovery and moving crouch replays show the exterior. At that point only the focused test read the final projection directly.
- The matrix retained 1108 source head and 2419 source neck flags, 1790 upper-chain direction flags, 151 ray hits and 200 camera-inside proxy samples. Counts overlap. The direction guard measures the change in the spine-to-neck vector. A rigid torso turn can trip it. Corrected neck length error, wrist, palm and finger angle differences were below 0.001 cm or degrees. Downlook wrist displacement median/p95/max was 12.53/29.67/41.83 cm left and 12.61/29.78/41.39 cm right. Check reach and contacts separately before using the presentation pose for anything physical.
- In that matrix the first direction flag is frame 1526, first head-distance flag 1532, first neck-gap flag 1319 and first camera-inside proxy 3009. Peak left wrist displacement is frame 2635, one frame after running touchdown. Review those paired poses and actual surfaces before reconsidering any threshold.
- `PoseDirections` 100829_152 passed 641 rows with raw error below 0.001 cm and the 35 degree yaw control. The moving crouch now shows the legs and left hand. `BodyPresentation` 100915_948 passed 472 rows plus eight controls. Shots 0-5 show a headed shadow under two lights, 6-7 show the world head and 15 exposes the raw neck. The external side view still shows an awkward folded leg.
- `ViewContact` 101010_580 passed 361 rows. Minimum front, side and ceiling clearances were 6.63, 9.73 and 18.47 cm. The nearest tested elbow or wrist was 7.00 cm from its plane at displayed precision. The marker appears only after removing the wall.

### Earlier candidate

The 2026-12-22 implementation is a local candidate. D1-D6 and the acceptance rules
remain in force. No promotion. [First-person capture commands](../../../docs/testing/character_parity.md#first-person-captures)
take one exact test ID per standalone session. The table uses UTC suffixes after
`20261222_` under `Saved/Validation/ClipMatrix/`. Exit 1 for each matrix records an
actual test failure. The runner verified all five artifact sets, including the three
replay pairs per run. These outcomes use the same poses for each layer within a frame.
Timing, animation choice and sample counts vary across runs.

| Mode | Run | Valid rows | Failed phases | Chain errors | Folds | Max wrist error L/R (deg) |
|---|---|---:|---:|---:|---:|---:|
| Default (candidate AngleClamp) | 091137_786 | 2764 | 14/15 | 0 | 0 | 0/0 |
| AngleClamp | 091400_040 | 2465 | 14/15 | 0 | 0 | 0/0 |
| Baseline (Disabled) | 091526_228 | 2470 | 14/15 | 0 | 0 | 0/0 |
| FilterV1 (TransitionGuard) | 091649_928 | 2774 | 13/15 | 44 | 219 | 20/20 |
| ChainIK | 091814_287 | 2999 | 14/15 | 2815 | 2833 | 104.94/178.56 |

Default frames 1302-3958 cover the fourteen failed phases. Only Settle passed.
The 2657 downlook frames include 2539 ray hits, 2262 proxy hits and 175 camera-inside
samples. 1176 source head-distance and 2422 source neck-gap flags remain. Counts overlap.
The steady exterior control also trips the spine sphere. Preserve those flags for review.
The replay at requests 4656 and 5613 shows the cut neck. At 6118 the moving crouch
shows floor and shadow without the owner body. All five crouch-run replays lose the body.
Check visibility and actual projected geometry in that phase before further pose changes.

The Shift input reaches 700 cm/s in all five runs. Default lands at frames 2180 and
2669 during the two Fall phases. The later Land image samples recovery. At 2115 the
camera is 70.51 cm above the world head joint. A neckline rotation cannot close that
distance. ChainIK right wrist error during crouch has median 29.03, p95 137.23 and
maximum 178.56 degrees at 3191. TransitionGuard shifts the left wrist up to 53.22 cm.
The candidate retains the source wrists, finger-base directions and neck length within
0.001 in these runs. This comparison alone cannot establish natural source motion.

### Focused regressions

- The runner rejected the cold success fixture before the startup signal change. The two failed historical logs had exit 2. `test_capture_census.ps1` now passes six controls. `python -B scripts/ue/test/character/test_validate_capture.py` checks missing, stale and invalid evidence.
- `ProjectSkeletalCapabilities.LocalBody.TargetRecovery` failed cold and invalid replacement weights in all three strategies. The character runner with that exact ID passed at 090910_049 including paired hand recovery.
- Raw WorldBody to LocalBody divergence reached 50.06 cm in 084459_360. In 084734_058 the tick prerequisite and proxy update aligned the copy and current inputs. 085525_932 still showed wrist, elbow and chain errors with the neck pin. 085914_567 removed them in the focused comparison.
- 084626_644 crossed the front plane by 5.35 cm. 090007_276 still put the left wrist 6.43 cm through it on both bodies. The shared arm adjustment then cleared both planes at the sampled joints. The separate eye fit reserves 9 cm for projection, fits the authored view to X=11 with Z=73/45 and sweeps only above the descending fitted eye.
- 084542_148 lacked the shadow head. 084816_982 retained owner animation after unpossess. 091301_678 shows the complete head silhouette under both lights. VSM and first-person virtual clipmaps were enabled, self-shadow and motion blur quality were zero, anti-aliasing method was 4 and both ray tracing flags were enabled. Reflection pixels still need proof.

- With the new jump phase, 092324_674 captured 639 rows. The raw maximum position difference was below 0.001 cm and the yaw control reached 35 degrees. At frame 1623 the eye was 70.80 cm above the world head joint. Driver and world head heights were 181.48 and 181.82 cm. The large separation already exists at the driver.
- 092503_523 passed all 266 sampled frames with at least 6.65 cm clearance at the front plane, 9.73 cm at the corner and 18.47 cm under the blocked stand. Largest sampled vertical step was 9.34 cm rounded up. The nominal stance heights are 161/105 cm above the capsule base. Floor offset explains the measured 162.65/106.65 cm on settled frames. These are sample bounds on the desktop fixture.
- 092407_742 rejected both incorrect observer views. 092634_048 passed with automatic camera management suspended during the observer check. Shots 6 and 7 show a world head. Check the lower legs and floor in the side view. Shot 15 exposes the raw neck.
- Yaw 091940_586 and clean-path 092038_083 double-counted the last sample of every phase. The new reader rejected both earlier captures. The same commands passed at 092732_070 (68 distinct frames across 13 phases) and 092830_016 (352 across 68). Only the terminal sample now owns an end frame.

### Focused evidence before D7

The final Development editor build and separate `-SkipDefinitionGeneration` runs passed
the automated checks below. These are scoped checks. The visual failures still block D4.

| Case | ID | Observations |
|---|---|---|
| PoseDirections | 093054_734 | 840 rows, raw position error below 0.001 cm, 35 degrees yaw. The image requested at 1820 loses the body even with valid joints and matching mesh origins. After 0.4 s of moving crouch, minimum WorldBody left/right foot joint Z was 3.83/5.85 cm. |
| BodyPresentation | 093139_019 | 487 rows plus eight controls, 16 images. Standing phase 0 has 83/83 spine ray hits. Shot 7 shows irregular legs from the side. At crouch frame 2025 right knee/ankle Z is 21.78/13.92 cm on the driver and 9.54/25.53 on both copies of the Hero body. Check leg retargeting and skinned feet independently. |
| ViewContact | 093233_011 | 359 rows. Minimum front/side/ceiling clearances of 6.64/9.73/18.47 cm. Largest measured Z step 9.3344 cm rounded up. Minimum wrist/elbow plane distance 7.00 cm at displayed precision. Marker present only in the open control. |

The five matrix runs precede the additional focused camera and joint diagnostics, parity
sampling repair and diagnostic log wording change. The gameplay pose and view math are
unchanged. `make check-generated-json`, the portable path and naming checks passed.
The original test plan below remains the acceptance checklist.

Both interaction commands under [Green evidence](#green-evidence) initially failed to
resolve a world in the editor. After correcting that fixture, ShortCircuitBypassesLosButNotAim
passed with Auto and VisibleCandidateBeatsOccludedCenteredCandidate passed on the same
verified build with `-CompileMode None`. At the fitted standing eye, blocked target faces
59 and 60 cm ahead resolve to the expected actor and component through the existing
exception. At 61 cm the blocker wins. The old eye 12 cm farther forward selected all three
placements. These are replayed origins on one build. Q1 remains open for real doors,
crouched origins, dispatch and server validation.

### Release checks outside development closure

Keep the fitted eye and AngleClamp. The [Hero retarget profile](../../../Plugins/Resources/ProjectObject/docs/layer_contract.md#hero-retargeting)
owns the shared pose. Multiplayer checks cover one-process dedicated-server
PIE and separate Win64 Development listen host and client processes. The
mirror covers the tested hardware ray tracing path. Release review still
needs representative pacing and comfort, City17 door and seam interaction,
other garments and blockers, and coverage of the intended release settings.
Q1 and the unresolved-contact fallback remain visible. The validation patch preserved
the production camera, animation and interaction policies.

## Verified evidence

The following investigation and diagnosis describe the original checkout at
`7953f95fd7`. Source links lead to the corresponding owners in the working tree.
Use the revision for the original code and line positions.

### Fresh offscreen observations

Checkout `7953f95fd7`, installed launcher UE 5.9.0 CL 61469031, existing editor binaries,
standalone `-game`, D3D12 SM6, 1920x1080, `ClipMatrix_CleanMap`. `make check-generated-json`
passed for the existing [definition manifests](../../../Plugins/Resources/ProjectObject/Data/Manifests/public_generated_definitions.json#L95-L102).
No rebuild or regeneration. The exact commands are under [Verification](#green-evidence).
These are two failed diagnostics, with an additional runner error below.

| UTC matrix ID, 2026-12-22 | Failed phases | Distinct frames | Intrusion | Ray | Proxy | Source head distance | Source neck gap | Local chain error | Fold |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 074220 Default | 14/15 | 3127 | 14 | 72 | 42 | 1682 | 2019 | 2938 | 2980 |
| 074435 Baseline (Disabled requested) | 12/15 | 3244 | 21 | 607 | 410 | 1733 | 2008 | 1 | 1 |

Under `Saved/Validation/ClipMatrix/` use `20261222_074220_D_LocalCorrected_FullMatrix_Default`
and `20261222_074435_D_LocalCorrected_FullMatrix_Disabled` plus `_clip_matrix_summary.json`,
`_clip_matrix_timeline.jsonl`, `_mesh_identity_end.json` and the phase `_EDGE_` PNG/JSON pairs.
Counts overlap. Each timeline has 15 phases with matching sample counts. Both report the
same owner and source component names throughout. Default is [declared ChainIK](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Public/LocalBody/LocalBodyAnimInstance.h).
Baseline logged a write of mode 0. Neither proves which strategy evaluated every sample.

- Default `Idle_MaxDown` had 256/256 chain errors. Median `spine_05` to `neck_01` distance was 11.70 cm on WorldBody and 17.39 cm locally. `CrouchRun_MaxDown` gave 11.70 and 28.29 cm across 242 crouched samples. Baseline medians were 11.70 on both meshes in both phases.
- Default replay requests 5155 (sprint-stop) and 6086 (run-jump landing) show a shadow ending at the neck. Baseline landing 6402 exposes a cut neck above the shirt. Crouch-run 6433 and 6848 show the floor and shadow without the local body. Default crouch-run scored zero intrusion, ray and proxy hits. Visibility needs its own check.
- These images come from a [second pass](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonClipMatrixTest.cpp). The requests completed a frame later. Compare the [two samples in each sidecar](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ClipMatrixReportWriter.cpp) before matching a pose to pixels. The two landing shots differ in time.
- The default camera stayed 73 cm above the actor through crouch-run, median 44.41 cm above the source head joint. `Sprint_MaxDown` peaked at 500 cm/s. [The test can write speed directly](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonClipMatrixTest.cpp). A phase name alone cannot prove sprint input or actual touchdown.
- Measured component Z dropped from 162.65 to 134.65 cm between Default frames 3310 and 3311, and rose 28 cm between 3791 and 3792. Baseline shows the same steps at 3361/3362 and 3818/3819. These are existing component samples. The final player view and proposed stance motion still need measurement.
- All 72 Default ray hits were on `spine_05`. Of 607 Baseline hits, 418 were on the `head` bone and 130 on `spine_05`. [The ray test](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ClipMatrixSampler.cpp) uses a 25 cm spine sphere and 8 cm for other bones. A head bone on LocalBody does not prove that the separate Head mesh rendered.

### Runner failure

`Saved/Logs/Alis-backup-2026.12.22-07.43.03.log` (Default) and `Saved/Logs/Alis.log`
(Baseline at capture, rotates) show one exact start and one failed completion each.
The [character wrapper](../../../scripts/ue/test/character/capture_parity.ps1) also demands a persistent-editor
message. [Module startup](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/ProjectIntegrationTestsModule.cpp)
returns without a session and the observed readiness line comes from `LogAutomationCommandLine`.
[Invalid evidence returns 2](../../../scripts/ue/test/unit/test_census.ps1#L146-L179), printed as "No tests found".
The matrix generates its [own timestamp](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonClipMatrixTest.cpp)
outside the wrapper's five parity artifact checks. Both issues prevent reliable automated acceptance.

### Completed work rechecked

Searched all 48 files in `todo/01_done` and recovered the older gameplay, systems and test
records with `git grep -inE 'LocalBody|WorldBody|CCDIK|ClipMatrix|camera.*neck' 669517da0c^ -- todo/01_done`.
Read the historical files with `git show 669517da0c^:todo/01_done/gameplay/camera_debug_idle_height.md`
or substitute the relevant filename. The archived `fp_body_system`, `camera_debug_idle_height`, `camera_behind_neck_fix` and
`fix_fp_body_clipping` document framing attempts, an unresolved height check, exposed neck
and pending arm verification. The assembly record removed root drift compensation.
The April crash record explains the CCDIK limit-array guard. The September dependency
closure retained the fixed Hero and left correction unresolved. The [retarget architecture](../../../Plugins/Resources/ProjectAnimation/README.md#world-body-retargeting)
from December (`318b2e80a6`) supersedes the older asset paths.

The June Shipping report (B and H, `git show 669517da0c^:todo/02_backlog/gameplay/30.06.26_playtest_report.md`)
and July triage identify the brown door, panel seam, stairs with broken furniture and bicycle
entrance control. Current wall leakage, stair trails, remote pose and wrist directions remain unverified.

Recounted the September 21 summaries in the same directory. Same column meanings as above.

| Run / strategy | Failed phases | Samples | Intrusion | Ray | Proxy | Source head stretch | Source neck gap | Corrected chain errors | Folds |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 065614 Disabled | 12/15 | 2918 | 20 | 554 | 395 | 1617 | 1881 | 1 | 1 |
| 065753 TransitionGuard | 12/15 | 2906 | 0 | 0 | 0 | 1504 | 1819 | 2 | 131 |
| 070404 AngleClamp | 12/15 | 3029 | 0 | 388 | 372 | 1597 | 1892 | 1672 | 1684 |
| 070535 ChainIK | 14/15 | 3043 | 14 | 75 | 31 | 1587 | 1894 | 2862 | 2906 |

September 18 default runs 183310, 184144 and 201755 failed 14, 14 and 15 phases.
The claim that a clean intersection count settles the choice is refuted by TransitionGuard
and the fresh crouch replay. Disabling correction alone reopens the neck.

## Current architecture and source of truth

Follow the [Hero overview](../../../docs/animation/README.md#first-person-hero)
for current ownership and the [capture guide](../../../docs/testing/character_parity.md#first-person-captures)
for reproduction. The [interaction resolver](../../../Plugins/Gameplay/ProjectInteraction/Source/ProjectInteraction/Private/InteractionTargetResolver.cpp)
uses the camera manager locally. Check Q1 against the actual target and blocker.

## Problem and root cause

**Clearance (D3).** [Capsule radius and half-heights](../../../Plugins/Gameplay/ProjectCharacter/Source/ProjectCharacter/Private/DefinitionCharacter.cpp#L63-L113)
are 23 and 88/60 cm. Camera `(23,0,73)` consumes the full forward radius. For an ideal tangent
wall the [5 cm near plane](../../../Config/DefaultEngine.ini#L84) starts beyond the surface at level head-on contact.
The rounded cap matters too. Signed interior clearance for an upright capsule is
`R - hypot(horizontalOffset, max(0, abs(Z) - (halfHeight - R)))`. The nominal origin is
1.35 cm outside standing and 13 cm above the crouched top. An X-only fix cannot protect a low ceiling.
Actual collision separation, projection, surface thickness and seams still need a contact test.

**Trial measurements.** [The matrix](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonClipMatrixTest.cpp)
loads two fixed JSON offsets. [The sampler](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ClipMatrixSampler.cpp)
reconstructs the desired neck from the observed camera and that fixed offset. The expected
height also stays fixed. A live stance or compensation trial can therefore be scored against
the wrong target. [Summary `capsuleRadiusCm`](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonClipMatrixTest.cpp)
is the 18 cm upper-torso proxy. The movement capsule has its own radius and half-height.

**Shadow and head (D4).** [Spawn flags](../../../Plugins/Resources/ProjectObject/Source/ProjectObject/Private/Spawning/ObjectSpawnUtility.cpp)
assign `FirstPerson` to Head even with `SkipOwner`. UE 5.9 `Runtime/Engine/Private/PrimitiveSceneProxyDesc.cpp`
maps that flag into `FPrimitiveSceneProxy` (`PrimitiveSceneProxy.cpp`), which disables ordinary
static and dynamic scene shadows. The component's hidden-shadow flag cannot restore them.
This explains the missing head silhouette. Separately, a simulated pawn can return before
`SetLeaderPoseComponent`. Attachment alone gives no proof of head bone propagation.

**Pose (D6).** [ChainIK](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyCorrectionChainIK.cpp)
replaces neck translation, then aims its parent `spine_05` at the same target. This changes
the segment length and permits subsequent parent motion to displace the neck. Two Bone IK
gets hand and elbow positions and [keeps relative rotation](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-blueprint-two-bone-ik-in-unreal-engine).
World hand orientation remains unconstrained. UE `UAnimInstance::UpdateAnimation` calls proxy
`PreUpdate` before `NativeUpdateAnimation` writes the next targets. `FAnimNode_CopyPoseFromMesh::PreUpdate`
snapshots the source. Check target age against the copied pose before blaming the solver.
An orientation error, one-update mismatch on screen or bad world retarget remains a hypothesis.

**Invalid input is a separate defect.** [Proxy PreUpdate](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyAnimInstance.cpp)
zeros common yaw and sends empty data when off or invalid. [ChainIK neck update](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyCorrectionChainIK.cpp),
[AngleClamp](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyCorrectionAngleClamp.cpp)
and [TransitionGuard](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyCorrectionTransitionGuard.cpp)
all leave a component-space neck replacement at weight 1 even when translation was never
written or is stale. UE `FAnimNode_ModifyBone` starts at zero translation. The [producer](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyAnimInstance.cpp)
can return without clearing the previous data when disabled or awaiting mode reinitialization.
It can also mark a pawn-view fallback valid when the camera is absent. This establishes
an unsafe control path. The earlier runs did not log validity at consumption, so they cannot
attribute steady-state stretching to this defect.

[LocalBody_Raw](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonClipMatrixTest.cpp)
only attempts to disable spine lock and [has no registered test](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonClipMatrixTest.cpp).
[Mode override](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonClipMatrixTest.cpp)
can mark a mode applied without a supported property and starts sampling before deferred
reinitialization is proven. Neither this flag nor a Disabled label proves pure CopyPose.

**Measurement limits.** [Current bones and thresholds](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ClipMatrixTypes.h)
stop at upper arms. The [phase verdict](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ClipMatrixSampler.cpp)
includes source-to-camera distances. These are alignment proxies. Measure anatomical stretch separately.
Local IK cannot move that source. [CleanPath B/C](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/CharacterCleanPathIsolationTest.cpp#L1773-L1828)
substitute the driver asset and add tick prerequisites. [Restore](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/CharacterCleanPathIsolationTest.cpp#L688-L708)
does not remove those prerequisites. Use fresh, untouched Hero for timing and appearance.

**Stair trails.** [Project settings](../../../Config/DefaultEngine.ini#L117-L163) express TSR intent
and disable default blur. Both December logs report `r.DefaultFeature.AntiAliasing` as a dummy
variable and `r.MotionBlurQuality:0`. Installed UE 5.9 `Engine/Private/SceneView.cpp` registers
`r.AntiAliasingMethod` with default 4 (TSR). Check the resolved view method, upscaler,
blur amount and quality during descent. These logs do not establish the Shipping trail's cause.

## Decision

### Premise / KISS gate

For D1 and D3-D6, keep one eye position owned by DefinitionCharacter, one animated world
source with a head and one owner-only presentation copy (A1). The copy permits independent
neckline treatment while preserving the player's actual outline for others. Fix world/head
classification and binding separately from view placement. Fit a small stance-dependent
offset inside the live capsule first. Then minimize local correction against the exposed-neck
control. Drop exact head-bone bob and unconditional neck pinning as design requirements.

| Option | Added and removed parts | Selection rule |
|---|---|---|
| Fixed Hero offset only | Zero new lifecycle or queries, retains one authored vector | Reference trial. A single Z low enough to fit crouch costs standing eye height. Reject if either stance fails. |
| Stance fit + native render roles (preferred) | One offset calculation at existing view/stance changes, zero traces. Remove the Head special case and duplicate flag writes. Retire unnecessary active IK work only after comparison. | Use the actual capsule and existing camera. No predictive obstacle response. Keep all four modes callable for diagnosis. |
| Native collision response | One spring arm component and sweep, or one bounded sphere sweep in the existing view owner if the arm cannot meet the contract. Replaces fixed-only clearance. | Only if an otherwise acceptable inset fails a supported blocker. Check immediate inward response, initial overlap, corners, safe recovery and transition cost. |
| Camera stack or tracked skull | Adds rig evaluation, blending or bone timing and stabilization, replacing the root view | No multi-mode requirement. Skull tracking also couples motion to pose. Reject for this slice. |

[UE 5.9 first-person rendering](https://dev.epicgames.com/documentation/en-us/unreal-engine/first-person-rendering)
supports `FirstPerson` locally and `WorldSpaceRepresentation` for WorldBody and Head.
Prefer that pair on the [configured deferred VSM route](../../../Config/DefaultEngine.ini#L98-L134).
Verify `HasFirstPersonGBufferBit`, `r.FirstPerson.Shadow.Virtual.Clipmap`, light and quality settings.
The world proxy forces owner hiding and clears hidden-shadow casting for its special path.
Compare ordinary `None` plus `SkipOwner` and hidden shadows on both world parts if the native
pair fails a supported route. Select one proven policy. [5.9 contact shadow fixes](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-5-9-release-notes)
do not restore the world silhouette. `UCameraComponent::GetCameraView` leaves separate scale
and FOV disabled by default. Keep neutral projection first. GPU scaling cannot move the eye
or fix a skeleton. Test it only for remaining visual overlap, checking foot contact and reach.

The [Lyra third-person sample mirror](https://github.com/uniglos/LyraLevelDev/blob/main/Source/LyraGame/Camera/LyraCameraMode_ThirdPerson.cpp)
sweeps from a safe point and supports predictive probes. Borrow the safe origin if needed.
Installed `USpringArmComponent::UpdateDesiredArmLocation` skips collision at zero length.
Gameplay Cameras' `UCollisionPushCameraNode` needs rig evaluation and `UFirstPersonCameraNode`
sets render parameters. Neither justifies migrating the current camera for a single view.

**Who corrects contact.** Trace the first bad transform. A bad source clip belongs to animation
content. A demonstrated mapping error belongs to the [retarget profile](../../../Plugins/Resources/ProjectObject/docs/layer_contract.md#hero-retargeting).
When a sound swing crosses a nearby wall, first reduce or redirect the swing or reach in
the shared WorldBody pose before Head and LocalBody consume it. Keep scene-dependent work
in the existing gameplay animation path, outside the reusable retarget asset. Verify the
same obstacle and animation phase from both clients. LocalBody owns only residual owner-view
framing. Neither camera scaling nor local IK changes the world shadow or gameplay reach.

If simultaneous torso and hand constraints defeat the simpler correction, compare one
bounded [UE Full Body IK trial](https://dev.epicgames.com/documentation/en-us/unreal-engine/ik-rig-solvers-in-unreal-engine)
at the failing layer against the best simpler result. Start from the input pose, disable
stretch, limit iterations, and check lower-body transforms and foot contacts independently.
Compare both wrists, elbow planes, reach, neckline, stability and CPU cost. Keep only a
demonstrated improvement. This trial adds no permanent strategy or animation runtime migration.

## Required invariants

1. D3-D4 apply at spawn, after possession changes and throughout stance transitions. Preserve movement, visible hands, feet, world animation and the NPC path. No pose-to-camera feedback or second camera writer.
2. Keep the [focus and authority contract](../../../Plugins/Gameplay/ProjectInteraction/README.md#targeting). No new visibility, focus or interaction through a solid barrier. Preserve the actor/component pair and server reach checks.
3. Preserve the [adapter boundaries and failure history](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#policy-ownership). No extra bone hiding, global near-plane change or pitch restriction. Keep CCDIK limits populated in Shipping. Installed `AnimationCore/Private/CCDIK.cpp` still indexes them before checking enablement.
4. Preserve all 15 phases, four strategies, historical thresholds and reporting by failure category. Apply the [mode-specific verdict](../../../docs/testing/character_parity.md#matrix-evidence) validated against the raw and corrected controls. Missing evidence invalidates the run. Image review and geometric checks are both required.
5. A disabled or invalid correction must pass its incoming transforms through unchanged. Unexpected missing inputs still invalidate acceptance. Preserve source, lower-body and world motion outside the intended correction.

## Implementation tasks

- [x] **Correct the three validation defects.** See the [regression results](#validation-review-and-development-decision).
- **Transferred under D11.** City17 stance contact remains unresolved. Both 19-phase matrices retain their contact gates.

### Original investigation checklist

These were the proposed trials. The evidence above records which ran and
which were superseded. Only the scoped outcome above is closed.

- [x] **Make results trustworthy first.** Reproduce the marker failure with a successful cold-test fixture and both failed logs. In the character wrapper require actual module readiness for standalone, exact census and fresh per-run artifacts. Use a module startup signal if existing logs cannot prove readiness. Keep the [shared census](../../../scripts/ue/test/unit/test_census.ps1) strict. Distinguish invalid evidence from no discovery. Propagate the capture ID into the matrix and verify writes, phase coverage and replay pairs even on failure. Keep the generation skip below. The [default preflight](../../../scripts/ue/test/character/capture_parity.ps1) force-stops unrelated editors.
- **Add the fast evidence cases below before product edits.** Extend the existing character test module and [ClipMatrix sampler](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ClipMatrixSampler.cpp) with focused sibling cases. Reuse its map, movement inputs and report writer. Spawn and remove test-only blockers, calibrated scale references and light/receiver. Avoid a second runner or permanent map. Record current red cases and rejected controls.
- **Establish raw pose and recovery.** Run the four comparisons below. Start replacement weights at zero in all three correcting strategies. Gate each on the current valid frame and its own finite inputs. Clear stale state on disable, source loss, mode switch and reinitialization. Verify the first recovered output before proceeding.
- [x] **Check evaluation order.** On an untouched Hero verify WorldBody finishes before LocalBody copies the intended pose. If missing, use a [component tick prerequisite](https://dev.epicgames.com/documentation/en-us/unreal-engine/working-with-modular-characters-in-unreal-engine) at source binding. Remove only the owned dependency on replacement or teardown. Separately align target production with consumption. Ordering sibling ticks alone cannot repair stale data inside the proxy.
- **Repair D4 in isolation.** Centralize primitive classification in the [visibility policy](../../../Plugins/Resources/ProjectObject/docs/layer_contract.md) for explicit first-person roles. Bind Head to WorldBody at assembly readiness for every rendered Hero before the local-control check. Install and remove local animation as ownership changes. Reconcile current control at Ready and on pawn controller change or restart using existing UE notifications. Exercise takeover after the [30 retries](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Public/LocalFirstPersonCapability.h) at 0.1 s, loss, re-possession, replacement and teardown. No recurring polling or global Head rule. Verify [GrandPa](../../../Plugins/Resources/ProjectObject/Content/Human/GrandPa/GrandPa.json) stays unaffected.
- **Isolate D3.** Run the [controlled view trials](#camera-trials) without persisting overrides. Measure floor-to-eye and eye-to-face distances on the actual world mesh at rest, walking and crouching. Keep the standing reference authored. Select the smallest change that passes geometry and motion review.
- **Separate pose from view (D6).** Recompare the shared pose, pure copy, yaw and each strategy at the selected view. Remove competing neck pin and parent goal from the active path if stretching persists. For an exposed cut edge alone try a local neckline finish on the copied pose first. Use bounded length-preserving correction only for a remaining defect. Preserve intended wrist orientation and elbow plane. Route physical contact by the first failing layer above.
- [x] **Repair owner framing (D7).** Keep the camera, align the copied torso and preserve arm directions. Check the [rendered motion sequence](#owner-framing-follow-up) for the exposed edge and missing body. Retain the independent matrix verdict.
- **Review and promote.** Record the smallest passing combination, rejected options, frame cost, animation work and trace count. If no candidate meets the unchanged contract, report the exact failing frames and seek review before changing acceptance. Update the owners below, rerun final evidence and inspect the scoped diff.

## Test-first and verification plan

### Camera trials

Replay identical motion with fixed lens, light and strategy. Carry the same inputs and trial ID through
[measurement](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonClipMatrixTest.cpp)
and [replay](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonClipMatrixTest.cpp).
Record authored offsets, loaded generated view, independently expected trial values and observed
outputs separately. Compute expectations from frozen inputs and the fixture's stance and actor
transform. Compare the camera and consumed target in component and world space with the
expected values. Log validity and update ID. Score final neck anatomy separately, without
requiring a pin to the target. Never infer the expected target from the camera or neck
being scored. Inject one wrong offset in each pass separately and require rejection.

| Trial (cm, actor axes) | Camera | Neck offset | Expected target |
|---|---:|---:|---:|
| Current X | 23 | -24.19 | -1.19 |
| Inset X alone | 11 | -24.19 | -13.19 |
| Inset X, hold target | 11 | -12.19 | -1.19 |
| Current Z in either stance | 73 | -17.24 | 55.76 |
| Crouched Z alone | 45 | -17.24 | 27.76 |
| Crouched Z, hold target | 45 | +10.76 | 55.76 |

Change one axis at a time. For a held target subtract the intended eye displacement from
the neck offset at the same stance and actor transform. These are test inputs only.
For A2, a 90 degree horizontal,
16:9 projection with 5 cm near distance has a near-corner radius of
`sqrt(5^2 + 5^2 + 2.8125^2) = 7.61 cm`. The combined trial `X=11, Y=0, Z=half-height - 15`
leaves 1.79 cm inside both nominal capsules after this conservative allowance. Recompute
from the final projection at each supported aspect.

With the base fixed the current nominal eye goes from 161 to 133 cm. In the combined trial
it goes from 161 to 105 cm as center and offset each fall 28 cm. Instant changes can drop the eye
56 cm in one frame. At X=11 the fully contained 7.61 cm sphere allows at most
`60 + (60 - 23) + sqrt((23 - 7.61)^2 - 11^2) = 107.76 cm` on the first crouched frame.
Clamping a delayed eye to that new capsule still forces at least 53.24 cm of immediate travel.
If this fails comfort review, test a bounded sweep from a safe origin to the smoothed eye.
Only allow motion beyond the capsule with verified clearance for the entire near plane.
Honor Pawn blockers even if Camera is ignored. Never smooth through a blocker.
Log per-frame world Z, delta time, peak step, velocity and settling from both directions,
including interrupted crouch, blocked stand and release. A rejected stand must not lift the eye.

### Red evidence

The focused test IDs below are registered in the integration module. Observe each guard reject the defect or a controlled bad
fixture before relying on it. Use one short rendered sequence per failing behavior during iteration.
Time startup and measured work separately. Reserve full replays for comparisons and final acceptance.
Keep the fast path to one spawn and one pass per exact test. Capture a small set of matched
frames at contact, worst deformation and recovery. Run the two-client check separately at acceptance.

| Case and evidence type | Red or negative control | Required green evidence |
|---|---|---|
| Runner and coverage, permanent | Missing module signal, wrong ID, duplicate, skipped mesh, absent phase or stale image. Substitute DriverBody, unbind the source, remove one required bone, drop a sample and inject a nonfinite transform separately. | Reject each even with zero failures. Valid fixture passes. A genuine failed test stays identified with its artifacts. |
| `ViewContact`, permanent + rendered | Walk the real Hero into an opaque thin wall, inside corner, closed door and low lintel. Verify blocked movement first. Expose a high-contrast marker behind the surface with an intentionally bad near corner. | At head-on and oblique contact, turn, strafe both ways, crouch and attempt to stand. Eye and near rectangle remain on the safe side throughout, no exposed marker. Open door or real gap reveals it. Test a blocker that blocks Pawn but ignores Camera. |
| `ViewContact`, interaction | Place separate targets in front of and behind a closed door. Compare both builds at the Q1 boundary below. | Door remains usable. No new focus or activation through the door. Open-door reachable target works. Isolate any existing bypass. |
| `BodyPresentation`, permanent + reviewer | Reproduce the cut neck, missing crouch body and truncated shadow. Deliberately omit the shadow head, enable local head, duplicate the caster or break the remote leader. | Review owner, lit side/front observer and floor shadow at matched poses. Local exterior, hands and expected legs stay in frame looking down. No interior, stump or floating feet. One complete shadow tracks the world head and body. Confirm on an independently controlled second local test client with a simulated proxy. |
| `PoseDirections`, permanent + reviewer | Reproduce idle and crouch chain errors. Rotate one wrist at fixed position, flip an elbow and delay a source sample as independent controls. | Catch each perturbation. Compare both limbs to reviewed reference motion with the angle protocol below. Check silhouettes and surface clearance during contact and reach. |
| Perspective and motion, reviewer | Record level, intermediate and maximum down/up views, turns, acceleration, real sprint-stop, jump through actual landing, crouch-run and stairs. Include a deliberately low or bobbing comparison. | Matched clips against scale marks, door handle and horizon show natural eye height, clear forward view, smooth transitions, no sudden roll, lag, hand reversal or persistent duplicate silhouette. Check normal and wide aspects at the same lens policy. |

**Measurement contract.** Capture build and asset identity, RHI, effective temporal settings, frame
time, input, speed, gait, stance, movement mode, capsule, component, manager and final rendered
view on the same frame. Use actual projection corners and signed distance to the finite solid faces
including edges. Check marker pixels independently. Reconcile collision and render surfaces.
Capture arm skin against the plane from an external angle as well as local depth and joint distances.
A bone sphere is a proxy for skin. Require no hand, forearm or elbow passing through the solid during
left/right wall strafes and door use. Compare owner, observer and shadow at the same swing
and handle contact on both sides. Separate contact, actual penetration and near clipping.

Record expected, evaluated, excluded and missing samples per phase and metric. Require complete
eligible coverage of camera, source and local spine, neck, head, clavicles and sampled limbs.
Record pitch exclusions explicitly. Fail on missing identities, fallback [JSON values](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ClipMatrix/ClipMatrixHelpers.h),
wrong strategy after reinitialization, missing transitions or zero required coverage.
[Source name lookup](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyAnimInstance.cpp)
can return a candidate. Verify the actual CopyPose binding and consumed pose after initialization.

**PoseDirections.** Compare the consumed WorldBody pose, pure CopyPose, copy with shared yaw
only, then yaw plus the evaluated strategy. Match common required bones at the same LOD in
one space and update. Require raw equivalence within a fixed numerical tolerance. Include
nonzero yaw to distinguish the controls. Keep TransitionGuard as a comparison for hand motion.
Log source identity, frame and update IDs at world finalization, copy capture, target creation
and consumption, mode initialization and evaluation. Record validity, weights and final transforms.
Exclude pending mode changes from steady-state scores and inspect the transition frames separately.

Start invalid, then send valid A, invalid and distinct valid B. Repeat across disable/enable,
mode reinitialization and source replacement. Remove the camera and invalidate the hand inputs
separately. Check each affected node's output against its input while invalid, then against B
on the first recovered frame. Reject a zero or stale replacement, a fallback counted as a real
camera, and any raw comparison with a missing source.

**BodyPresentation.** Pair a reviewed exterior shirt view with a deliberately exposed neckline
at matched pose, lens and light. If the good view trips the spine proxy, keep the failure and
bring both images and measurements to review before changing the rule. Repeat the same turn
and crouch under outdoor directional light and an indoor shadow-casting lamp. Check owner
continuity, moving remote Head and one connected scene shadow with head and planted feet.
Score owner self-shadow separately with effective `r.FirstPerson.SelfShadow` and
`r.FirstPerson.SelfShadow.LightTypes` settings.
If hardware ray-traced reflections are active, verify the path with the character outside the
screen-space source and require one complete world character without a local duplicate.
Record inactive paths as untested.

**Angles.** Use [Rewind Debugger](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-rewind-debugger-in-unreal-engine)
and [Animation Insights](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-insights-in-unreal-engine)
for suspicious frames. [Local debug draw](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyDebug.cpp#L14-L34)
and `project.character.capture` help locate the frame. Record final transforms for the same
source/local bones in one actor frame. Use calibrated left/right reference axes, never raw Euler
differences across skeletons. Measure neck-to-spine length, head forward/up versus torso and
view, shoulder-elbow-wrist flexion, bend plane, wrist position error in cm, hand quaternion
angular distance, palm normal and finger direction in degrees. Flag near-straight singularities.
Report median, p95, maximum and worst frame by side and movement, plus frame-to-frame angular
speed. Sample idle, yaw, walk, both strafes, sprint-stop, crouch, takeoff, landing and stair descent.
For deliberate contact compare to the handle/surface target. Freeze tolerances from
reviewed good motion and measurement noise before tuning. Preserve the existing chain thresholds.

**Interaction boundary (Q1, A3).** [The resolver](../../../Plugins/Gameplay/ProjectInteraction/Source/ProjectInteraction/Private/InteractionTargetResolver.cpp#L445-L468)
checks line of sight only above the short radius (default 60 cm). [The existing test](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/InteractionTargetResolverIntegrationTests.cpp#L973-L1050)
expects a blocked target centered 45 cm ahead to win. Replay identical world placements on
both builds, covering just below, exactly at and just above the threshold. Log the effective
radius, [view origin to resolved point distance](../../../Plugins/Gameplay/ProjectInteraction/Source/ProjectInteraction/Private/InteractionTargetResolver.cpp#L379),
line-of-sight branch, focused actor and component, dispatch and server result. Preserve
[server ownership, registration and reach checks](../../../Plugins/Gameplay/ProjectInteraction/Source/ProjectInteraction/Private/InteractionComponent.cpp#L650-L692)
on the supplied selection without resolving from another view.

### Green evidence

After approval, follow the [session rules](../../../docs/testing/automation.md#plan-the-editor-batch).
Build changed C++ with `.\scripts\ue\standalone\build.ps1`. For authored definition changes use
[the generation workflow](../../../scripts/git/mirror/README.md#L209-L259) (`make generate-json`), review
the asset and manifest diff, then run `make check-generated-json` before using prebuilt assets.
Use the [character runner](../../../scripts/ue/test/character/capture_parity.ps1) in an exclusive rendered
game slot. Run commands separately with one exact ID. First two reproduce this investigation.

```powershell
.\scripts\ue\test\character\capture_parity.ps1 -SkipDefinitionGeneration -TestFilter ProjectIntegrationTests.Character.FirstPerson.ClipMatrix.Default -TimeoutSeconds 600
.\scripts\ue\test\character\capture_parity.ps1 -SkipDefinitionGeneration -TestFilter ProjectIntegrationTests.Character.FirstPerson.ClipMatrix.Baseline -TimeoutSeconds 600
```

For focused work replace the full ID with one focused case, `ProjectIntegrationTests.Character.FirstPerson.ViewContact`,
`ProjectIntegrationTests.Character.FirstPerson.BodyPresentation` or `ProjectIntegrationTests.Character.FirstPerson.PoseDirections`.
Existing `ProjectIntegrationTests.Character.FirstPerson.ClipMatrix.SprintStopOnly` narrows the movement sequence.

- Rerun the same defaults and controls. For correction selection also run [each other mode](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/FirstPersonClipMatrixTest.cpp) separately by replacing `Baseline` with `FilterV1`, `AngleClamp` or `ChainIK`. Require 15/15 on production Default and its selected mode, retain failures of diagnostic controls.
- With the same wrapper run `ProjectIntegrationTests.Character.Parity.CameraYawTimeline` (600 s) for turn propagation and `ProjectIntegrationTests.Character.Parity.CleanPathIsolationMatrix` (900 s) for layer diagnosis. Inspect the matching `Saved/Validation/CharacterDebug/` summaries and timelines. Verify unmodified assets independently.
- For interaction run `.\scripts\ue\test\unit\iterate.ps1 -TestFilter ProjectIntegrationTests.Interaction.Targeting.VisibleCandidateBeatsOccludedCenteredCandidate` and repeat with `ShortCircuitBypassesLosButNotAim` replacing the last segment.
- Verify the [Win64 Shipping build](../../../docs/build/packaging_guide.md) through normal gameplay. Replay the June landmarks and control at matched speed, lighting and settings. Compare consecutive hand silhouettes and pose history during descent and after stopping. Vary one temporal effect at a time for diagnosis, restore Shipping settings for proof. Report inaccessible locations and missing multiplayer evidence explicitly.

## Documentation plan

[Character design](../../../Plugins/Gameplay/ProjectCharacter/docs/design.md) owns eye placement and view consumers.
Update the existing layer contract's Head classification, [skeletal capabilities](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md)
for binding lifetime, pose timing and invalid inputs, and [character parity](../../../docs/testing/character_parity.md)
for trial inputs, raw controls, runner and artifact limits. Point the capability test section there for commands.
Keep [retarget ownership](../../../Plugins/Resources/ProjectAnimation/README.md#world-body-retargeting) separate.
No new router, duplicate tuning table or stable link to this task.

## Rollout and rollback

Compare reversible test overrides first. Restore mesh, pose, tick dependencies, view and lighting
between trials. Keep the last accepted settings until the combined candidate passes. On regression
restore the matching view, presentation policy, pose settings and generated assets together.

## Original completion criteria

Review D1-D6 against the same-build numeric results, paired images, motion sequences, real
observer and Shipping evidence. Require validated runner success for required positives, expected
control failures, resolved acceptance conflicts, updated owners and a scoped diff. Include
contact and stance transitions, first-frame recovery, both lighting cases and two-client proof.
No wall, hand angle or remote claim can be closed from the flat-map totals.

## Review record

### 2026-12-21 - Camera and animation scope

D1 and D2 added. Rechecked four historical summaries, two landing images and the idle transform. No current reproduction or production change yet.

### 2026-12-21 - Measurement review

Rechecked source lookup, conditional sampling and the historical end snapshots.
Added acceptance requirements for measurement validity. The historical totals remain observations.

### 2026-12-22 - Fit, visibility and pose investigation

D3-D6, Q1 and A2-A3 added. Rechecked history, engine code and current artifacts. Two exact
offscreen failures exposed separate presentation and reporting problems. No product changes.
Review the proposed implementation before starting it.

### 2026-12-22 - Camera and pose review

Rechecked both reviews against the local revision and the two saved timelines. Extended
invalid-input coverage to all three correcting strategies and separated measured camera steps
from proposed travel. Preserved D1-D6, Q1, the runner and the matrix thresholds. No new
Unreal run or production change. The implementation candidate is recorded above.

### 2026-12-23 - Validation and scope closure

The gait, selection and contact controls exposed incorrect evidence.
The [validation review](#validation-review-and-development-decision)
records the reruns. D11 closes the camera work and preserves the failed
contact verdict for the separate investigation. No release sign-off.
