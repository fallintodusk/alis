# ProjectSinglePlay

## 1. Purpose

[Gameplay](../README.md) plugin for single-player sessions.
[ASinglePlayerGameMode](Source/ProjectSinglePlay/Public/SinglePlayerGameMode.h)
derives from Unreal's `AGameModeBase`. It selects a mode, spawns the
[definition-driven pawn](#85-character-definition-selection) and initializes
features.

Scenario selection, ownership, lifecycle, and packaged acceptance are defined
in the [scenario guide](docs/scenario_orchestration.md).

## 2. Position in ALIS architecture

World settings or the [travel URL](#71-travel-example-world-stays-agnostic)
select the game mode. [Mode configuration](#8-modeconfig---pure-c-registry-agent-editable)
controls the session. Character selection and [traversal](#86-traversal-selection)
are independent options.

## 3. Activation strategy

The [project](../../../Alis.uproject) enables the plugin. The
[descriptor](ProjectSinglePlay.uplugin) defines module loading phases and
client restrictions. See [Orchestrator](../../Boot/Orchestrator/README.md)
for installed plugin activation.

## 4. Responsibilities

The runtime module handles selection, spawn and possession. It initializes
features through [ProjectFeature](../../Features/ProjectFeature/README.md).
`ProjectSinglePlayClient` supplies the controller and UI bindings.

## 5. Non-responsibilities

Features own their mechanics and attach their components.
[ProjectCharacter](../ProjectCharacter/README.md)
owns Hero's input, movement and view. [World plugins](../../World/README.md)
own map content and partition layout.

## 6. Dependencies

The [runtime](Source/ProjectSinglePlay/ProjectSinglePlay.Build.cs) and
[client](Source/ProjectSinglePlayClient/ProjectSinglePlayClient.Build.cs)
module rules define build dependencies. The runtime declares
[ProjectGameplay](../ProjectGameplay/README.md) as a module dependency.

## 7. Mode lifecycle (URL-based selection)

Single-player mode is chosen through URL options and a data-driven `FSinglePlayModeConfig` structure.

### 7.1. Travel example (world stays agnostic)

```cpp
// Travel with GameMode in URL (world stays agnostic)
// IMPORTANT: UClass name does NOT include 'A' prefix (that's C++ only, not in UE reflection)
// IMPORTANT: Use '?' separator for ALL options (not '&' like web URLs)
// IMPORTANT: 'game=' option should come LAST (UE parser reads value to end-of-string)
GetWorld()->ServerTravel("City17?Mode=Medium?game=/Script/ProjectSinglePlay.SinglePlayerGameMode");
```

### 7.1.1. URL Game Mode Syntax Reference

**Full class path format:**
```
?game=/Script/<ModuleName>.<ClassName>
```

**Key rules:**
- UClass name does NOT include 'A' prefix (C++ `ASinglePlayerGameMode` -> UClass `SinglePlayerGameMode`)
- Use `?` separator for ALL URL options (not `&` like web URLs)
- `game=` option must come LAST (UE parser reads this value to end-of-string)

**Correct:**
```
City17?Mode=Medium?game=/Script/ProjectSinglePlay.SinglePlayerGameMode
```

**Wrong (common mistakes):**
```
City17?game=/Script/ProjectSinglePlay.ASinglePlayerGameMode  <- A prefix (WRONG)
City17?game=/Script/ProjectSinglePlay.SinglePlayerGameMode&Mode=Medium  <- & separator (WRONG)
City17?game=/Script/ProjectSinglePlay.SinglePlayerGameMode?Mode=Medium  <- game= not last (WRONG)
```

**UE Source references (UE_PATH from scripts/config/ue_path.conf):**
- `UGameInstance::CreateGameModeForURL` - Engine/Source/Runtime/Engine/Private/GameInstance.cpp:1490
- `UGameMapsSettings::GetGameModeForName` - Engine/Source/Runtime/EngineSettings/Private/EngineSettingsModule.cpp:117
- `LoadClass<AGameModeBase>` call at GameInstance.cpp:1521

### 7.2. GameMode lifecycle hooks

[SinglePlayerGameMode](Source/ProjectSinglePlay/Private/SinglePlayerGameMode.cpp)
coordinates startup in both map loads and running worlds.

1. `InitGame` resolves the mode, character, traversal and scenario options.
2. `HandleStartingNewPlayer_Implementation` defers an unpossessed player's
   start until world BeginPlay when partition streaming requires it. After
   Unreal starts the player, `InitializePlayerPawn` handles pawn setup.
3. `BeginPlay` verifies features. This check can precede a deferred spawn.

See [character selection](#85-character-definition-selection) for spawn
validation and [camera binding](../ProjectCharacter/docs/design.md#first-person-eye)
for possession after assembly.

## 8. ModeConfig - Pure C++ Registry (Agent-Editable)

Mode configurations are defined in pure C++ for full agent editability (no UAssets required).

### 8.1. FSinglePlayModeConfig struct

[Mode fields](Source/ProjectSinglePlay/Public/SinglePlayModeConfig.h)
describe the controller and features. The character definition selects the pawn.

### 8.2. Defining modes (SinglePlayModeDefaults.cpp)

[Mode defaults](Source/ProjectSinglePlay/Private/SinglePlayModeDefaults.cpp)
contain the registered presets and their controller class paths.

### 8.3. Adding a new mode

1. Open `SinglePlayModeDefaults.cpp`
2. Add a new `DEFINE_SINGLEPLAY_MODE` block
3. Rebuild the plugin
4. Use via URL: `?Mode=YourModeName`

### 8.4. Registry API

```cpp
// Find a mode by name
const FSinglePlayModeConfig* Config = FSinglePlayModeRegistry::FindMode(FName("Medium"));

// Check if mode exists
bool bExists = FSinglePlayModeRegistry::HasMode(FName("Hardcore"));

// Get all registered modes (for example Beginner, Medium, Hardcore)
TArray<FName> AllModes = FSinglePlayModeRegistry::GetAllModeNames();
```

### 8.5. Character definition selection

[Spawn code](Source/ProjectSinglePlay/Private/SinglePlayerGameModeSpawn.cpp)
uses the selected ObjectDefinition. Hero supplies the
[definition-driven character](../ProjectCharacter/docs/design.md#definition-driven-character-system-skeletal-assembly-framework).

- `?CharacterDefinition=Hero` selects an ObjectDefinition by name
- `?CharacterDefinition=ObjectDefinition:Hero` accepts the full primary asset ID
- Omitting the option selects `ObjectDefinition:Hero`

GameMode owns spawn and possession. In a partitioned world it activates the
destination before asking Unreal to place the pawn. Unreal can adjust an
obstructed position. After ProjectObject applies the definition, GameMode checks
the pawn's final movement body for blocking overlaps before possession. A
displaced walking character also needs walkable support. Preview flight permits
airborne placement with the same collision clearance.
Spawn is fail-closed: an invalid effective definition returns no pawn, and a
definition that resolves to a non-pawn actor is logged, destroyed, and rejected.
`DefaultPawnClass` is not a character fallback or a mode configuration field.

Run `Project.SinglePlay.Spawn.FinalPawnCollision` in a standalone SinglePlay
world with the Hero. Replay with default traversal and `?Traversal=PreviewFlight`
to check an enlarged capsule beside a wall and an obstructed airborne start.

### 8.6. Traversal selection

Traversal is an optional, generic experience policy carried through the normal
loading URL:

```text
?Traversal=PreviewFlight
```

- Missing `Traversal`, including a wrong-case key, resolves silently to `Default`.
- The value `PreviewFlight` is case-sensitive and selects native Character Movement
  flying for the session.
- An unknown value logs one ProjectSinglePlay warning and fails closed to `Default`.
- The policy is applied after normal pawn initialization and again after respawn.
- Application uses Engine `ACharacter` and `UCharacterMovementComponent` only;
  ProjectSinglePlay does not depend on ProjectCharacter.

World or product descriptors may select the policy, but no world identity or
world-specific branch belongs in this plugin.

### 8.7. JSON Override Support (Optional)

Modes can be extended or overridden via JSON without recompiling.

**Location:** `Plugins/Gameplay/ProjectSinglePlay/Data/ModeOverrides.json`

**Format:**
```json
{
  "$schema": "Schemas/single_play_mode_overrides.schema.json",
  "modes": [
    {
      "modeName": "Medium",
      "featureConfigs": {
        "Difficulty": "{\"level\":\"normal\",\"damageMultiplier\":1.0}"
      }
    },
    {
      "modeName": "Survival",
      "requiredFeaturePlugins": [
        "ProjectCombat",
        "ProjectInventory"
      ],
      "featureNames": [
        "Combat",
        "Inventory",
        "Hunger",
        "Thirst"
      ],
      "featureConfigs": {
        "Hunger": "{\"enabled\":true}",
        "Thirst": "{\"enabled\":true}"
      }
    }
  ]
}
```

**Behavior:**
- Loaded automatically during registry initialization (if file exists)
- Merges with C++ definitions (JSON values override C++ values per-key)
- New modes can be added via JSON (not just overrides)
- Supported mode fields are `modeName`, `playerControllerClass`,
  `requiredFeaturePlugins`, `featureNames`, and `featureConfigs`
- The root `$schema` field is required and must point at the checked-in schema
- Unknown fields, wrong value types, invalid soft paths, and empty names are
  logged as errors; the invalid mode entry is skipped instead of being
  partially applied

**Example file:** `Plugins/Gameplay/ProjectSinglePlay/Data/ModeOverrides.example.json`

## 9. World dependency pattern

Two options for how worlds relate to ProjectSinglePlay:

* **Option A** - compile-time binding:
  * World depends on ProjectSinglePlay (.uplugin).
  * GameMode is declared in World Settings.

* **Option B** - runtime binding (recommended):
  * World is agnostic of ProjectSinglePlay.
  * GameMode is specified via URL at travel time.
  * Same world can run single-player or online by changing only the travel URL.

Recommended default: **Option B**, especially for shared tiles that can host both single-player and online experiences.

World plugins:
* Own World Partition maps and data layers.
* Optionally reference single-player GameMode in World Settings (Option A).
* Or remain neutral and let travel URLs decide (Option B).

## 10. Determinism and configuration

ProjectSinglePlay must keep single-player behavior deterministic and predictable:

* Core rules (movement speeds, health, stamina, basic damage handling) live:
  * In this plugin, or
  * In feature plugins controlled here via configuration.
* Tile/world differences (lighting, geometry, spawn positions, encounter density) live:
  * In world manifests and data layers, not in GameMode code.

Configuration guidelines:

* **Mode definitions live in C++** (`SinglePlayModeDefaults.cpp`) for agent editability
* Use `FSinglePlayModeConfig.FeatureConfigs` to pass per-feature JSON settings:
  * Difficulty presets
  * Allowed mechanics (for example toggling permadeath)
  * UI/UX behaviors for single-player
* Keep world-specific values out of `ASinglePlayerGameMode`:
  * They should come from world manifests instead
* JSON overrides may merge runtime configuration from the plugin `Data` directory

## 11. Guidelines for contributors and agents

### 11.1. Human responsibilities

Humans should:

* Define and review:
  * The list of supported single-player modes (for example `Beginner`, `Medium`, `Hardcore`).
  * How `FSinglePlayModeConfig` is structured and where it is stored.
  * What features are allowed in single-player and how they are configured.
* Approve any changes that:
  * Introduce new hard dependencies.
  * Change how worlds bind to GameModes.
  * Change invariants of the single-player flow.

Humans should not:

* Add direct references to specific world plugins inside ProjectSinglePlay.
* Hard-code per-city or per-tile behavior in GameMode or PlayerController.

### 11.2. Agent responsibilities

Agents may:

* **Edit `SinglePlayModeDefaults.cpp`** to add/modify/remove modes:
  * Add new `DEFINE_SINGLEPLAY_MODE` blocks
  * Modify feature configs (`FeatureConfigs` map)
  * Add feature components to attach to pawns
* Propose and adjust:
  * Feature component lists for single-player
  * Feature configuration JSON strings
  * New mode presets (Survival, Creative, etc.)
* Document:
  * Which features are mandatory for single-player

Agents must not:

* Modify `.uplugin` dependencies of ProjectSinglePlay
* Introduce hard references to world plugins (City17, others)
* Change the World Partition or tile configuration (belongs to world plugins)
* Bypass `FSinglePlayModeConfig` by hard-coding classes in GameMode
* Edit registry internals (`SinglePlayModeRegistry.cpp`) - only edit `SinglePlayModeDefaults.cpp`

### 11.3. Invariants

ProjectSinglePlay invariants:

* Worlds choose GameMode (via World Settings or URL), not the other way around.
* Features are loaded via soft references, not hard dependencies.
* Single-player logic remains deterministic and world-agnostic.
* Mode configuration for single-player is defined in `FSinglePlayModeConfig` and its data sources, not scattered across code.

Any change that breaks these invariants should be treated as an architectural change and documented explicitly (for example in an ADR).
