# Skeletal capability pitfalls

## Driver ready before the primary instance

**Symptom** - DriverBody plays idle during a run with immediate animation
updates or loses gameplay input after late registration.

**Root cause** - Assembly readiness can precede the primary instance.
The parent Blueprint can overwrite earlier writes. A post process runs
after the primary has already consumed inputs in immediate mode.

**Fix** - The [primary event](architecture.md#motionmatching-adapter-flow)
calls the parent before publishing the movement snapshot. Both scheduling
modes now consume it in the same update.

**Regression** - [DriverInputs](../Source/ProjectSkeletalCapabilities/Private/Tests/MotionBridgeTest.cpp)
checks graph inheritance, the event owner, fields and enum layout. Run
[Grounding](../../../../docs/testing/character_parity.md#jump-and-stair-comparison)
with default and immediate updates, then check the world-only pawn.

## An ankle clears a step while the toe crosses its riser

**Symptom** - The uphill shoe enters the next tread even at full Foot
Placement and Leg IK weight.

**Root cause** - The sample trace can land below the tread reached by
the toe. Interpolation can also lag a valid hit. Limiting interpolation
alone leaves the first failure intact.

**Fix** - [Configure the inherited trace](architecture.md#grounding-ownership)
from the driver's foot span in [MotionMatchingCapability](../Source/ProjectSkeletalCapabilities/Private/MotionMatchingCapability.cpp).
Check both ascending and descending edges before changing support policy.
Use [rendered shoe clearance](architecture.md#shoe-clearance) for the
residual transfer error. The wider sphere can reach the higher tread too early. In the 60 Hz
Hero diagonal stop the UE sweep hit 16 cm higher while the rear shoe
vertices were still 2.92 cm short of the edge. By idle the heel spanned
that edge. Neither a single ankle nor the capsule floor describes this
transition.

**Evidence** - On 147 identical 30 cm descent samples, the inherited
chain crossed on two frames. Epic Body Mover and Limb IK driven from
heel and toe line traces crossed on 69 despite reaching the ankle goals
within 0.011 cm. Sweeping the two shoe boxes reduced that to six and
still missed split support in the diagonal stop. Keeping UE driver
grounding and fitting the transferred shoes cleared all 64 incoming
riser crossings in the five-course 60 Hz check. Both feet finished the
turn within 0.53 cm of support. These are Hero measurements, never
tuning constants.

**Regression** - [StairContact](../../../../docs/testing/character_parity.md#jump-and-stair-comparison)
compares the driver, transferred shoe and both published bodies. Keep the
diagonal hold and riser checks even when straight ascent improves.
Require both feet to finish on support. An overextended pivot once passed
the old contact check with a 21 cm gap after turning.

## An owner turn changes the supporting tread

**Symptom** - Looking down during a turn shows a foot through a riser
while the shared foot clears it.

**Root cause** - Rotating the copied root preserves leg lengths and foot
height but moves the shoe horizontally across an edge. A lateral fit can
move it again. Removing both while allowing unlimited driver lag can
bring the torso through the eye during reversals.

**Fix** - Bound the [shared driver turn](architecture.md#motionmatching-adapter-flow).
Fit the [upper body](architecture.md#hero-turn-and-downlook) above the
copied pelvis. Test shared shoe and rail clearance independently.

**Regression** - [CrouchTurn](../../../../docs/testing/character_parity.md#crouch-and-turn-matrix)
requires direct lower pose parity and zero owner stance queries. DriverInputs
covers small turns and both directions across yaw wrap.

## An ignored object moves a limb

**Symptom** - The arm turns or both feet shift against an object the
capsule ignores during movement.

**Root cause** - Copying channel responses omitted per-actor and
per-component exemptions.

**Fix** - Use the [capsule sweep settings](architecture.md#world-presentation)
for arm and stance contact, including the overlap that skips free space.

**Regression** - [BlockerFilter](../Source/ProjectSkeletalCapabilities/Private/Tests/VisualContactProfileTest.cpp)
checks arm rotation and stance displacement independently against the
same wall before, during and after movement exemptions.

## A step shifts the entire published pose

**Symptom** - The pelvis jumps sideways on stairs even though the
retargeted pelvis moves continuously.

**Root cause** - Horizontal sweeps can meet the vertical face of a valid
tread above the capsule floor. UE 5.9 Chaos `LineTrace_Geom` uses
`BuildOverlapAll`. Character Movement rejects an overlap even if the
reported surface is horizontal.

**Fix** - [Check the contacted primitive](../Source/ProjectSkeletalCapabilities/Private/VisualStanceContact.cpp)
for walkable support before moving the body. Apply the original capsule
blocking result only to a successful trace on that same component.
Check height and step permission. Depth alone also accepts a rail
approached lengthwise, and a second shape can supply the far hit.
Require [lateral support and shape identity](architecture.md#world-presentation).
At an edge the capsule bottom can fall below the current flat tread.
Start the horizontal sweep above that confirmed plane. Otherwise a calf
can start inside its own floor with no horizontal way out.

**Regression** - [Step](../Source/ProjectSkeletalCapabilities/Private/Tests/VisualStanceContactTest.cpp)
covers a second tread beside a rail, vertical initial contact, longitudinal
and oblique rails, separated instances, high and forbidden surfaces. [StairContact](../../../../docs/testing/character_parity.md#jump-and-stair-comparison)
separates shared displacement from earlier vertical shoe errors.

## A clear wrist or knee can hide a crossing

**Symptom** - The callback reports success while a hand or leg passes
through a rail.

**Root cause** - Point samples omitted the distal hand and the space
between joints. The first blocking hit could also be a walkable surface.
A separate walkability filter discarded horizontal rail tops regardless
of height. Checking intersections only after callback failures hid the misses.

**Fix** - [Stance queries](../Source/ProjectSkeletalCapabilities/Private/VisualStanceContact.cpp)
test limb segments and collect multiple hits. Check the current support
plane or confirm a second reachable tread for the legs. The [arm pass](architecture.md#world-presentation)
includes the hand extent. These are collision envelopes. Trapped poses
and differences between visible and collision geometry can still fail.

**Regression** - [Floor contact](../Source/ProjectSkeletalCapabilities/Private/Tests/VisualStanceContactTest.cpp)
distinguishes a flat rail top from a seam, ramp and initial penetration.
Use [ViewContact](../../../../docs/testing/character_parity.md#descending-eye)
for the controlled corner and the [City17 surface check](../../../../docs/testing/character_parity.md#crouch-and-turn-matrix)
for successful and rejected poses on both bodies.
