# Project Integration Tests

Editor-only automation harness for cross-plugin integration scenarios. Standalone `UnrealEditor -game` runners explicitly preload the editor-built module before dispatching automation, while Game, Client, Server, and Shipping target graphs remain unaffected. The plugin owns long-running PIE and standalone-game flows and provides a home for future simulated end-to-end checks. Additional modules can be added for specialized domains (for example networking or saves) without impacting packaged runtime builds.

## Definition acceptance

Run [the inventory check](Tests/definition_acceptance_inventory.py) with the checkout and an output JSON path before isolating generated packages. Set `PROJECT_DEFINITION_EXPECTED` to that file and `PROJECT_DEFINITION_EVIDENCE` to a new empty directory for each run. Launch [the reload check](Tests/verify_definition_reload.py) through the Unreal Python commandlet before and after generation. It exports reflected properties and resolves each expected package and its dependencies.

The [watcher scenario](Tests/verify_definition_watcher.py) edits test inputs and exercises the visible editor notification buttons. It requires a disposable project copy with `PROJECT_DISPOSABLE_DEFINITION_ROOT` pointing to its root. Start the [object scenario](Tests/verify_definition_pie.py), [placed audio scenario](Tests/verify_city17_audio.py) and [story locks](Tests/verify_city17_story.py) in separate rendered editor sessions with menu auto-play set to City17.

Run both comparisons with the checkout and accepted inventory JSON. Pass the [outcome comparison](Tests/compare_definition_outcomes.py) the base `objects.json` and any targeted rerun receipts in run order. It requires a mesh realization result for every inventoried design and compares pickups, locks, motion endpoints, container contents and generated loot to their sources. Pass [the frame comparison](Tests/compare_definition_frames.py) the corresponding evidence directories using Python with Pillow and NumPy. It requires four frames from the latest receipt for each authored design with visible geometry. Use `--output` to select the comparison report path. [Completeness controls](Tests/test_definition_acceptance.py) cover missing receipts and frames.

The story scenario records the possessed pawn crossing the placed doors. The object scenario uses the same pawn for ordinary doors and exercises a disconnected pickup as a negative control.

[The city listener scenario](Tests/verify_city_listener.py) uses `PROJECT_ACCEPTANCE_CITY` and writes the listener WAV and mute/restore times. In a disposable copy, regenerate the ambience with either the wind gain or both bird gains set to zero. Run [the listener comparison](Tests/compare_city_listener.py) with the evidence directory and remaining voice (`wind` or `bird`). Restore the original recipe and regenerate before comparing production outputs.

Use the [item localization scenario](Tests/verify_item_localization.py) after a clean rebuild in a disposable copy. Gather and export the Game target, set the two `Cap` entries in `en-US` to `Localized cap` and `Localized cap description`, then place the edited PO under the configured import source and run import and compile. The scenario reads both fields from the actual inventory tooltip and verifies source fallback in the native culture.
