# ProjectAnimation

ProjectAnimation publishes reusable rigs, animation assets, blendspaces and
skeleton-specific bindings. Concrete characters select those resources in
their ProjectObject definitions. [Resource ownership](../../../docs/architecture/principles.md#resource-ownership)

## World-body retargeting

The shared [world-body animation Blueprint](Content/Retarget/ABP_WorldBodyRetarget.uasset)
copies the retarget profile and applies the pose. A character's data-only
child Blueprint sets the IK retargeter for its target skeleton. The character
definition selects that child through the world-body mesh's `animClass`.
Another character can reuse the graph without editing its defaults.

When updating a profile, apply chain settings only after obtaining a valid
IK chain controller. The [binding check](../../../scripts/ue/editor/blueprint/tests/inspect_retarget_assets.py)
reads the generated Hero and GrandPa definitions. The [character parity test](../../../docs/testing/character_parity.md)
exercises the driver, retarget and local-body chain in PIE.

## In Character (Wiring Point)

Gameplay computes a motion pose and passes it to
[UProjectAnimInstanceBase](Source/ProjectAnimation/Public/AnimInstance/ProjectAnimInstanceBase.h)
through `SetMotionPose`. Animation graphs read the resulting speed, gait
and stance values. Skeleton-specific drivers implement
[ISkeletonLocomotionDriver](Source/ProjectAnimation/Public/Drivers/SkeletonLocomotionDriver.h).
[ULocomotionAnimSet](Source/ProjectAnimation/Public/DataAssets/LocomotionAnimSet.h)
maps gait and stance to animation assets.

See the [animation overview](../../../docs/animation/README.md) for gameplay
composition and [ProjectMotionSystem](../../Systems/ProjectMotionSystem/README.md)
for motion algorithms.
