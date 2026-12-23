# Consolidate player settings ownership and runtime application

Status: Backlog. Source reviewed on 2026-12-21. Runtime verification pending.

## Why this matters

A player who turns off VSync in the menu should keep that choice when loading
an older inventory save. Today the menu and the save loader can both change
the same graphics settings. The code shows how an overwrite could happen.
It has not been reproduced in a running game.

## Evidence

- The [menu service](../../../Plugins/UI/ProjectSettingsUI/Source/ProjectSettingsUI/Private/ProjectSettingsService.cpp#L19-L93)
  already loads, applies and resets preferences. It uses Unreal's graphics
  settings and custom sections in `GameUserSettings.ini`. The separate
  [ProjectSettings module](../../../Plugins/Systems/ProjectSettings/Source/ProjectSettings/Private/ProjectSettingsModule.cpp)
  has empty startup and shutdown methods.
- In [standalone play](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Helpers/InventorySaveHelper.cpp#L101-L126),
  [inventory startup](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent.cpp#L107-L112)
  can [load an existing autosave](../../../Plugins/Features/ProjectInventory/Source/ProjectInventory/Private/Components/ProjectInventoryComponent.cpp#L504-L530).
  [Loading the slot](../../../Plugins/Systems/ProjectSave/Source/ProjectSave/Private/ProjectSaveSubsystem.cpp#L54-L59)
  [reapplies saved graphics](../../../Plugins/Systems/ProjectSave/Source/ProjectSave/Private/ProjectSaveSubsystem.cpp#L333-L355),
  including VSync, resolution, fullscreen mode and overall quality capped at High.
  This runs independently of [first-run hardware defaults](../../../Source/Alis/Private/AlisGI.cpp#L18-L88).
- The [audio and gameplay handlers](../../../Plugins/UI/ProjectSettingsUI/Source/ProjectSettingsUI/Private/ProjectSettingsService.cpp#L284-L317)
  write volume, mouse inversion and hints to the INI file. Their effects on
  sound, input and hints remain unverified. The [widget](../../../Plugins/UI/ProjectSettingsUI/Source/ProjectSettingsUI/Private/ProjectSettingsRootWidget.cpp#L427-L439)
  marks pending values as saved without receiving an apply result.

## Proposed ownership

- Move the existing service and change detection into `ProjectSettings`.
  Expose a [ProjectCore interface](../../../docs/architecture/plugin_rules.md#dependency-rules)
  for consumers. Keep controls and pending edits in `ProjectSettingsUI`.
- Initialize preferences at game startup, apply them as each consumer becomes
  available and release bindings at shutdown. Reuse Unreal's settings storage
  and preserve first-run detection. Define validation, defaults and how the
  menu reports failed changes.
- Keep progress and explicitly profile-specific data in `ProjectSave`.
  Remove its independent application of device preferences. Preserve existing
  progress when loading older slots.

## Acceptance checks

- [ ] With an existing autosave that has VSync enabled, disable VSync in the
  menu. Verify the live setting immediately, after entering single-player
  and after restarting without opening the menu. Check resolution, window
  mode and quality also survive, and inventory still loads.
- [ ] Change volume, mouse inversion and hints. Verify audible output, camera
  direction and hint visibility in play, then repeat after restart.
- [ ] Verify first launch and reset produce the intended defaults. Reject
  invalid changes without losing working values or showing false success.
