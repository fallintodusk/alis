# Interaction backlog

**Cancelled 2026-12-21.** The December interaction work superseded this
checklist. The December 9 player-input tests recorded 42 hinge movements
and 20 slides, including the kitchen cabinet doors and bedside drawer.

The December 9 transforms showed only yaw changes. The
[stove door](../../../Plugins/Resources/ProjectObject/Content/HumanMade/Device/Cook/Stove/GasCooker/GasCooker_2/GasCooker_Stove.json#L35-L43)
turned from 0 to -90 degrees. The
[toilet seat and lid](../../../Plugins/Resources/ProjectObject/Content/HumanMade/Building/Sanitation_Hygiene/SanitaryWare/Toilet/Toilet_4/Toilet_Base.json#L33-L51)
each turned from -30 to -130 degrees. This matches the
[kinematic driver](../../../Plugins/Systems/ProjectMotionSystem/Source/ProjectMotionSystem/Private/MotionDrivers/Kinematic/RotatorKinematicDriver.cpp#L107-L109).
The movement checks did not verify opening direction.

The placement ideas and legacy cleanup notes identified no specific current
blocker. Revisit individual issues only if they recur during play. For a
sideways swing, reproduce it on the standalone definition, inspect the mesh
pivot and parent orientation, then check the opening arc and return to the
closed pose before deciding whether the shared driver needs an axis setting.
