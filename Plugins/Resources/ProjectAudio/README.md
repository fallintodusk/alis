# ProjectAudio

Sound assets and audio utilities for the Alis project.

## Purpose

Contains sound assets (WAV, Cues, Attenuation, SoundClasses) and resource-facing
utilities. Managed playback lives in [ProjectSoundSystem](../../Systems/ProjectSoundSystem/README.md).

## Ownership

ProjectAudio owns independently reusable sounds, cues, and their native settings.
A sound asset whose meaning depends on one concrete object, such as a signature
sound synchronized to that object's animation, belongs beside that object in
[ProjectObject](../ProjectObject/README.md#design-specific-resources). Object
definitions select sounds and declare when to request them. ProjectSoundSystem
owns managed playback, transitions, and occlusion. See the
[resource ownership rule](../../../docs/architecture/principles.md#resource-ownership).

A shared bird call and a reusable ambience with several layers both belong here.
The `DA_OutdoorAmbience` ID preserves the published package across source renames.
The [outdoor ambience recipe](Data/ProceduralAmbient/GlobalAmbient.json) defines
a reusable wind and bird mix. A concrete emitter definition can select that mix.
The [procedural ambience contract](docs/audio_assets.md#procedural-ambience) describes
the existing cooked recipe and playback route.

## Folder Structure

```
Content/
|- SFX/                    # Sound effects
|  |- Impact/              # Hit, collision sounds
|  |- Footsteps/           # Surface-based footsteps
|  |- UI/                  # UI feedback sounds
|  |- Weapons/             # Weapon sounds
|  `- Environment/         # World object sounds
|- Ambient/                # Environmental ambient sounds
|  |- Weather/             # Rain, wind, thunder
|  |- Interior/            # Room tones, HVAC
|  `- Exterior/            # Birds, traffic, nature
|- Music/                  # Music tracks
|  |- Combat/              # Combat music
|  |- Exploration/         # Ambient exploration
|  `- Menu/                # Menu music
|- Voice/                  # Voice lines (TODO)
`- Config/                 # Audio configuration assets
   |- Attenuation/         # Sound attenuation settings
   |- Classes/             # Sound classes
   |- Mixes/               # Sound mixes
   `- Concurrency/         # Concurrency settings
```

## Asset Types

| Asset Type | Prefix | Description |
|------------|--------|-------------|
| Sound Wave | `SW_` | Raw audio file (WAV import) |
| Sound Cue | `SC_` | Layered/randomized sound |
| Sound Class | `SCL_` | Volume/priority grouping |
| Sound Mix | `SMX_` | EQ/volume adjustments |
| Sound Attenuation | `SA_` | Distance falloff settings |
| Sound Concurrency | `SCC_` | Max simultaneous sounds |
| MetaSound | `MS_` | Native procedural graph or generated tuning preset |

## Hard Rules

1. **No playback logic** - Managers and subsystems go in ProjectSoundSystem
2. **No gameplay dependencies** - Sound assets don't know about combat, vitals, etc.
3. **Use Sound Cues for variation** - Don't duplicate WAVs for randomization
4. **Consistent attenuation** - Use shared SA_ assets, don't duplicate settings

## Dependencies

The [plugin descriptor](ProjectAudio.uplugin) declares the ProjectSoundSystem
dependency. The [Runtime module](Source/ProjectAudio/ProjectAudio.Build.cs) uses
Unreal's Core, CoreUObject, and Engine modules.

## Consumers

- [ProjectSoundSystem](../../Systems/ProjectSoundSystem/README.md) - Audio subsystem, music manager
- [ProjectGAS](../../Gameplay/ProjectGAS/README.md) - GameplayCues reference sounds from here
- UI widgets - Direct sound playback for UI feedback
- Blueprints - Direct sound playback for simple cases

## Usage

### Direct Playback (Simple)

```cpp
// For simple one-shot sounds
UGameplayStatics::PlaySoundAtLocation(World, SoundCue, Location);
UGameplayStatics::PlaySound2D(World, SoundCue);
```

### Via ProjectSoundSystem (Managed)

```cpp
// For music, ambient, managed playback
if (auto* SoundSystem = GetGameInstance()->GetSubsystem<UProjectSoundSubsystem>())
{
    SoundSystem->PlayMusic(MusicTrack, FadeInTime);
    SoundSystem->SetAmbientZone(ZoneTag);
}
```

### Via GameplayCues (GAS Integration)

```cpp
// GameplayCue Notify references sound from here
// /ProjectGAS/GameplayCues/GC_Impact_Physical.uasset
// -> References /ProjectAudio/SFX/Impact/SC_Impact_Physical.uasset
```

## Module and Activation

The [plugin descriptor](ProjectAudio.uplugin) declares the ProjectAudio Runtime
module. The [project descriptor](../../../Alis.uproject) controls project enablement.

## Documentation

- [Audio Assets Guide](docs/audio_assets.md) - Detailed asset creation guide

## Related Documentation

- [ProjectSoundSystem](../../Systems/ProjectSoundSystem/README.md) - Audio playback logic
- [ProjectGAS GameplayCues](../../Gameplay/ProjectGAS/docs/gameplay_cue.md) - GAS audio feedback
