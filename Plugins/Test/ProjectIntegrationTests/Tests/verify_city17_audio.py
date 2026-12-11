"""Measure the authored gramophone distance and hazard effects on the placed City17 actors."""
import json
import os
from pathlib import Path
import time
import traceback
import wave
from array import array

import unreal as ue


out = Path(os.environ["PROJECT_DEFINITION_EVIDENCE"])
out.mkdir(parents=True, exist_ok=True)
level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
results = {}


def level_rms(dest, skip_intro=True):
    with wave.open(str(dest)) as wav:
        assert wav.getsampwidth() == 2 and wav.getnframes() > wav.getframerate()
        if skip_intro:
            wav.setpos(wav.getframerate() // 3)
        samples = array("h", wav.readframes(wav.getnframes() - wav.tell()))
    return (sum(x*x for x in samples) / len(samples)) ** 0.5


def record(world, name, seconds):
    dest = out / (name + ".wav")
    assert not dest.exists()
    ue.AudioMixerLibrary.start_recording_output(world, seconds + 2)
    yield seconds
    ue.AudioMixerLibrary.stop_recording_output(world, ue.AudioRecordingExportType.WAV_FILE, name, str(out))
    yield 1
    results[name] = level_rms(dest)


def run():
    level.editor_request_begin_play()
    editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
    deadline = time.monotonic() + 150
    needed = {"Gramophone", "GasCloud", "SniperZone"}
    while time.monotonic() < deadline:
        world = editor.get_game_world()
        if world and "City17" in world.get_path_name():
            player = ue.GameplayStatics.get_player_pawn(world, 0)
            hosts = {}
            for actor in ue.GameplayStatics.get_all_actors_of_class(world, ue.Actor):
                host = actor if hasattr(actor, "get_hosted_object_definition_id") else actor.get_component_by_class(ue.ObjectDefinitionHostComponent)
                if host:
                    hosts[str(host.get_hosted_object_definition_id().primary_asset_name)] = actor
            if player and needed <= hosts.keys():
                break
        yield 0.5
    else:
        raise RuntimeError("Missing placed actors or City17 player")
    pc = ue.GameplayStatics.get_player_controller(world, 0)
    player.character_movement.set_movement_mode(ue.MovementMode.MOVE_FLYING)
    inter = player.get_component_by_class(ue.InteractionComponent)
    def move_eye(point):
        eye, _ = pc.get_player_view_point()
        player.set_actor_location(player.get_actor_location() + point - eye, False, True)
    gram = hosts["Gramophone"]
    point = ue.SystemLibrary.get_component_bounds(gram.get_components_by_class(ue.MeshComponent)[0])[0]
    for offset in (ue.Vector(95,0,15), ue.Vector(-95,0,15), ue.Vector(0,95,15)):
        move_eye(point + offset)
        yield 0.3
        pc.set_control_rotation(ue.MathLibrary.find_look_at_rotation(pc.get_player_view_point()[0], point))
        yield 0.5
        if inter.get_focused_actor() == gram:
            break
    assert inter.get_focused_actor() == gram
    start_eye, _ = pc.get_player_view_point()
    dialogue = gram.get_component_by_class(ue.ProjectDialogueComponent)
    for cmd in ("au.Debug.SoloAudio", "au.DisableAppVolume 1", "au.NeverDisableSubmixes 1"):
        ue.SystemLibrary.execute_console_command(world, cmd, pc)
    def play(choice=None):
        move_eye(start_eye)
        yield 0.3
        pc.set_control_rotation(ue.MathLibrary.find_look_at_rotation(pc.get_player_view_point()[0], point))
        yield 0.4
        assert inter.get_focused_actor() == gram and inter.begin_interact_input()
        inter.end_interact_input()
        yield 0.3
        assert dialogue.is_in_conversation() and dialogue.get_current_node_id() == "menu"
        if choice is None:
            dialogue.select_option(0)
        else:
            dialogue.select_option(2)
            assert dialogue.get_current_node_id() == "songs"
            dialogue.select_option(choice)
        yield 0.4
        component, = [c for c in gram.get_components_by_class(ue.AudioComponent) if c.is_playing()]
        dialogue.end_conversation()
        return component
    for name, distance, gain in (("near", 100, 1), ("muted", 100, 0), ("far", 2600, 1), ("restored", 100, 1)):
        # A silent one-shot can be retired by the mixer. Start the authored track for each measurement.
        component = yield from play()
        source = component.get_world_location()
        overrides = component.get_editor_property("attenuation_overrides")
        results.update(source=component.sound.get_path_name(), inner=overrides.attenuation_shape_extents.x,
                       falloff=overrides.falloff_distance, override=component.get_editor_property("override_attenuation"))
        assert results["override"] and (results["inner"], results["falloff"]) == (200, 2000)
        if name == "near":
            ue.SystemLibrary.execute_console_command(world, "AudioSoloSoundWave " + component.sound.get_name(), pc)
        move_eye(source + ue.Vector(0, 0, distance))
        component.set_volume_multiplier(gain)
        yield 0.8
        actual = (pc.get_player_view_point()[0] - source).length()
        results[name + "_cm"] = actual
        assert abs(actual - distance) < 15, (name, actual)
        yield from record(world, name, 3)
    (out / "gramophone.json").write_text(json.dumps(results, indent=2))
    assert min(results["near"], results["restored"]) > max(5, 5*max(results["far"], results["muted"]))
    expected = json.loads(Path(os.environ["PROJECT_DEFINITION_EXPECTED"]).read_bytes())
    preset, = [r for r in expected if r["id"] == "AUDIO_Gramophone"]
    repo = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
    tracks = json.loads((repo / preset["source_path"]).read_bytes())["tracks"]
    assert results["source"] == tracks[0]["sound"]
    for index, track in enumerate(tracks[1:], 1):
        component = yield from play(index)
        assert component.sound.get_path_name() == track["sound"]
        ue.SystemLibrary.execute_console_command(world, "AudioSoloSoundWave " + component.sound.get_name(), pc)
        move_eye(component.get_world_location() + ue.Vector(0, 0, 100))
        yield 1
        yield from record(world, track["id"], 4)
        component.set_volume_multiplier(0)
        yield 0.8
        muted = track["id"] + "-muted"
        yield from record(world, muted, 3)
        assert results[track["id"]] > max(5, 5*results[muted]), track["id"]
    asc = player.get_component_by_class(ue.AbilitySystemComponent)
    def vitals():
        values = {}
        for attr in asc.get_all_attributes():
            value, found = asc.get_gameplay_attribute_value(attr)
            if found:
                values[str(attr.attribute_name)] = value
        return values
    for identity in ("GasCloud", "SniperZone"):
        host = hosts[identity]
        center, extent, _ = ue.SystemLibrary.get_component_bounds(host.get_component_by_class(ue.BoxComponent))
        outside = center + ue.Vector(0, 0, extent.z + 1000)
        player.set_actor_location(outside, False, True)
        yield 1
        assert not host.is_overlapping_actor(player), f"Player still inside {identity}"
        before = vitals()
        if identity == "SniperZone":
            ue.SystemLibrary.execute_console_command(world, "AudioSoloSoundWave sniper_shot", pc)
            yield from record(world, "sniper-outside", 2)
            ue.AudioMixerLibrary.start_recording_output(world, 3)
        player.set_actor_location(center, False, True)
        yield 1.4 if identity == "GasCloud" else 0.45
        inside = vitals()
        assert host.is_overlapping_actor(player) and inside["Condition"] < before["Condition"]
        player.set_actor_location(outside, False, True)
        yield 1.2
        after = vitals()
        (out / (identity + ".json")).write_text(json.dumps(dict(before=before, inside=inside, after=after), indent=2))
        assert not host.is_overlapping_actor(player)
        if identity == "GasCloud":
            assert inside["Poisoned"] >= 0.69 and after["MovementSpeedMultiplier"] > inside["MovementSpeedMultiplier"]
        else:
            ue.AudioMixerLibrary.stop_recording_output(world, ue.AudioRecordingExportType.WAV_FILE, "sniper", str(out))
            yield 1
            results["sniper"] = level_rms(out / "sniper.wav", skip_intro=False)
            assert results["sniper"] > max(5, 5 * results["sniper-outside"])
            assert inside["Bleeding"] > before["Bleeding"]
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
        (out / "passed.json").write_text(json.dumps(results, indent=2))
    except Exception:
        (out / "failure.txt").write_text(traceback.format_exc())
    ue.unregister_slate_post_tick_callback(handle)
    ue.SystemLibrary.quit_editor()

handle = ue.register_slate_post_tick_callback(tick)
