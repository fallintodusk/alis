# Skeletal Capabilities Architecture

This plugin connects movement and the [character view](../../ProjectCharacter/docs/design.md#first-person-eye)
to skeletal animation. The [Hero overview](../../../../docs/animation/README.md#first-person-hero)
links the owners of the complete first-person path.

## Contents

[Adapters](#adapters) | [Motion Matching](#motionmatching-adapter-flow) |
[World presentation and contact](#world-presentation) |
[Copy source](#localbodyaniminstance) | [Owner correction](#localbody-first-person-correction) |
[Diagnosis](#diagnosing-pose-errors)

---

## Adapters

Both adapters use the [shared registry and lifecycle](../../../Systems/ProjectSkeletalAssembly/docs/architecture.md#one-registry-model).
Keeping the [animation dependencies](../Source/ProjectSkeletalCapabilities/ProjectSkeletalCapabilities.Build.cs)
here lets generic object capabilities work without the animation stack.

- [MotionMatching](#motionmatching-adapter-flow) feeds movement and aim to DriverBody.
- [LocalFirstPerson](#world-presentation) maintains world followers, visual
  arm contact and the local player's animation instance.

## MotionMatching Adapter Flow

Once the assembly is ready, [MotionMatching](../Source/ProjectSkeletalCapabilities/Private/MotionMatchingCapability.cpp)
installs the post-process bridge on DriverBody. The sample graph can clear
`CharacterProperties` during its primary update. The bridge caches the
reflected fields, requests thread-safe update and writes the movement data
before that graph consumes it. When replacing the graph, verify the fields
and timing with [CameraYawTimeline](../../../../docs/testing/character_parity.md#camerayawtimeline-matrix-13-phases).

The [bridge](../Source/ProjectSkeletalCapabilities/Private/MotionMatchingBridgeAnimInstance.cpp)
feeds actor orientation as movement intent and uses control rotation for local aim
or base aim for a remote pawn. Strafe and aim requests let the sample graph select
turn-in-place motion. Stance and crouch intent follow the actual movement state.
Map [character gait](../../ProjectCharacter/docs/design.md#first-person-eye)
to the sample's Walk, Run and Sprint values and matching input requests.
Use the forward sprint bank only when forward motion dominates lateral
motion and the pawn is standing. Prefer acceleration, then velocity.
Pawns without gait intent default to Run. The first grounded update after
a falling descent carries `JustLanded` and the last airborne velocity.
Subsequent updates clear both. The velocity is a sample before touchdown,
not an impact impulse. See Epic's [sample graph](https://dev.epicgames.com/documentation/unreal-engine/game-animation-sample-project-in-unreal-engine)
and the [selection trace](../../../../docs/testing/character_parity.md#matrix-evidence).
Camera yaw can reach its target before the selected turn completes.

### Sample AnimBP Console Variables

`SandboxCharacter_CMC_ABP`, set as `animClass` by the ProjectObject human
definitions, reads console variables by name through Blueprint
`GetConsoleVariable*Value` nodes; a missing name logs a warning and reads as 0.
This plugin supplies those names as part of the sample contract. Names read only
by sample assets ALIS does not use, such as the sample characters' traversal and
foley components, are not declared. The `DDCvar.*` names are Data Driven CVars in
`Config/Engine.ini`, each defaulting to 0, so they silence the warnings without
changing what a missing name reads. Every build registers them, including builds
without the sample content, where nothing reads them. The AnimBP also reads one
engine-owned name, `a.AnimNode.OffsetRootBone.Enable`, from the AnimationWarping
plugin, which compiles it out of Shipping and Test builds; this module registers
it there only (`Private/GASPConsoleVariables.cpp`, with the engine's default of
1), so those builds behave like Development. The regression test checks the
`DDCvar.*` names in every build and the engine-owned name only when the sample
content is mounted:
`Project.Gameplay.SkeletalCapabilities.MotionMatching.SampleConsoleVariablesRegistered`.

---

## World presentation

The [mesh policy](../../../Resources/ProjectObject/docs/layer_contract.md#skeletal-assembly-extensions)
assigns render roles. At Ready, [LocalFirstPerson](../Source/ProjectSkeletalCapabilities/Private/LocalFirstPersonCapability.cpp)
binds Head to WorldBody on every rendered Hero.
The controller and pawn restart notifications reconcile ownership even after a long delay.
Only a locally controlled player needs the LocalBody animation and its WorldBody tick
prerequisite. On replacement, loss or teardown the adapter releases what it installed.
The world head and shared contact remain active when local control ends.

The [visual component](../../ProjectObjectCapabilities/Source/ProjectObjectCapabilities/Public/ProjectVisualBodyMeshComponent.h)
offers a callback before it publishes a new non-physics pose. The
[arm contact adjustment](../Source/ProjectSkeletalCapabilities/Private/VisualBodyContact.cpp)
sweeps from the torso to each elbow and wrist against Pawn blockers. Use one
seventh of the upper arm and forearm lengths added together as the sphere
radius. This approximates the reviewed Hero envelope and stays constant as
the elbow bends. Both the sweep and the rotation use that radius. A single
shoulder rotation preserves both segment lengths, elbow flexion and relative
wrist rotation. LocalBody copies the result. A turn can put a copied hand
through a wall, so the callback checks changed owner arms again. An unchanged
copy on the same asset skips that check.

Each arm needs two sphere sweeps in free space. On contact, retain the blocking
planes and recheck both joints after rotating. A second wall may have been
hidden behind the first hit. The limit is four passes per arm, including
confirmation. If the origin overlaps a blocker or the limit is exhausted,
keep the input pose and log the unresolved contact at Verbose. This fallback
can leave penetration. The [corner test](../Source/ProjectSkeletalCapabilities/Private/Tests/VisualArmContactTest.cpp)
covers both walls, free motion and failure handling. The
[contact probes](../../../../docs/testing/character_parity.md#descending-eye)
report callback cost and fail on initial overlaps or unresolved contact.

Arm rotation alone can leave a boot, knee or fingertip through a wall.
The [stance check](../Source/ProjectSkeletalCapabilities/Private/VisualStanceContact.cpp)
uses ankle-to-ball length for the toe and knee, arm radius for the elbow,
wrist and middle finger, and neck-to-head length for the world head.
Skip supports inside the capsule. One box overlap rejects open space.
For vertical blockers sweep horizontally from the capsule axis, keeping
the sweep height on its cylindrical section. Translate the pose in the
horizontal plane and recheck all supports. Apply the offset only after
confirmation within three passes. Keep the two capsule footprints overlapping.
Reject a rear push that would carry the chest forward past the capsule
center or push an already leading chest farther forward. An unresolved
result leaves the translation unapplied and fails contact acceptance.
A zero offset also occurs in free space. Use
[the fit result](../Source/ProjectSkeletalCapabilities/Private/VisualStanceContact.h)
to distinguish the two. A blocked start, a rejected shift or a missing
confirmation can all leave the pose unresolved.

WorldBody passes its result to the owner before the local turn. If that
turn moves the feet, test the turned toes and knees before fitting the
torso. Apply the same translation to the rotated root and torso pivot.
The final arm pass never moves the root. This preserves bone lengths and
foot height.
The [turn matrix](../../../../docs/testing/character_parity.md#crouch-and-turn-matrix)
checks shared and owner contact independently of camera clearance.
Horizontal foot positions can shift. Gameplay collision and interaction
reach stay independent. These proxies cannot guarantee garment clearance
for different rigs, slopes, short obstacles or narrow passages.

## LocalBodyAnimInstance

The definition path copies the bound `AssemblyRole=WorldBody` mesh. The hidden motion
driver has a different skeleton. While the visual source is missing the correction stays
inactive. The historical character can still resolve its named `WorldBodyMesh`.

The generated ObjectDefinition selects the retarget class and supplies the
view through `IAssemblyViewConfigSource`. The [local animation instance](../Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyAnimInstance.cpp)
uses the neck offset to build a target for modes that pin the neck.
`AngleClamp` requires a valid target but derives its rotations from the
animated joints and the fitted view. Changing the pin offset cannot repair
an incorrect leg bend or a shoulder crossing the eye.

---

## LocalBody First-Person Correction

### Evaluation order

Each `ILocalBodyCorrection` owns its nodes. A mode change requests a deferred
animation reinitialization. The instance discards the old targets during that
switch and rebuilds the chain only if it still owns the mesh.

The proxy clears its targets and prepares fresh ones on the game thread before
capturing CopyPose. A missing camera or source, disabled spine lock or pending
mode switch leaves the correction inactive for that update.
Nodes start with zero weight and require current finite inputs. Diagnostic hand
restoration validates the pair independently of the neck. Disabling spine lock gives
the pure copy control. With it enabled, shared yaw comes from the shortest
actor-to-control yaw difference, clamped to 90 degrees in either direction.
The owner strategy receives a pose that accounts for those upstream rotations.

```
CopyPose -> component space -> spine_01 (40% yaw) -> spine_02 (30% yaw) -> strategy -> local space
```

- [AngleClamp](#hero-turn-and-downlook) fits the owner pose to the view.
- `Disabled` leaves shared yaw in place.
- `TransitionGuard` uses source drift and movement state.
- `ChainIK` uses a diagnostic neck pin, spine CCDIK and two arm restorations.
  The pin and parent goal can stretch the chain. Compare against the raw copy.

### Hero turn and downlook

[AngleClamp](../Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyCorrectionAngleClamp.cpp)
is the default strategy. It uses the [same lens](../Source/ProjectSkeletalCapabilities/Public/FirstPersonProjection.h)
as [eye placement](../../ProjectCharacter/docs/design.md#first-person-eye).
If the measured vertical angle exceeds the component's authored square
view, limit the owner's vertical angle to that view using UE's
[first-person FOV](https://dev.epicgames.com/documentation/unreal-engine/first-person-rendering?lang=en-US).
Use the same angle for the opening correction. Keep scale at one. UE 5.9
`Engine/Source/Runtime/Engine/Private/LocalPlayer.cpp` passes the correction
factor to the view. Wide owner projections can shift apparent foot and hand
positions relative to the world.
Distances below describe the reference Hero. Scale them by the live length of
the rigid link from `spine_05` to `neck_01` relative to its 11.7 cm reference.
A crouch or turn changes its direction without changing its length. This
requires a compatible skeleton and a nonzero link. The owner copy gets three
adjustments.

1. **Turn the whole pose.** Project the line between the upper arms onto the
   horizontal plane and compare it with camera right. This measures the
   remaining animated yaw even when actor and controller agree. Leave the
   first 18 degrees alone. Beyond that, reduce residual lag to zero at a half
   turn so crossing the signed yaw boundary stays continuous. Rotate both
   the root orientation and its offset around the component's vertical axis.
   An animated pelvis can lead the eye during a reversal. Pivoting there can
   swing a shoulder through the camera. The two legs retain their relative
   pose and heights. Horizontal foot positions can differ from WorldBody.
2. **Fit the torso.** At shallow pitch the open neckline belongs behind the
   eye. Once the lower edge of the view points past vertical, use that edge
   as the clearance plane. The target margin tapers from 12 to 9 cm between
   45 and 60 degrees of downlook. During crouch entry the eye can drop to
   chest height while the neck already clears the view. Calculate a separate
   forward clearance for the chest. Start with the larger tilt at
   `spine_01`. A shoulder can still lead the chest during a moving crouch
   turn. Predict each upper arm pivot from the tilted clavicle and the
   preserved arm offset. If either comes within 13 cm of the eye, search
   up to the tilt limit for a clear pose. The extra centimeter leaves room
   above the 12 cm [PIE check](../../../../docs/testing/character_parity.md#crouch-and-turn-matrix).
   Keep the initial fit if the limit cannot clear both shoulders.
3. **Preserve the arm swing.** Cancel that pitch at each clavicle so the
   arms travel with the shoulders and keep their directions in the turned
   pose. Remove residual forward lean at the neck. The [contact check](#world-presentation)
   runs on the resulting arm positions before publication.

These adjustments consume the eye and pose from the current update. They
never move the camera or write back into the shared animation.

### Skeleton Chain (Body mesh)

```
root -> pelvis -> spine_01 -> spine_02 -> spine_03 -> spine_04 -> spine_05
                                                                  |-> neck_01 -> neck_02 -> head
                                                                  |-> clavicle_l -> upperarm_l -> lowerarm_l -> hand_l
                                                                  |-> clavicle_r -> upperarm_r -> lowerarm_r -> hand_r
```

The `head` joint belongs to the skeleton. The visible head is a separate
mesh that follows WorldBody. The owner shirt and neck still have an open
upper edge even with Head hidden from the owner.

### Moving crouch visibility

The animated root can carry the narrow asset bounds behind the view even with
valid leg transforms and a recent render timestamp. The local capability includes
the component location in the bounds while it owns the view. Check this with the
rendered `OwnerFraming` crouch-run frame. Expanding the mesh or changing pitch
limits would also change unrelated poses.

### Policy Ownership

[ProjectCharacter](../../ProjectCharacter/docs/design.md#first-person-eye)
supplies the eye. The [shared pose](#world-presentation) includes arm contact.
The owner correction consumes both inputs and changes only LocalBody.

### Diagnosing pose errors

Find the first divergent layer using the [capture guide](../../../../docs/testing/character_parity.md#first-person-captures).
Compare corresponding joints in the same frame. Judge camera clearance on
the corrected pose even when the source pose intersects the view.

For initialization failures in ChainIK, check the
[per-joint rotation limit storage](../Source/ProjectSkeletalCapabilities/Private/LocalBody/LocalBodyCorrectionChainIK.cpp)
even with limits disabled. [TargetRecovery](../Source/ProjectSkeletalCapabilities/Private/Tests/LocalBodyRecoveryTest.cpp)
exercises replacement weights and the first valid targets after invalid input.
