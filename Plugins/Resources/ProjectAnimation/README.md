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

## Character inputs

Hero and [GrandPa](../ProjectObject/Content/Human/GrandPa/GrandPa.json)
use the [Motion Matching adapter](../../Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#motionmatching-adapter-flow)
on the driver. This resource plugin supplies assets and graph bindings.
Gameplay owns gait intent and movement.

See the [animation overview](../../../docs/animation/README.md) for gameplay
composition and [ProjectMotionSystem](../../Systems/ProjectMotionSystem/README.md)
for springs and procedural sway.
