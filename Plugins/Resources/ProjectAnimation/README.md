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

[Hero retargeting](../ProjectObject/docs/layer_contract.md#hero-retargeting)
owns the leg chain endpoints and operation settings for that character.
When editing a profile, obtain a valid IK chain controller before applying
chain settings.

## In Character (Wiring Point)

Graphs based on
[UProjectAnimInstanceBase](Source/ProjectAnimation/Public/AnimInstance/ProjectAnimInstanceBase.h)
can receive a computed pose through `SetMotionPose` and read its speed, gait
and stance values. Skeleton-specific drivers implement
[ISkeletonLocomotionDriver](Source/ProjectAnimation/Public/Drivers/SkeletonLocomotionDriver.h).
[ULocomotionAnimSet](Source/ProjectAnimation/Public/DataAssets/LocomotionAnimSet.h)
maps gait and stance to animation assets.

See the [animation overview](../../../docs/animation/README.md) for gameplay
composition and [ProjectMotionSystem](../../Systems/ProjectMotionSystem/README.md)
for motion algorithms.
