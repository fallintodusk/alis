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

The adapters use the [shared registry and lifecycle](../../../Systems/ProjectSkeletalAssembly/docs/architecture.md#one-registry-model).
Keeping the [animation dependencies](../Source/ProjectSkeletalCapabilities/ProjectSkeletalCapabilities.Build.cs)
here lets generic object capabilities work without the animation stack.

- [MotionMatching](#motionmatching-adapter-flow) feeds movement and aim to DriverBody.
- [LocalFirstPerson](#world-presentation) maintains the world head and the owner's animation instance.
- [VisualBodyContact](#world-presentation) fits published poses to nearby geometry on opted-in characters.

## MotionMatching Adapter Flow

Hero and GrandPa select [ABP_MotionDriver](../Content/MotionMatching/ABP_MotionDriver.uasset)
as the hidden DriverBody's primary instance. This child inherits the sample
locomotion graph. Its Update Animation event calls the parent with the
original delta, then calls
[PublishMotionInputs](../Source/ProjectSkeletalCapabilities/Private/MotionMatchingCapability.cpp)
on itself. The capability reads movement, aim and gameplay intent together
on the game thread. No timer, linked input instance or post process is required.

Order matters. The parent can clear `CharacterProperties` while querying
its Blueprint pawn interface. The native definition pawn does not implement
that interface. In UE 5.9 `UAnimInstance::UpdateAnimation` finishes the
Blueprint event before `NeedsImmediateUpdate` chooses when to run the
thread-safe update. A mesh post process can execute too late. Keep the
handoff inside this event when updating the sample.

Bind the primary instance's fields by authored name with UE's
`CustomFindProperty`, including nested input flags. Check types and enum
identities. Resolve the eight required values by case-sensitive authored
name and verify their round trip through each UE enum before caching
the bytes. An incompatible layout logs an error and receives no partial
update. A replacement primary triggers a fresh bind and clears the previous
fall velocity. Check both scheduling modes with the
[grounding audit](../../../../docs/testing/character_parity.md#jump-and-stair-comparison).

The [adapter](../Source/ProjectSkeletalCapabilities/Private/MotionMatchingCapability.cpp)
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
For controller-directed rotation, limit the inherited
[Offset Root Bone](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/AnimationWarpingRuntime/FAnimNode_OffsetRootBone)
simulation to 18 degrees from the component at the start of the update.
This is the turn lag budget, independent of character size. The graph
can add motion during evaluation. Use the node's instance rotation accessors
on the shared driver, including proxies. Its MaxRotationError is a folded
input. Leave the sample class, translation, capsule and camera unchanged.

### Grounding ownership

The installed Hero driver feeds Foot Placement into Leg IK before
WorldBody retargeting. The former traces for support, manages planting
and compensates the pelvis. The latter aligns the leg chains to the
resulting IK feet. This is the single full grounding pass. After transfer,
[shoe clearance](#shoe-clearance) belongs to WorldBody. The owner copies
those legs without querying the floor. Recheck [runtime visits and shoe geometry](../../../../docs/testing/character_parity.md#jump-and-stair-comparison)
after replacing the sample, skeleton, retargeter or contact policy.
A walkable support plane does not describe a lateral rail target.

On primary, driver mesh or scale changes the adapter configures the
single inherited Foot Placement instance during the game-thread handoff.
It reads the node's FK foot and ball pairs in the driver's reference pose.
The longest component-scaled span sets the world-space sphere radius in
[Epic's trace settings](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/AnimationWarpingRuntime/FFootPlacementTraceSettings).
Zero ground penetration limits interpolation against the detected plane.
UE still selects support and solves the legs. The sphere approximates
reach in every direction. It cannot certify the transferred shoe, a
stationary plant or clearance during swing.

UE 5.9 `AnimNode_FootPlacement.cpp` sweeps once per trace and uses
the movement floor if the first blocking hit is missing or unwalkable. At a
stair edge the sphere can reach the higher tread before the shoe does.
Compare the [impact and transferred shoe](../../../../docs/testing/character_parity.md#jump-and-stair-comparison)
on the same frame. Epic's [Body Mover and Limb IK](https://dev.epicgames.com/documentation/en-us/unreal-engine/ik-rig-solvers-in-unreal-engine)
can consume [goals on the rendered feet](https://dev.epicgames.com/documentation/en-us/unreal-engine/ik-rig-in-animation-blueprints-in-unreal-engine).
They need a support target for each foot. Reaching an ankle goal alone
does not establish heel support or clear a riser.

An ambiguous node or unusable pair logs a warning and leaves the instance
settings untouched. Movement inputs still publish. No sample asset or
class defaults change. See [DriverInputs](../Source/ProjectSkeletalCapabilities/Private/Tests/MotionBridgeTest.cpp)
for scale and invalid-pair coverage.

### Sample AnimBP Console Variables

`SandboxCharacter_CMC_ABP`, the parent of the human driver graph, reads console variables by name through Blueprint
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
binds Head to WorldBody. It installs the LocalBody animation and its
WorldBody tick prerequisite only for a locally controlled player.
Controller changes and restarts refresh the owner presentation. Losing
local control leaves the complete world head attached.

[VisualBodyContact](../Source/ProjectSkeletalCapabilities/Private/VisualBodyContactCapability.cpp)
is a separate definition opt-in. It requires WorldBody and can run without
LocalBody or a local controller. Assembly Ready installs the shared callback
and, when present, the owner callback. Leaving Ready removes only callbacks
installed by this capability. Both use the same
[contact implementation](../Source/ProjectSkeletalCapabilities/Private/VisualBodyContact.cpp).
Only a live LocalBody animation supplies a source pose for comparison.
Hero opts in. GrandPa uses the unmodified retargeted pose.

Initialize arm and stance queries with the movement capsule's
`InitSweepCollisionParams`. UE owns the channel responses, ignored
actors and components, move mask and trace complexity. Read these
settings at query time so a temporary movement exemption ends when the
capsule restores the blocker. This filter applies to visual contact.
The [camera](../../ProjectCharacter/docs/design.md#first-person-eye)
has its own clearance contract.

The [visual component](../../ProjectObjectCapabilities/Source/ProjectObjectCapabilities/Public/ProjectVisualBodyMeshComponent.h)
offers a callback before it publishes a new non-physics pose. The
[arm contact adjustment](../Source/ProjectSkeletalCapabilities/Private/VisualBodyContact.cpp)
sweeps from the torso to the elbow and along the hand against Pawn blockers.
Use a UE capsule between the wrist and distal middle finger, falling back
to the wrist sphere at LODs without that digit. Use one seventh of the
combined upper arm and forearm lengths as the query radius. This approximates the reviewed Hero envelope and stays constant as
the elbow bends. Both the sweep and the rotation use that radius. A single
shoulder rotation preserves both segment lengths, elbow flexion and relative
wrist rotation. LocalBody copies the result. A turn can put a copied hand
through a wall, so the callback checks changed owner arms again. An unchanged
copy on the same asset skips that check.

Each arm needs two sweeps in free space. On contact, retain the blocking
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
uses UE capsules along the thigh, calf and foot with the live ankle-to-ball
length as the envelope radius. The world pose also checks the hands, elbows
and head. Skip supports inside the movement capsule. One box overlap rejects
open space. Sweep horizontally from the capsule axis. Collect touches,
restore the capsule's block filter and check support while grounded.
A walkable seam on the current floor plane can span components.
A leg envelope can also hit the face of a second tread. Trace down on
the blocker near the edge and one ankle-to-ball span inward. At half
depth also sample both sides, half a span from the center. This prevents
an approach along a thin rail from passing on depth alone. Require
the same component, instance, collision element and bone as the sweep.
Each hit must be walkable, permit stepping and lie within Character
Movement's step height. Keep the obstacle on any failed sample or
exhausted query budget. Finite probes cannot prove a continuous surface
inside one collision shape. These tests classify the surface for lateral
avoidance. The ankle-to-ball span and arm length are scale proxies.
Neither measures the thickness of a clothed limb.
Use the swept center at impact to calculate the horizontal shift. An
oriented capsule can start in penetration. In that case use UE's minimum
translation direction and depth, requesting `ComputePenetration` if
the initial hit lacks a positive depth. Reject an unknown separation.
Reject a shift as soon as the capsule footprints separate. Recheck
all supports before applying the offset within three passes.
Reject a rear push that would carry the chest forward past the capsule
center or push an already leading chest farther forward. An unresolved
result leaves the translation unapplied and fails contact acceptance.
A zero offset also occurs in free space. Use
[the fit result](../Source/ProjectSkeletalCapabilities/Private/VisualStanceContact.h)
to distinguish the two. A blocked start, a rejected shift or a missing
confirmation can all leave the pose unresolved.

WorldBody owns the entire lower pose. LocalBody copies root, pelvis,
thighs, calves, feet and balls without rotation or translation adjustments.
The final owner contact pass checks displaced arms only. The
[turn matrix](../../../../docs/testing/character_parity.md#crouch-and-turn-matrix)
compares both poses and rejects any owner stance work.
The shared fit can move both feet horizontally. Gameplay collision and interaction
reach stay independent. These proxies cannot guarantee garment clearance
for different rigs, slopes, short obstacles or narrow passages.

### Shoe clearance

[VisualBodyContact](../Source/ProjectSkeletalCapabilities/Private/VisualBodyContact.cpp)
fits a box to each heel and forefoot using the strongest skin weights of
the rendered body. It reads a resident reference LOD once per mesh
binding. UE 5.9 keeps skeletal buffers by default. Stripped CPU data or
missing chains disable shoe fitting with a warning. A separate boot
mesh needs its own coverage check.

After a clear lateral fit, sweep the four boxes vertically over the
movement step range. The horizontal base of each box covers the pitched
shoe. Respect capsule responses, walkability and step permission.
During swing a pitched box can catch the higher tread before the shoe.
When a lift would consume more than half the vertical ankle-to-knee
distance, limit it to the smaller of that half-distance and the
forefoot box half-height. A horizontal or inverted shin gets no lift.
When the full lift is unavailable, ask UE `ComputePenetration` for a
way out of the contacted riser. Extend only the penetration query in Z
by the ankle-to-ball span so a shallow top corner cannot force a vertical
exit. Accept a horizontal separation shorter than that span. A planted
foot never uses this retreat.
Verify skin clearance separately. A stationary contact on a different
level can follow the support down and pivot around the ball.
When the leg cannot reach, preserve its horizontal pivot until the lift
exceeds the movement floor tolerance. Then carry the toe over the edge
toward the animated position at the movement speed limit. The driver's
`contact_l` and `contact_r` curves supply plant intent. A zero value can
persist throughout a turn. During release, compare the horizontal gap
from the anchor to the incoming ball before interpolation against the
default UE `FFootPlacementPlantSettings::SpeedThreshold` times the frame
duration. A gap within this distance clears the anchor. A qualifying
stationary contact can then set a new anchor in the same evaluation.
This check measures proximity. It cannot establish consecutive-frame
ball speed. Missing intent disables locking.
UE AnimationCore Two Bone IK preserves segment lengths. The camera,
capsule and pelvis stay independent of this correction. The world
callback timer includes `ProjectVisualShoeContact`. Its four potential
sweeps and up to four penetration queries are additional to the
horizontal stance and arm counters.

Use the [shoe test](../Source/ProjectSkeletalCapabilities/Private/Tests/VisualContactProfileTest.cpp)
for toe-only contact and the [stair matrix](../../../../docs/testing/character_parity.md#jump-and-stair-comparison)
for actual surfaces on both bodies. Compare the incoming `arms` stage
with `world` and `owner`. Keep the triangle checks independent of boxes.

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
the pure copy control. With spine lock enabled, AngleClamp uses the signed
horizontal angle from the upper arm span to camera right. The other modes
use actor-to-control yaw. Clamp either input to +/-90 degrees. Predict the
same two spine rotations before fitting the chest, shoulders and neck.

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

1. **Follow the view above the pelvis.** Measure the remaining yaw on
   the copied pose even when controller and capsule agree. Use the two
   [existing spine nodes](#evaluation-order) for up to 63 degrees in total.
   Keep the copied spine base as the pivot and both legs fixed to WorldBody.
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
   arms travel with the shoulders and retain the upstream spine yaw. Remove residual forward lean at the neck. The [contact check](#world-presentation)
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
