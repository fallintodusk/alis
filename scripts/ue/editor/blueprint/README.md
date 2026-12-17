# Blueprint Editor Helpers

Editor-side Blueprint tooling lives here.

Use this folder for scripts that inspect or mutate Blueprint assets in Unreal Editor or `UnrealEditor-Cmd`.
If a script validates Blueprint state without owning the edit logic, put it under `scripts/ue/check/blueprint/` instead.

## Layout

- `helpers/` - reusable Blueprint asset helpers
- `docs/` - longer-form notes for the JSON snapshot workflow
- `tests/` - diagnostics and experiments
- `deprecated/` - old one-off scripts kept only for reference
- `export_blueprint.py`, `import_blueprint.py`, `config.py` - JSON snapshot workflow

## Current Helpers

- `helpers/set_blueprint_component_transform.py`
  - edits a Blueprint component template through `SubobjectDataSubsystem`
  - use this when inherited component overrides must be changed on the asset template itself

## Usage

Generic helper via environment variables:

```bat
set ALIS_BP_ASSET_PATH=/Game/Characters/BP_ExampleCharacter
set ALIS_BP_COMPONENT_VARIABLE_NAME=Mesh
set ALIS_BP_COMPONENT_OBJECT_NAME=CharacterMesh0
set ALIS_BP_RELATIVE_LOCATION=0,0,-90
set ALIS_BP_RELATIVE_ROTATION=0,-90,0
```

Then run `UnrealEditor-Cmd` with:

```bat
-run=pythonscript -script="scripts\ue\editor\blueprint\helpers\set_blueprint_component_transform.py"
```

## Related Docs

- [docs/README.md](docs/README.md) - JSON snapshot workflow index
