# Build Commands & Targets

Build system reference for the configured ALIS Unreal Engine baseline.

---

## Build Targets

| Target | Purpose | Server Code | Rendering | Use Case |
|--------|---------|-------------|-----------|----------|
| **AlisEditor** | Development editor | [OK] Yes | [OK] Yes | Development, testing, content creation |
| **Alis** | Full game | [OK] Yes | [OK] Yes | Standalone game, listen server |
| **AlisClient** | Client-only | [X] No | [OK] Yes | Connect to dedicated server, optimized size |
| **AlisServer** | Dedicated server | [OK] Yes | [X] No | Headless server, Linux deployment |

**Target files:** `Source/*.Target.cs` (AlisEditor.Target.cs, Alis.Target.cs, etc.)

---

## Quick Build Commands

### Via Scripts (Recommended)
```bash
# Build editor (Development)
scripts/ue/build/build.bat AlisEditor Win64 Development

# Build editor (Debug)
scripts/ue/build/build.bat AlisEditor Win64 DebugGame

# Build Game (Shipping)
scripts/ue/build/build.bat Alis Win64 Shipping

# Single module with the editor closed
scripts/ue/build/rebuild_module_safe.ps1 -ModuleName ProjectWorldEditor
```

### Engine selection

The normal build wrapper resolves the launcher-installed `UE_PATH`. That engine
distribution rejects Client and Server targets before project compilation. Do
not point daily Editor/Game builds at `UE_SOURCE_PATH`; the source engine is
reserved for release-only targets and packaging.

During development, build the affected target incrementally and run its focused
test. An unchanged cooked content set can be reused for a targeted Development
runtime check; it does not require a new Shipping cook. Package through the
release workflow when validating a release candidate or a behavior that cannot
be proved without a fresh packaged artifact.

For a Client/Server release check, resolve the configured source engine and
use the same Build.bat argument shape as the project wrapper. Do not replace
the configured engine path or edit engine installation files:

```powershell
. .\scripts\config\Resolve-UEConfig.ps1
. .\scripts\config\Sync-UBTConfig.ps1
$config = Resolve-UEConfig -ConfigDir .\scripts\config
if (-not $config.UE_SOURCE_PATH) { throw 'UE_SOURCE_PATH is required.' }
Sync-UBTConfig -ProjectRoot (Get-Location).Path
$sourceBuild = Join-Path $config.UE_SOURCE_PATH 'Engine\Build\BatchFiles\Build.bat'
$project = (Resolve-Path .\Alis.uproject).Path
& $sourceBuild AlisClient Win64 Shipping $project -NoHotReloadFromIDE
& $sourceBuild AlisServer Win64 Development $project -NoHotReloadFromIDE
```

### Via Visual Studio
1. Open `Alis.sln`
2. Select build configuration (dropdown):
   - `Development Editor` (recommended for development)
   - `DebugGame Editor` (slower, full debugging)
   - `Shipping` (optimized, no debug symbols)
3. Build: `Ctrl+Shift+B`

### Via Unreal Editor
1. Right-click `Alis.uproject` -> "Generate Visual Studio project files"
2. Launch Unreal Editor (auto-compiles on startup)
3. For packaged builds: File -> Package Project -> Windows/Linux

---

## Build Configurations

| Configuration | Optimization | Debug Symbols | Logging | Use Case |
|---------------|--------------|---------------|---------|----------|
| **DebugGame** | None | Full | Verbose | Deep debugging |
| **Development** | Medium | Yes | Normal | Daily development |
| **Shipping** | Full | No | Minimal | Production release |
| **Test** | Full | Yes | Normal | Automated testing |

---

## Fast Iteration Techniques

### Incremental cook diagnostics

