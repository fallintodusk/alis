# Animation System

## First-person Hero

| Concern | Owner |
|---|---|
| Runtime pose flow and view inputs | [Animation diagrams](diagrams/README.md) |
| Spawn and possession | [SinglePlay](../../Plugins/Gameplay/ProjectSinglePlay/README.md#85-character-definition-selection) |
| Mesh roles and visibility | [ProjectObject](../../Plugins/Resources/ProjectObject/docs/layer_contract.md#skeletal-assembly-extensions) |
| Readiness and teardown | [ProjectSkeletalAssembly](../../Plugins/Systems/ProjectSkeletalAssembly/docs/architecture.md#assembly-component) |
| Eye height, rotation and wall clearance | [Character view](../../Plugins/Gameplay/ProjectCharacter/docs/design.md#first-person-eye) |
| Locomotion and aim inputs | [ProjectSkeletalCapabilities motion bridge](../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#motionmatching-adapter-flow) |
| Transfer between skeletons | [Shared retarget graph](../../Plugins/Resources/ProjectAnimation/README.md#world-body-retargeting) |
| Leg chains and crouch alignment | [Hero rig](../../Plugins/Resources/ProjectObject/docs/layer_contract.md#hero-retargeting) |
| Head, arm and stance contact, possession changes | [World presentation](../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation) |
| Torso clearance and turn lag | [Owner correction](../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#localbody-first-person-correction) |
| Reproduction, measurements and screenshots | [First-person captures](../testing/character_parity.md#first-person-captures) |

## Reusable motion

| Concern | Owner |
|---|---|
| Skeleton-independent motion primitives | [ProjectMotionSystem](../../Plugins/Systems/ProjectMotionSystem/README.md) |
| Graphs accepting a computed motion pose | [ProjectAnimation](../../Plugins/Resources/ProjectAnimation/README.md#in-character-wiring-point) |
| Build dependency direction | [Plugin rules](../architecture/plugin_rules.md) |
