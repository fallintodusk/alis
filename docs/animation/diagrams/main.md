# First-person Hero

The arrows show runtime data flow. [ProjectSkeletalCapabilities](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#adapters)
connects the pawn to both animation paths. The fitted eye guides the owner
copy. The shared pose drives the complete character seen from outside.

```mermaid
flowchart LR
    Pawn[ProjectCharacter] -->|CMC state, gait and aim| Bridge[ProjectSkeletalCapabilities]
    Bridge -->|sample inputs and turn lag bound| Driver[Motion Matching on hidden DriverBody]
    Driver -->|IK Retargeter| World[WorldBody with shared contact]
    Obstacles[Pawn blockers] -->|VisualBodyContact| World
    World -->|leader pose| Head[Head]
    World -->|CopyPose| Local[LocalBody upper body correction]
    Obstacles -->|changed arms only| Local
    Pawn -->|fitted eye and view direction| Local
    World --> Scene[External view and shadows]
    Head --> Scene
    Local --> Owner[First-person view]
    Pawn -->|camera view| Owner
```

[Hero.json](../../../Plugins/Resources/ProjectObject/Content/Human/Hero/Hero.json)
defines mesh attachment separately. LocalBody and WorldBody are siblings
under DriverBody even though LocalBody copies WorldBody.
[Visual contact](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#world-presentation)
uses the capsule's collision responses. It changes the published poses
without moving the capsule or feeding the corrected pose back to the eye.
