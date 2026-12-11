"""Record an authored city ambience host through the PIE listener before, during and after mute."""
import json
import os
from pathlib import Path
import time
import traceback

import unreal as ue


path = Path(os.environ["PROJECT_DEFINITION_EVIDENCE"])
path.mkdir(parents=True, exist_ok=True)
city = os.environ["PROJECT_ACCEPTANCE_CITY"]
period = float(os.environ.get("PROJECT_ACCEPTANCE_AUDIBLE_SECONDS", "26"))
editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)


def run():
    level.editor_request_begin_play()
    until = time.monotonic() + 150
    while time.monotonic() < until:
        world = editor.get_game_world()
        if world and city in world.get_path_name() and ue.GameplayStatics.get_player_pawn(world, 0):
            hosts = ue.GameplayStatics.get_all_actors_of_class(world, ue.ProjectProceduralAmbience)
            if hosts:
                break
        yield 0.3
    else:
        raise RuntimeError("City player or ambience host unavailable")
    assert len(hosts) == 1
    host = hosts[0]
    component = host.audio_component
    recipe = host.get_editor_property("recipe")
    data = {"world": world.get_path_name(), "host": host.get_path_name(), "recipe": recipe.get_path_name(),
            "wind": recipe.get_editor_property("wind_gain"), "bird": recipe.get_editor_property("bird_gain"),
            "raven": recipe.get_editor_property("raven_gain")}
    assert component.is_playing()
    for cmd in ("au.Debug.SoloAudio", "au.NeverDisableSubmixes 1", "au.DisableAppVolume 1"):
        ue.SystemLibrary.execute_console_command(world, cmd)
    yield 3
    original = component.get_editor_property("volume_multiplier")
    assert original > 0
    clock = lambda: ue.GameplayStatics.get_audio_time_seconds(world)
    ue.AudioMixerLibrary.start_recording_output(world, 2 * period + 12)
    start = clock()
    try:
        yield period
        component.set_volume_multiplier(0)
        data["mute"] = clock() - start
        yield 6
        component.set_volume_multiplier(original)
        data["restore"] = clock() - start
        yield period
        data["end"] = clock() - start
        ue.AudioMixerLibrary.stop_recording_output(world, ue.AudioRecordingExportType.WAV_FILE, "listener", str(path))
    finally:
        component.set_volume_multiplier(original)
    yield 2
    assert (path / "listener.wav").is_file()
    (path / "timing.json").write_text(json.dumps(data, indent=2))
    level.editor_request_end_play()
    yield 2


actions = run()
resume = 0
def tick(delta):
    global resume
    if time.monotonic() < resume:
        return
    try:
        resume = time.monotonic() + next(actions)
        return
    except StopIteration:
        pass
    except Exception:
        (path / "failure.txt").write_text(traceback.format_exc())
    ue.unregister_slate_post_tick_callback(handle)
    ue.SystemLibrary.quit_editor()

handle = ue.register_slate_post_tick_callback(tick)
