# ProjectEditorCore

Shared editor abstractions for decoupled plugin communication.

## Purpose

Provides delegates and interfaces that editor plugins can use without depending on each other directly. This follows the Dependency Inversion Principle (DIP) from SOLID.

## Delegates

### FDefinitionEvents::OnDefinitionRegenerated()

Broadcast when a definition asset (UObjectDefinition or other definition assets) is regenerated from JSON.

```cpp
#include "DefinitionEvents.h"

// Subscribe (in ProjectPlacementEditor)
FDefinitionEvents::OnDefinitionRegenerated().AddUObject(
    this, &UDefinitionActorSyncSubsystem::OnDefinitionRegenerated);

// Broadcast (in ProjectDefinitionGenerator)
FDefinitionEvents::OnDefinitionRegenerated().Broadcast(TypeName, Asset);
```

**Architecture:**

```
ProjectEditorCore (this plugin)
+-- FDefinitionEvents::OnDefinitionRegenerated()
         ^                    ^
         |                    |
ProjectDefinitionGenerator    ProjectPlacementEditor
(broadcasts)                  (subscribes)
```

## Editor commands and discovery

The browser invokes `ProjectDefinitionCommands::RegenerateFromSource` synchronously when
a generator has bound it. The generator owns source selection and reports the result.
Successful publication separately broadcasts `OnDefinitionRegenerated` to subscribers.

`FDefinitionSourceReader` launches the [shared schema reader](../../../scripts/ue/check/data/_lib/definition_sources.py)
for generation and reference repair. The reader owns publisher routing. The calling plugin
owns its writes. ProjectEditorCore is editor-only.

Distribute the reader and its sibling modules at their project-relative paths, together
with the [Python selector](../../../scripts/config/schema_python.py) used by the editor
and Git hook. UnrealBuildTool supplies the editor's engine interpreter relative to the
engine root. The editor can also start the selector through PATH.
The selector probes the running interpreter first. When needed it asks Epic's
`PythonVersions.bat` for the configured Win64 interpreter, then tries PATH.
Install `jsonschema>=4.18` and `referencing` together in one supported environment.
If the engine config is unreadable or malformed, the selector still probes the other
interpreters. If none qualifies, generation and reference repair stop before writing
and report the lookup failures.

## Adding New Delegates

1. Declare delegate type in a new header (e.g., `FOnSomethingHappened`)
2. Add static accessor in a class (pattern from `DefinitionEvents.h`)
3. Document in this README
4. Add to plugin dependencies in consuming modules
