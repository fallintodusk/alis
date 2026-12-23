# ProjectMotionSystem

[Systems](../README.md) plugin for reusable motion components and math.
Skeleton-specific assets and graph bindings live in
[ProjectAnimation](../../Resources/ProjectAnimation/README.md).

## Openable Motion (Doors, Drawers)

ProjectObject openables use:
- `USpringRotatorComponent` for hinged motion
- `USpringSliderComponent` for sliding motion

### Motion Modes

1) Kinematic (no Chaos constraints)
- Recommended default for stability.
- Slider uses swept translation to stop on blocking hits.
- Hinge uses collision gating (overlap or blocking checks) to pause motion and avoid pushing the pawn.

2) Chaos constraints (experimental)
- Known issue in UE 5.7: Chaos island teardown can crash on PIE exit
  (FPBDIslandManager UnbindEdgeFromNodes / Reset).
- Use only for prototype testing. Do not enable for production content.
- If you need physics blocking, keep it opt-in and isolated.

Project policy: Prefer kinematic collision-aware motion (slider swept
translation + hinge collision gating) for openables. Chaos constraints are not
considered stable for shipping in the current engine version.

Opt-in key: set capability property `MotionMode = "Chaos"`
(default = "Kinematic").
Chaos config values in JSON do not enable Chaos by themselves.
If MotionMode is omitted, kinematic is used and only KinematicConfig values apply.
Defaults come from component CDO (KinematicConfig Stiffness 100, Damping 20).
See docs/motion_modes.md for kinematic preset values.

Editor config grouping:
- Kinematic settings live in `KinematicConfig`
- Chaos settings live in `ChaosConfig`
- JSON property keys remain unchanged

## Action Receiver (IProjectActionReceiver)

`USpringMotionComponentBase` implements `IProjectActionReceiver`. Dialogue or other
systems can drive motion via action strings. **Authority-only**: no-ops on client.

| Action | Method |
|--------|--------|
| `motion.open` | Open() -- deterministic, always opens |
| `motion.close` | Close() -- deterministic, always closes |
| `motion.toggle` | Toggle() -- reverses current state |

Prefer `motion.open` in scripted sequences (deterministic). Use `motion.toggle` for
player interaction (existing OnComponentInteract behavior).

## Motion primitives

| Concern | Owner |
|---|---|
| Pose, gait and stance types | [ProjectMotionTypes](Source/ProjectMotionSystem/Public/Core/ProjectMotionTypes.h) |
| Spring damping and two-bone IK math | [MotionSolverLibrary](Source/ProjectMotionSystem/Public/Solvers/MotionSolverLibrary.h) |
| Procedural wind sway | [ProceduralSwayComponent](Source/ProjectMotionSystem/Public/Procedural/ProceduralSwayComponent.h) |

## Usage

### For Characters

[MotionSourceComponent](Source/ProjectMotionSystem/Public/Components/MotionSourceComponent.h)
stores a supplied pose. Its [tick](Source/ProjectMotionSystem/Private/Components/MotionSourceComponent.cpp)
does not compute a pose or query the optional
[IMotionDataProvider](Source/ProjectMotionSystem/Public/Interfaces/IMotionDataProvider.h).
For graphs that accept a computed pose, see
[animation input](../../Resources/ProjectAnimation/README.md#in-character-wiring-point).
Hero uses the [Motion Matching bridge](../../Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#motionmatching-adapter-flow).

### For Trees/Props

```cpp
// Just add the component
UPROPERTY()
UProceduralSwayComponent* SwayComponent;

// Configure in editor or code
SwayComponent->SwayAmplitude = 10.0f;
SwayComponent->SwayFrequency = 0.3f;
SwayComponent->WindDirection = FVector(1, 0, 0);
```

## Dependencies

See the [module rules](Source/ProjectMotionSystem/ProjectMotionSystem.Build.cs).

## Related Documentation

- [Animation System Overview](../../../docs/animation/README.md)
- [Motion Modes and Chaos Notes](docs/motion_modes.md)
