# Character design

## Plugin Responsibilities

[ProjectCharacter](../README.md) owns the pawn's collision capsule, movement,
input, camera and gameplay components. The [animation overview](../../../../docs/animation/README.md#first-person-hero)
traces the meshes that present the pawn to its owner and other viewers.

## Binding

[ADefinitionCharacter](../Source/ProjectCharacter/Private/DefinitionCharacter.cpp)
creates a replicated ability system component (ASC), attribute sets and a
vitals component. The pawn is both owner and avatar. Features obtain the ASC
through `IAbilitySystemInterface`.

- `BeginPlay` and `PossessedBy` initialize the ability actor info.
- Authority starts vitals after component initialization. On possession it
  grants startup ability sets and can restart vitals after a controller change.
- Unpossession stops vitals and revokes the startup grants.

[ProjectGAS](../../ProjectGAS/README.md) defines the attributes and effects.
[ProjectVitals](../../ProjectVitals/README.md) owns simulation rules.
[ProjectVitalsUI](../../../UI/ProjectVitalsUI/README.md) displays replicated state.

## Definition-Driven Character System (Skeletal Assembly Framework)

[SinglePlay](../../ProjectSinglePlay/README.md#85-character-definition-selection)
selects a generated ObjectDefinition. [ProjectObject](../../../Resources/ProjectObject/docs/layer_contract.md#skeletal-assembly-extensions)
creates the meshes specified by that definition. The pawn reads the view
configuration through the [assembly](../../../Systems/ProjectSkeletalAssembly/docs/architecture.md)
and can receive control before or after assembly readiness. On a network client,
BeginPlay passes the replicated host's definition ID to the
[presentation builder](../../../Resources/ProjectObject/docs/layer_contract.md#network-character-presentation)
before binding the assembly view.

### First-person eye

The character resolves the assembly view at BeginPlay and again when a player
takes control after play has begun. In a running world, BeginPlay can finish
before the spawn utility installs the assembly. Subscribe once and check its
current state so an earlier Ready notification is sufficient. Bind the camera
before notifying controller-change listeners. The same camera can serve a new
controller without resetting stance travel.

The generated view supplies a standing reference. [Stance placement](../Source/ProjectCharacter/Private/DefinitionCharacterView.cpp)
keeps the eye below the crown by the authored inset, in proportion to capsule
width. It fits the horizontal offset to the rounded cap. The [lens calculation](../../ProjectSkeletalCapabilities/Source/ProjectSkeletalCapabilities/Public/FirstPersonProjection.h)
uses UE's perspective matrix, near plane and the local player's viewport and
axis constraint. Prefer the camera manager's locked FOV when set. The
[saved preference](../../../Systems/ProjectSave/Source/ProjectSave/Private/ProjectSaveSubsystem.cpp)
can widen the rendered view while the camera component still reports 90 degrees.
Reserve at least the square lens footprint to keep the eye stable on ordinary
resizes. A wider projection can reduce reach even at rest. If even a centered
eye would exceed the available crown inset or radius, `CalcCamera` shortens
the [perspective near plane](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/FMinimalViewInfo/GetFinalPerspectiveNearClipPlane)
for this view. The descent sweep uses that same fitted envelope. The world
FOV and global near plane stay unchanged. UE 5.9 applies the per-view near
plane in `Engine/Source/Runtime/Engine/Private/Camera/CameraStackTypes.cpp`.

The actual half-height determines the target, so a denied stand cannot raise
the eye. A full stance transition takes 0.2 seconds at normal frame rates.
A reversal retains the full travel speed. Only a change to the floor-relative
target height recalculates vertical speed. A horizontal lens refit takes
effect immediately, including the new near sphere for a descending eye.
Only a descending eye above the fitted position needs a sweep. It follows
Pawn collision responses, including solid walls that ignore Camera. A
settled view needs no sweep.

The camera stays on the root and uses pawn control rotation. In
[DefinitionCharacter](../Source/ProjectCharacter/Private/DefinitionCharacter.cpp),
`UpdateRotationPolicy` lets Character Movement turn toward the controller
immediately on the ground and at a limited rate while falling. Matching actor
and control yaw says nothing about a turn still playing on the skeleton.
The [owner animation](../../ProjectSkeletalCapabilities/docs/architecture.md#localbody-first-person-correction)
consumes the fitted eye and view direction. Its corrected bones never feed
back into camera placement, physical collision or interaction reach.

Use the [City17 PIE check](../../../../docs/testing/character_parity.md#city17-play-in-editor)
for a missing or inactive camera. After a lens, viewport policy or body-size
change, run [ViewScale](../../../../docs/testing/character_parity.md#character-size-and-lens)
and [ViewContact](../../../../docs/testing/character_parity.md#standalone-captures).
The fit assumes uniform scale, a centered perspective camera, a positive
crown inset and an upright capsule. A new body still needs a compatible
movement capsule and standing reference. Animation never resizes the
collider. Recheck depth precision and owner foot alignment at very wide
settings.

The character supplies [gait intent](../../../Foundation/ProjectCore/Source/ProjectCore/Public/Interfaces/IMovementGaitSource.h)
from its input state. A remote pawn estimates gait from planar speed and
its own adjusted walk and run caps. Crouch uses Walk. The
[animation bridge](../../ProjectSkeletalCapabilities/docs/architecture.md#motionmatching-adapter-flow)
maps intent and the observed movement state into sample graph inputs.

---

## Mode-Aware Traversal Input

`ADefinitionCharacter` keeps one Enhanced Input mapping context and reuses its
existing actions according to native Character Movement mode:

| Input | Grounded/default | Flying |
|-------|------------------|--------|
| WASD | Yaw-relative planar movement | Yaw-relative horizontal movement |
| Space | Jump | Held ascend |
| Ctrl | Toggle crouch intent | Held descend |
| Shift | Sprint | Held five-times overview boost |

[Grounded crouch input](../Source/ProjectCharacter/Private/DefinitionCharacterInput.cpp)
toggles the movement request. A [stand request](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/ACharacter/UnCrouch?lang=en-US)
can remain pending under a blocker. Pressing Ctrl again cancels it. UE 5.9
`Engine/Source/Runtime/Engine/Private/Character.cpp` ignores `Crouch()` on
an already crouched pawn, so this case restores `bWantsToCrouch` directly.
Movement alone decides when to resize. The camera and animation continue
to follow actual stance.

Flying input never invokes jump or crouch at the same time. Collision remains
owned by Character Movement; preview flight does not teleport or directly mutate
the pawn transform. The normal performance route uses `MaxFlySpeed=12000 cm/s`
and `BrakingDecelerationFlying=6000 cm/s2`. While flying, held Shift temporarily
multiplies maximum speed, acceleration, and flight braking by five so manual
whole-territory inspection reaches useful speed and stops in bounded time. Release
or leaving flight restores the exact prior values. Default grounded sprint/walk,
GAS, rotation policy, camera, animation, and body ownership remain unchanged.
