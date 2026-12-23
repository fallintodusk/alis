# Quick Start Guide

## Prerequisites

- The project's Unreal Editor with Python enabled
- A compiled Blueprint in your checkout

## Step 1: Export Blueprint to JSON

Check `TEST_ASSET` in the [exporter](../export_blueprint.py) before running it.
It names one Blueprint and may point to content absent from your checkout.
Set it to your intended asset in a local working copy. Run the following in
the Unreal Editor Python console.

```python
import runpy
import sys
from pathlib import Path
import unreal

helpers = Path(unreal.SystemLibrary.get_project_directory()) / "scripts/ue/editor/blueprint"
if str(helpers) not in sys.path:
    sys.path.insert(0, str(helpers))
snapshot = runpy.run_path(str(helpers / "export_blueprint.py"))
```

**Output:** JSON file saved to `Saved/AI_Snapshots/blueprint_YYYYMMDD_HHMMSS.json`

## Step 2: Edit JSON with Claude

Send the JSON file to Claude with your desired changes:

**Example request:**
```
"Here's my Blueprint JSON. Please change:
- custom_time_dilation to 2.0
- can_be_damaged to false
- relative_location.z to 500"
```

## Step 3: Import modified JSON back

In the same console session, list the snapshots and substitute the reviewed
filename. Keep only the properties you intend to change in the edited copy.

```python
from import_blueprint import list_available_snapshots, import_from_file
list_available_snapshots()
filename = "blueprint_20250114_120000.json"
preview = import_from_file(filename, dry_run=True)
print(preview)
```

Check the target asset and preview errors before applying. A dry run reads
properties but cannot prove they are writable. The [importer](../import_blueprint.py)
can save successful edits even if other fields fail. Review the result and
reopen the asset to verify it.

```python
result = import_from_file(filename, dry_run=False)
print(result)
```

## Common Use Cases

### 1. Batch Property Changes

Export multiple Blueprints, send to Claude for bulk editing:
```
"Set all enemy Blueprints to:
- custom_time_dilation = 1.5
- can_be_damaged = true"
```

### 2. Validation

Ask Claude to validate property values:
```
"Check this Blueprint JSON:
- Ensure all Vectors don't contain NaN/Inf
- Verify custom_time_dilation is between 0.1 and 5.0"
```

### 3. Property Discovery

```
"Show me all properties related to networking in this Blueprint"
```

## Troubleshooting

### JSON file not found

Check: `ProjectRoot/Saved/AI_Snapshots/`

### Import fails

- Verify asset_path in JSON matches actual Blueprint path
- Run with `dry_run=True` first to diagnose issues
- Check UE Output Log for specific errors

### No properties exported

- Ensure Blueprint is compiled
- Check export script ran without errors
- Verify TEST_ASSET path in export_blueprint.py

## Next Steps

- Read [LIMITATIONS.md](LIMITATIONS.md) to understand what can/cannot be exported
- See [CLAUDE_WORKFLOW.md](CLAUDE_WORKFLOW.md) for advanced Claude usage patterns
- Review [EXAMPLE_SESSION.md](EXAMPLE_SESSION.md) for real-world scenarios