Reuse unchanged cooked content when possible. For a local Win64 cook
comparison, reserve [exclusive access](../testing/automation.md#plan-the-editor-batch)
and use the configured Launcher editor. Keep the platform, map list, plugin
selection and `-NoAssetRegistryCache` fixed unless testing one of those inputs.

Use both a dedicated `-ZenStoreProject=<unique-local-id>` and a disposable
`-OutputDir=<repo>/tmp/<run>/Cooked/[Platform]` for the whole comparison.
The output directory alone does not isolate the Zen operation log. Use
`-zenstore -ForceRecook` on the Cook commandlet to establish a reference,
then `-zenstore -iterate` to measure reuse. Confirm the log reports enabled
incremental cook dependencies, an incremental cook and package skip counts.
Measure launch through exit separately from staging.

For changes to dependency handling, run
[`-IncrementalValidate`](https://dev.epicgames.com/documentation/unreal-engine/cplusplus-cooking-development-reference)
on the incremental inputs and check for false skips. Compare the changed
package set with a fresh cook, including removals. Check `AssetRegistry.bin`
for runtime membership. UE can retain previous entries in
`DevelopmentAssetRegistry.bin` for incremental work. Use a fresh cook when
validating development metadata after removing a root. Keep the release
cook, IoStore checks and packaged runtime evidence independent.

### C++ iteration

For automated tests, [plan one offscreen session](../testing/automation.md#plan-the-editor-batch).
The [development loop](../testing/automation.md#exact-development-loop) covers
Live Coding for function bodies and when to restart the editor.

For a compile check confined to one module, use the [module command](#via-scripts-recommended)
with the name from its `<Module>.Build.cs` file. When a public interface
changes, [build AlisEditor incrementally](../../scripts/ue/standalone/build.ps1)
so UnrealBuildTool checks affected consumers too.

---

## Validation Without Build

Fast syntax/validation checks (no full compile):

```bash
# Validate C++ reflection markup (30 sec)
scripts/ue/check/validate_uht.bat

# Compile all Blueprints (2-5 min)
scripts/ue/check/validate_blueprints.bat

# Run data validation (1-3 min)
scripts/ue/check/validate_assets.bat

# Or via Make (all checks)
make check
make check-uht
make check-blueprints
make check-assets
```

**Use before commits** - catches errors without 15+ min full build.

Details: [scripts/docs/architecture.md](../../scripts/docs/architecture.md)

---

## WSL Usage (Windows Subsystem for Linux)

If you work from WSL, the Makefile includes wrappers to invoke Windows UE tools via `cmd.exe` with correct Windows paths:

- Works automatically from WSL
  - `make check-uht` -> Runs UHT via Windows UnrealBuildTool (cmd.exe)
  - `make generate`, `make build-editor`, `make build-game`, `make build-server`, `make build-module MODULE=<Name>` -> Calls `Build.bat` via cmd.exe
  - `make open` -> Launches `UnrealEditor.exe` with the project path

- Prints PowerShell commands (you run them manually)
  - `make check-blueprints` and `make check-assets` print exact `UnrealEditor-Cmd.exe` commands; run them in Windows PowerShell for reliability. Logs are written under `Saved/Validation/Reports/`.

- UE path configuration
  - Copy `scripts/config/ue_path.conf.example` to the ignored
    `scripts/config/ue_path.local.conf`, then set the local Launcher path matching this checkout
  - Verify from PowerShell: `Test-Path "$env:UE_PATH/Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.exe"`

- Quick example (from WSL)
  - `make check` -> Runs UHT, then prints PowerShell commands for BP/DataValidation
  - To execute BP compile in PowerShell: `scripts\ue\check\validate_blueprints.bat`

Note: Some echoed commands may show a stylized `C:` glyph when printed from WSL; this is a display artifact and does not affect execution in PowerShell.

---

## Troubleshooting
 
 ### Quick Diagnosis
 
 **C++ Compiler Errors:**
 ```
 Error C2065: undeclared identifier
 Error C2664: cannot convert argument
 Error C4430: missing type specifier
 ```
 **Resolution:**
 1. Check `#include` statements.
 2. Verify module dependencies in `.Build.cs`.
 3. Rebuild single module: `rebuild_module_safe.ps1 -ModuleName <name>`.
 
 **UHT (Unreal Header Tool) Errors:**
 ```
 Error: UPROPERTY/UFUNCTION issues
 Error: Missing GENERATED_BODY()
 ```
 **Resolution:**
 1. Run fast validation: `scripts/ue/check/validate_uht.bat`.
 2. Check reflection macros (UCLASS, UPROPERTY, UFUNCTION).
 3. Check [module export macros](../architecture/conventions.md#api-macros).
 
 **Linker Errors:**
 ```
 Error LNK2019: unresolved external symbol
 ```
 **Resolution:**
 1. Check module is listed in `.Build.cs` dependencies.
 2. Rebuild dependent modules.
 
 **Feature Plugin Not Compiling:**
 - CRITICAL Rules (4):
   1. Asset name = Plugin name EXACTLY.
   2. Location: `Plugins/Features/<Name>/Content/<Name>.uasset`.
   3. .uplugin path: `"FeatureData": "/<Name>/<Name>.<Name>"`.
   4. API macro: `<NAME>_API` (UPPERCASE).
 
 ### Build Fails: "Cannot open file 'UnrealEditor-Alis.lib'"
 Check the first build failure and confirm the target and configuration.
 If a module build needs a missing library, close the editor and build
 the [editor target](#via-scripts-recommended) to include its prerequisites.
 Preserve the build intermediates for incremental compilation.
 
 ### Build Fails: "API macro not found"
 **Cause:** Module API macro missing or wrong case
 
 **Fix:**
 Check the [generated API macro](../architecture/conventions.md#api-macros)
 against the module name, for example `PROJECTWORLDEDITOR_API`.
 Verify the consumer declares the dependency in its `.Build.cs` file.
 
### Slow C++ builds

Check the UnrealBuildTool log for the executor, compile and link actions,
and any memory limit on concurrency. Compare the same target and change
with a warm cache. Record total wall time separately from executor time.
The [project build configuration](../../scripts/config/BuildConfiguration.xml)
owns memory and parallelism limits. Keep the engine installation unchanged.
 
 ### "UE path not found"
 **Cause:** the configured Unreal Engine is not detected
 
 **Fix:**
 ```powershell
 # Create config
 Copy-Item scripts/config/ue_path.conf.example scripts/config/ue_path.local.conf
 
 # Edit ue_path.local.conf with an unquoted launcher path, for example:
 # UE_PATH=<launcher-engine-root>
 ```
 
 ### GameFeature Plugin Not Compiling
 **Cause:** Incorrect asset naming or location
 
 **Fix:** See [docs/architecture/conventions.md#gamefeature-requirements](../architecture/conventions.md#gamefeature-requirements)

---

## Build Artifacts

The main editor module builds to `Binaries/Win64/UnrealEditor-Alis.dll`.
Plugin editor binaries live under `<Plugin>/Binaries/Win64/`.

UnrealBuildTool reuses object files and generated headers in `Intermediate/Build/`.
Use the build output to locate its log. The editor writes `Saved/Logs/Alis.log`.

---

## Continuous Integration

See the [CI router](../ci/README.md) for the checks hosted by GitHub. Unreal
build, test, and package commands remain with their local owners.

---

## Quick Reference

**Scripts location:** `scripts/ue/build/`
**Machine-local config:** `scripts/config/ue_path.local.conf`
**Module rebuild:** `scripts/ue/build/rebuild_module_safe.ps1`
**Validation:** `scripts/ue/check/validate_*.bat`

For timing comparisons, follow the [measurement guidance](#slow-c-builds).
