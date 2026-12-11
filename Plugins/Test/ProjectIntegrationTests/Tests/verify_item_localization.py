"""Verify independent translations in the real inventory tooltip after a clean item rebuild."""
import json
import os
from pathlib import Path
import time
import traceback

import unreal as ue


out = Path(os.environ["PROJECT_DEFINITION_EVIDENCE"])
out.mkdir(parents=True, exist_ok=True)
rows = json.loads(Path(os.environ["PROJECT_DEFINITION_EXPECTED"]).read_bytes())
level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)


def tooltip_text_blocks(tooltip):
    fields = ("ItemName", "ItemDescription")
    matches = {}
    for text in ue.ObjectIterator(ue.TextBlock):
        name = text.get_name()
        if name not in fields:
            continue
        outer = text.get_outer()
        while outer and outer != tooltip:
            outer = outer.get_outer()
        if outer == tooltip:
            matches[name] = text
    return [matches[name] for name in fields]


def run():
    cap, = [r for r in rows if r["id"] == "Cap" and r["type"] == "Object"]
    definition = ue.load_asset(cap["package_name"])
    item_id = ue.SystemLibrary.get_primary_asset_id_from_object(definition)
    assert str(item_id.primary_asset_name) == "Cap"
    level.editor_request_begin_play()
    editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
    end = time.monotonic() + 150
    while time.monotonic() < end:
        world = editor.get_game_world()
        if world and "City17" in world.get_path_name():
            player = ue.GameplayStatics.get_player_pawn(world, 0)
            if player:
                break
        yield 0.3
    else:
        raise RuntimeError("City17 player unavailable")
    pc = ue.GameplayStatics.get_player_controller(world, 0)
    inventory = player.get_component_by_class(ue.ProjectInventoryComponent)
    items = [ue.LootEntry(object_id=item_id, quantity=1)]
    assert inventory.can_fit_items(items)
    inventory.add_items_batch(items)
    tooltip = ue.ProjectDefinitionAcceptanceLibrary.create_pie_item_tooltip(pc)
    assert tooltip
    tooltip.add_to_viewport(1000)
    tooltip.set_desired_size_in_viewport(ue.Vector2D(420, 230))
    tooltip.set_position_in_viewport(ue.Vector2D(30, 30))
    yield 1
    text_widgets = tooltip_text_blocks(tooltip)

    checks = {
        "ru": ["Cap", "Yellow baseball cap."],
        "en-US": ["Localized cap", "Localized cap description"],
    }
    original = ue.InternationalizationLibrary.get_current_culture()
    observed = {}
    cvar = "Localization.ForceLoadGameLocalizationInEditor"
    original_force_load = ue.SystemLibrary.get_console_variable_bool_value(cvar)
    ue.SystemLibrary.execute_console_command(world, f"{cvar} 1", pc)
    try:
        for culture, expected in checks.items():
            assert ue.InternationalizationLibrary.set_current_culture(culture, False)
            yield 1
            assert ue.ProjectDefinitionAcceptanceLibrary.bind_pie_item_tooltip(tooltip, inventory, item_id)
            yield 0.3
            visible = [str(widget.get_text()) for widget in text_widgets]
            observed[culture] = visible
            (out / "tooltip.json").write_text(json.dumps(observed, indent=2), encoding="utf-8")
            assert all(widget.is_visible() for widget in text_widgets)
            assert visible == expected, (culture, visible, expected)
            image = out / f"{culture}.png"
            ue.SystemLibrary.execute_console_command(world, f'Shot ShowUI -nosuffix filename="{image.as_posix()}"', pc)
            deadline = time.monotonic() + 8
            while not image.is_file() and time.monotonic() < deadline:
                yield 0.1
            assert image.is_file(), image
    finally:
        tooltip.remove_from_parent()
        ue.SystemLibrary.execute_console_command(world, f"{cvar} {int(original_force_load)}", pc)
        ue.InternationalizationLibrary.set_current_culture(original, False)
    level.editor_request_end_play()
    yield 2
    (out / "passed.json").write_text(json.dumps(observed, indent=2), encoding="utf-8")


actions = run()
resume = 0
busy = False


def tick(delta):
    global resume, busy
    if busy or time.monotonic() < resume:
        return
    busy = True
    try:
        resume = time.monotonic() + next(actions)
        return
    except StopIteration:
        pass
    except Exception:
        (out / "failure.txt").write_text(traceback.format_exc(), encoding="utf-8")
    finally:
        busy = False
    ue.unregister_slate_post_tick_callback(handle)
    ue.SystemLibrary.quit_editor()


handle = ue.register_slate_post_tick_callback(tick)
