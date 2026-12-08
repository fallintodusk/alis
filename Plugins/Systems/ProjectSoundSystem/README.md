# ProjectSoundSystem

Audio subsystem and sound orchestration for the Alis project.

## Purpose

Owns game-wide playback, music transitions, ambient zones, and occlusion.
[ProjectAudio](../../Resources/ProjectAudio/README.md) publishes shared audio
assets and recipes. [ProjectObject](../../Resources/ProjectObject/README.md#design-specific-resources)
owns concrete emitter definitions and sounds private to them. Territory data
owns geographic assignments. See the
[resource ownership rule](../../../docs/architecture/principles.md#resource-ownership).

### Procedural ambience

[`AProjectProceduralAmbience`](Source/ProjectSoundSystem/Public/ProjectProceduralAmbience.h)
uses a cooked recipe descriptor to assemble one transient native MetaSound on
play and stops it with the actor. A single native graph produces filtered
noise with a gust-shaped bandwidth on the audio thread. The graph schedules
a DSP voice at variable intervals. The voice generates short pitch sweeps
for small birds and longer harmonic croaks for ravens. Duration, pitch and
amplitude vary per trigger. The voice renders only during calls. When both
families are enabled, each group of three slots contains two small-bird
calls and one raven call. Each family has independent gain. The descriptor
contains the controls owned by the
[ProjectAudio source recipe](../../Resources/ProjectAudio/docs/audio_assets.md#procedural-ambience).
Set the recipe on the actor and let the level own its lifetime.

## Folder Structure

```
Source/ProjectSoundSystem/
|- Public/
|  |- Subsystems/
|  |  `- ProjectSoundSubsystem.h    # GameInstance subsystem
|  |- Components/
|  |  |- AmbientZoneComponent.h     # Triggers ambient changes
|  |  `- OcclusionComponent.h       # Audio occlusion (TODO)
|  |- Managers/
|  |  |- MusicManager.h             # Music state machine
|  |  `- AmbientManager.h           # Ambient layer blending
|  `- Interfaces/
|     `- ISoundProvider.h           # Interface for sound lookup
`- Private/
   `- ...
```

## Deliverables

### Subsystem

| Class | Description |
|-------|-------------|
| `UProjectSoundSubsystem` | GameInstance subsystem for global audio control |

### Managers

| Class | Description |
|-------|-------------|
| `UMusicManager` | Handles music state (Combat, Exploration, Menu, None) with crossfades |
| `UAmbientManager` | Blends ambient layers based on location/time |

### Components

| Component | Description |
|-----------|-------------|
| `UAmbientZoneComponent` | Volume trigger that changes ambient sound profile |
| `UOcclusionComponent` | Ray-traced audio occlusion (TODO) |

### Interfaces

| Interface | Description |
|-----------|-------------|
| `ISoundProvider` | Interface for systems that provide sound assets |

## Hard Rules

1. Use soft references to published audio assets from their owning plugin.
2. Keep SoundSystem independent of gameplay modules. Consuming features own their audio triggers.
3. Keep session-wide playback state in the GameInstance subsystem and local playback lifetime with its owner.

## Dependencies

- `ProjectCore` - Foundation interfaces, logging

## Consumers

- Game systems - Call subsystem for managed playback
- [ProjectGAS](../../Gameplay/ProjectGAS/README.md) - GameplayCues can use sound utilities
- Level Blueprints - Trigger ambient zone changes
- UI - Menu music control

## Usage

### Music Management

```cpp
// Get subsystem
if (auto* SoundSub = GetGameInstance()->GetSubsystem<UProjectSoundSubsystem>())
{
    // Transition to combat music
    SoundSub->SetMusicState(EProjectMusicState::Combat, 2.0f);

    // Fade to silence
    SoundSub->SetMusicState(EProjectMusicState::None, 1.0f);
}
```

### Ambient Zones

```cpp
// In level Blueprint or zone trigger
UPROPERTY()
UAmbientZoneComponent* AmbientZone;

// Configure
AmbientZone->AmbientProfile = InteriorAmbientProfile;
AmbientZone->BlendTime = 1.5f;

// Player enters zone -> ambient automatically transitions
```

### Direct Sound Playback

```cpp
// For one-shot sounds with project-wide settings
SoundSub->PlaySFX(ImpactSound, Location, VolumeMultiplier);

// For UI sounds (2D)
SoundSub->PlayUISound(ButtonClickSound);
```

## Music State Machine

```
       StartGame
          |
          v
    [Exploration] <---> [Combat]
          |                 |
          v                 v
       [Menu] <-------------|
          |
          v
       [None]
```

Transitions:
- **Exploration -> Combat**: Enemy detected (fast fade 0.5s)
- **Combat -> Exploration**: Combat ended (slow fade 3.0s)
- **Any -> Menu**: Pause menu opened (medium fade 1.0s)
- **Menu -> Previous**: Resume game (medium fade 1.0s)

## Orchestrator Registration

This plugin is code-only and registered via `dev_manifest.json`.

- **AlwaysOn** - Small code footprint, needed throughout game

## Documentation

- [Audio Subsystem Architecture](docs/audio_subsystem.md) - Detailed subsystem design

## Related Documentation

- [ProjectAudio](../../Resources/ProjectAudio/README.md) - Sound assets
- [Audio Assets Guide](../../Resources/ProjectAudio/docs/audio_assets.md) - Asset creation
- [ProjectGAS GameplayCues](../../Gameplay/ProjectGAS/docs/gameplay_cue.md) - GAS audio feedback
