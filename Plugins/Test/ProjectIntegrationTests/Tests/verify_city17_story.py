"""Verify the placed City17 story locks, inventory grants and authored dialogue tree transitions."""
import json
import os
import runpy
from pathlib import Path
import time
import traceback

import unreal as ue


out = Path(os.environ["PROJECT_DEFINITION_EVIDENCE"])
out.mkdir(parents=True, exist_ok=True)
level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
results = {}
passage = runpy.run_path(str(Path(__file__).with_name("definition_passage.py")))


def run():
    level.editor_request_begin_play()
    editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
    deadline = time.monotonic() + 150
    while time.monotonic() < deadline:
        world = editor.get_game_world()
        if world and "City17" in world.get_path_name() and ue.GameplayStatics.get_player_pawn(world, 0):
            break
        yield 0.3
    else:
        raise RuntimeError("City17 player unavailable")
    player = ue.GameplayStatics.get_player_pawn(world, 0)
    pc = ue.GameplayStatics.get_player_controller(world, 0)
    inv = player.get_component_by_class(ue.ProjectInventoryComponent)
    inter = player.get_component_by_class(ue.InteractionComponent)
    player.character_movement.set_movement_mode(ue.MovementMode.MOVE_FLYING)
    actors = {}
    for actor in ue.GameplayStatics.get_all_actors_of_class(world, ue.Actor):
        host = actor if hasattr(actor, "get_hosted_object_definition_id") else actor.get_component_by_class(ue.ObjectDefinitionHostComponent)
        if host:
            actors.setdefault(str(host.get_hosted_object_definition_id().primary_asset_name), []).append(actor)
    def count(name):
        return sum(e.quantity for e in inv.get_entries() if str(e.item_id.primary_asset_name) == name)
    def use(actor, hold=0.4):
        meshes = [c for c in actor.get_components_by_class(ue.MeshComponent) if c.is_visible()]
        motion = actor.get_component_by_class(ue.SpringRotatorComponent)
        if motion:
            meshes = [motion.get_interact_target_mesh()]
        for mesh in meshes:
            point, extent, _ = ue.SystemLibrary.get_component_bounds(mesh)
            for dx, dy in ((1,0), (-1,0), (0,1), (0,-1)):
                distance = min(165, max(70, 58 + abs(dx)*extent.x + abs(dy)*extent.y))
                eye = point + ue.Vector(dx*distance, dy*distance, 15)
                player.set_actor_location(player.get_actor_location() + eye - pc.get_player_view_point()[0], False, True)
                yield 0.2
                pc.set_control_rotation(ue.MathLibrary.find_look_at_rotation(pc.get_player_view_point()[0], point))
                yield 0.35
                if inter.get_focused_actor() == actor and inter.begin_interact_input():
                    yield hold
                    inter.end_interact_input()
                    yield 0.3
                    return
        raise RuntimeError("Could not focus and use " + actor.get_name())
    def conversation():
        active = [c for c in ue.ObjectIterator(ue.ProjectDialogueComponent)
                  if c.get_world() == world and c.is_in_conversation()]
        assert len(active) == 1, str(active)
        return active[0]
    def progress(tree, choice=0):
        dc = conversation()
        assert str(dc.get_current_tree_id()) == tree
        nodes = []
        for _ in range(12):
            if not dc.is_in_conversation():
                break
            nodes.append(dc.get_current_node_id())
            if dc.current_node_has_options():
                dc.select_option(choice)
            else:
                dc.advance_or_end()
            yield 0.3
        assert not dc.is_in_conversation(), nodes
        results[tree] = nodes
    def receipt():
        (out / "story.json").write_text(json.dumps(results, indent=2))
    def loot(box):
        yield from use(box, 3.8)
        target, handle = inv.get_active_world_container_session()
        assert target == box
        error = inv.take_all_from_world_container(target, handle)
        assert str(error) == "", error
        inv.request_close_world_container_session(handle)
    for door, required, tree in (
            ("Door_FamilyApartment", "KeyPlayerApartment", "DLG_Door_FamilyApartment"),
            ("Door_Handyman", "Crowbar", "DLG_Door_Handyman"),
            ("Door_GrandPa", "WaterBottle", "DLG_GrandPa_Entry"),
            ("Door_LuxuryApartment", "KeyLuxuryApartment", "DLG_Door_LuxuryApartment")):
        actor = actors[door][0]
        lock = actor.get_component_by_class(ue.LockableComponent)
        motion = actor.get_component_by_class(ue.SpringRotatorComponent)
        mesh = motion.get_interact_target_mesh()
        initial = mesh.get_relative_transform().export_text()
        path = passage["doorway"]([mesh], player)
        closed = passage["cross"](player, path)
        assert lock.is_locked()
        yield from use(actor)
        assert lock.is_locked() and mesh.get_relative_transform().export_text() == initial
        conversation().end_conversation()
        if required == "KeyLuxuryApartment":
            yield from loot(actors["Loot_Postbox"][0])
            assert count(required) > 0
        else:
            yield from use(actors[required][0], 1)
            assert count(required) > 0, required
        yield from use(actor)
        yield from progress(tree)
        yield 1
        assert not lock.is_locked() and mesh.get_relative_transform().export_text() != initial, door
        results[door] = {"refused_locked": True, "opened": True, "requirement": required,
                         "cross_closed": closed, "cross_open": passage["cross"](player, path)}
        receipt()
        assert not closed and results[door]["cross_open"], door
    grandpa = actors["GrandPa"][0]
    yield from use(grandpa)
    yield from progress("DLG_GrandPa_Inside")
    receipt()
    yield from loot(actors["Loot_DeadJunky"][0])
    assert count("Cigarette") >= 3
    yield from use(grandpa)
    yield from progress("DLG_GrandPa_Cigarettes")
    yield from use(grandpa)
    yield from progress("DLG_GrandPa_FamilyApartment", choice=1)
    receipt()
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
        (out / "passed.json").write_text(json.dumps(results))
    except Exception:
        (out / "failure.txt").write_text(traceback.format_exc())
    ue.unregister_slate_post_tick_callback(handle)
    ue.SystemLibrary.quit_editor()

handle = ue.register_slate_post_tick_callback(tick)
