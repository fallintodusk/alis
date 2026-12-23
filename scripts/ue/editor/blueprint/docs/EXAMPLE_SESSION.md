# Example session with Blueprint snapshots

The asset names, edits and results below are illustrative. Use assets from
your own checkout and check references in the Editor.

## Scenario: Gameplay Balancing for Enemy Blueprints

### Context
Game designer wants to rebalance all enemy Blueprints:
- Increase difficulty by 25%
- Make all enemies invincible during testing
- Verify no broken asset references

---

## Session Timeline

### Step 1: Export each enemy Blueprint

Follow the [quick start](QUICKSTART.md) once for each Blueprint. The
[exporter](../export_blueprint.py) runs on one `TEST_ASSET` per invocation.
Check each snapshot's `asset_path` and keep distinct filenames. The timestamp
has one-second resolution, so two exports in one second can overwrite a file.

For this example, the four enemies are Goblin, Orc, Troll and Dragon.

---

### Step 2: Send to Claude

**User Message to Claude:**
```
I have 4 enemy Blueprint JSON files. Please:

1. Set can_be_damaged to false for ALL enemies (testing mode)
2. Increase custom_time_dilation by 25% for each
3. Verify all asset references are valid (no "/Game/Default/" paths)
4. Return modified JSONs + validation report

[Attached: 4 JSON files]
```

**Claude Response:**
```
Validation Report:

[OK] BP_Goblin: All asset references valid
[OK] BP_Orc: All asset references valid
[WARN] BP_Troll: Uses default material "/Game/Default/M_Basic"
[OK] BP_Dragon: All asset references valid

Modifications Applied:
- can_be_damaged: true -> false (all 4 enemies)
- custom_time_dilation:
  - BP_Goblin: 1.0 -> 1.25
  - BP_Orc: 1.2 -> 1.5
  - BP_Troll: 0.8 -> 1.0
  - BP_Dragon: 1.5 -> 1.875

Recommendation: Replace BP_Troll's default material with project-specific asset.

[Returns 4 modified JSON files]
```

---

### Step 3: Review and Import

Use the same Python session as the export. Replace the illustrative
filenames with the actual edited copies.

```python
from import_blueprint import import_from_file

files = [f"blueprint_20250114_12000{i}.json" for i in range(4)]
for filename in files:
    print(import_from_file(filename, dry_run=True))
```

Inspect all four previews, including the asset paths and errors. Apply one
file at a time using the [quick start](QUICKSTART.md). Check the saved
asset before proceeding to the next.

---

### Step 4: Verify in Editor

1. Open BP_Goblin in Blueprint Editor
2. Check Details panel:
   - can_be_damaged: False
   - custom_time_dilation: 1.25
3. Compile and test in-game

---

### Step 5: Fix BP_Troll Material (Follow-up)

**User Message to Claude:**
```
BP_Troll is using "/Game/Default/M_Basic".
Available materials:
- /Game/Materials/M_Enemy_Green
- /Game/Materials/M_Enemy_Stone

Which one should BP_Troll use based on the name?
Update the JSON accordingly.
```

**Claude Response:**
```
Based on the name "Troll" (typically stone/rock creatures),
I recommend: /Game/Materials/M_Enemy_Stone

[Returns updated BP_Troll JSON with material reference changed]
```

**Import Updated JSON:**
```python
import_from_file("BP_Troll_fixed_material.json", dry_run=False)
```

---

## Session Results

### Before
| Enemy | can_be_damaged | custom_time_dilation | Material |
|-------|----------------|----------------------|----------|
| Goblin | true | 1.0 | M_Enemy_Green |
| Orc | true | 1.2 | M_Enemy_Red |
| Troll | true | 0.8 | M_Basic (default) |
| Dragon | true | 1.5 | M_Enemy_Scale |

### After
| Enemy | can_be_damaged | custom_time_dilation | Material |
|-------|----------------|----------------------|----------|
| Goblin | **false** | **1.25** | M_Enemy_Green |
| Orc | **false** | **1.5** | M_Enemy_Red |
| Troll | **false** | **1.0** | **M_Enemy_Stone** |
| Dragon | **false** | **1.875** | M_Enemy_Scale |

---

## Other Real-World Examples

### Example 2: Network Optimization

**Task:** Reduce network bandwidth for background NPCs

```
"Set net_priority to 0.5 for all NPC Blueprints
that don't have 'Boss' or 'Important' in their name"
```

### Example 3: Spawn Location Adjustment

**Task:** Move all enemy spawn points 500 units higher

```
"Increase relative_location.z by 500 for all enemy Blueprints"
```

### Example 4: Debug Mode Toggle

**Task:** Enable god mode for player testing

```
"Set can_be_damaged to false and custom_time_dilation to 0.5
for /Game/Player/BP_PlayerCharacter"
```

---

## Best Practices from This Session

1. Export all related Blueprints at once
2. Provide Claude with context about the game/project
3. Request validation in addition to modifications
4. Use dry-run for all imports
5. Document changes for team review
6. Keep original JSON exports as backups

---

## References

- [CLAUDE_WORKFLOW.md](CLAUDE_WORKFLOW.md) - More Claude usage patterns
- [USAGE.md](USAGE.md) - Detailed usage instructions
- [LIMITATIONS.md](LIMITATIONS.md) - System capabilities and limitations
