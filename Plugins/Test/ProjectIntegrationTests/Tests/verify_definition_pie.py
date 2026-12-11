"""Exercise authored object designs through their real spawn service, viewport and player input."""
import json
import math
import os
import runpy
import time
import traceback
from pathlib import Path

import unreal as ue


out = Path(os.environ["PROJECT_DEFINITION_EVIDENCE"])
frames = out / "frames"
frames.mkdir(parents=True, exist_ok=True)
repo = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).resolve()
rows = json.loads(Path(os.environ["PROJECT_DEFINITION_EXPECTED"]).read_bytes())
editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
results = {}
passage = runpy.run_path(str(Path(__file__).with_name("definition_passage.py")))
evaluate = runpy.run_path(str(Path(__file__).with_name("compare_definition_outcomes.py")))["evaluate"]
requires_viewport = runpy.run_path(str(Path(__file__).with_name("definition_acceptance_inventory.py")))["requires_viewport"]


def inventory_count(inv, identity):
    return sum(e.quantity for e in inv.get_entries() if str(e.item_id.primary_asset_name) == identity)


def quantities(entries):
    totals = {}
    for entry in entries:
        name = str(entry.item_id.primary_asset_name)
        totals[name] = totals.get(name, 0) + entry.quantity
    return totals


def mesh_id(mesh):
    return next((str(t).removeprefix("DefMeshId=") for t in mesh.component_tags if str(t).startswith("DefMeshId=")), None)


def center(pc, target):
    eye, rotation = pc.get_player_view_point()
    aim = ue.MathLibrary.find_look_at_rotation(eye, target)
    control = pc.get_control_rotation()
    def delta(a, b):
        return (a - b + 180) % 360 - 180
    pc.set_control_rotation(ue.Rotator(pitch=control.pitch + delta(aim.pitch, rotation.pitch),
                                       yaw=control.yaw + delta(aim.yaw, rotation.yaw)))


def aim(player, pc, point, offset):
    eye, _ = pc.get_player_view_point()
    player.set_actor_location(player.get_actor_location() + point + offset - eye, False, True)
    center(pc, point)
    yield 0.18
    center(pc, point)
    yield 0.24


def focus(actor, mesh, scope, player, pc, interaction):
    point, extent, _ = ue.SystemLibrary.get_component_bounds(mesh)
    for angle in (0, 180, 90, 270, 45, 225, 135, 315):
        theta = math.radians(angle)
        dx, dy = math.cos(theta), math.sin(theta)
        radius = min(170, max(64, 46 + abs(dx)*extent.x + abs(dy)*extent.y))
        yield from aim(player, pc, point, ue.Vector(radius*dx, radius*dy, 18))
        if interaction.get_focused_actor() == actor and (scope == "actor" or interaction.get_focused_component() == mesh):
            return True
    return False


def photograph(actor, player, pc, identity, result):
    bounds = [ue.SystemLibrary.get_component_bounds(m) for m in actor.get_components_by_class(ue.MeshComponent)
              if m.is_visible() and mesh_id(m)]
    if not bounds:
        raise RuntimeError("No visible authored mesh bounds")
    axes = ("x", "y", "z")
    low = ue.Vector(*(min(getattr(c, k) - getattr(e, k) for c, e, _ in bounds) for k in axes))
    high = ue.Vector(*(max(getattr(c, k) + getattr(e, k) for c, e, _ in bounds) for k in axes))
    origin = (high + low) * 0.5
    distance = max(24, (high - low).length() * 1.3)
    eye = origin + ue.Vector(distance, distance * 0.35, distance * 0.16)
    transform = ue.Transform(location=eye, rotation=ue.MathLibrary.find_look_at_rotation(eye, origin))
    camera = ue.ProjectDefinitionAcceptanceLibrary.spawn_pie_camera(actor, transform)
    assert camera
    player_location = player.get_actor_location()
    if actor != player:
        player.set_actor_location(origin - ue.Vector(0, 0, distance + 1000), False, True)
    pc.set_view_target_with_blend(camera)
    yield 0.5
    try:
        yield from capture_pair(actor, pc, identity)
    finally:
        actor.set_actor_hidden_in_game(False)
        if actor != player:
            player.set_actor_location(player_location, False, True)
        pc.set_view_target_with_blend(player)
        camera.destroy_actor()
    result["frames"] = ["visible", "hidden", "control", "negative"]


def capture_pair(actor, pc, identity):
    for label, hidden in (("visible", False), ("hidden", True), ("control", True), ("negative", True)):
        actor.set_actor_hidden_in_game(hidden)
        yield 0.25
        image = frames / (identity + "-" + label + ".png")
        ue.SystemLibrary.execute_console_command(actor.get_world(), 'HighResShot 1 filename="' + image.as_posix() + '"', pc)
        until = time.monotonic() + 8
        while not image.exists() and time.monotonic() < until:
            yield 0.1
        if not image.exists():
            raise RuntimeError("Missing viewport frame " + image.name)


def exercise(row, doc, player, pc, anchor, interaction, inventory, result):
    identity = row["id"]
    definition = ue.load_asset(row["package_name"])
    actor = player if identity == "Hero" else ue.ProjectDefinitionAcceptanceLibrary.spawn_pie_fixture(player, definition, anchor)
    if not actor:
        raise RuntimeError("Production spawn failed")
    world = player.get_world()
    actor_class = actor.get_class()
    def still_placed():
        return actor in ue.GameplayStatics.get_all_actors_of_class(world, actor_class)
    try:
        yield 0.3
        meshes = actor.get_components_by_class(ue.MeshComponent)
        by_id = {mesh_id(m): m for m in meshes if mesh_id(m)}
        result["missing_meshes"] = []
        for entry in doc.get("meshes", []):
            if not entry.get("asset"):
                continue
            if entry.get("kind") == "Groom":
                found = any(c.get_editor_property("groom_asset") == ue.load_asset(entry["asset"])
                            and c.get_editor_property("binding_asset") == ue.load_asset(entry["bindingAsset"])
                            and c.get_attach_parent() == by_id.get(entry["parent"])
                            for c in actor.get_components_by_class(ue.GroomComponent))
            else:
                found = entry["id"] in by_id
            if not found:
                result["missing_meshes"].append(entry["id"])
        if identity == "Hero":
            result["possessed"] = ue.GameplayStatics.get_player_pawn(actor.get_world(), 0) == actor
            actor.set_actor_location(anchor, False, True)
        if requires_viewport(doc):
            yield from photograph(actor, player, pc, identity, result)
        components = actor.get_components_by_class(ue.ActorComponent)
        operations = result["operations"] = []
        paths = []
        caps = doc.get("capabilities", [])
        if "/Fenestration/Door/" in row["source_path"] and not any(c["type"] == "Lockable" for c in caps):
            leaves = [by_id[s] for c in caps if c["type"] in ("Sliding", "Hinged") for s in c["scope"]]
            if leaves:
                routes = [leaves] + ([[leaf] for leaf in leaves] if len(leaves) > 1 else [])
                paths = [passage["doorway"](route, player) for route in routes]
                result["closed_routes"] = [passage["measurement"](player, path) for path in paths]
                result["cross_closed"] = any(probe["crossed"] for probe in result["closed_routes"])
        for capability in doc.get("capabilities", []):
            kind = capability["type"]
            if kind not in ("Pickup", "Hinged", "Sliding", "LootContainer"):
                continue
            for scope in capability["scope"]:
                op = {"kind": kind, "scope": scope}
                operations.append(op)
                mesh = by_id.get(scope) if scope != "actor" else next(iter(by_id.values()), None)
                if not mesh:
                    op["error"] = "No target mesh"
                    continue
                if not (yield from focus(actor, mesh, scope, player, pc, interaction)):
                    op["error"] = "Ordinary focus did not reach target"
                    continue
                before = mesh.get_relative_transform()
                previous = inventory_count(inventory, identity)
                op["prompt"] = str(interaction.get_focused_label())
                op["handled"] = interaction.begin_interact_input()
                hold = float(capability.get("properties", {}).get("PickupTime", 0))
                yield max(3.8 if kind == "LootContainer" else 0.3, hold + 0.25)
                interaction.end_interact_input()
                if kind != "LootContainer":
                    player.set_actor_location(anchor + ue.Vector(350, 350, 100), False, True)
                yield 1.5
                if kind == "Pickup":
                    op["quantity"] = inventory_count(inventory, identity) - previous
                    op["consumed"] = not still_placed()
                    op["passed"] = op["consumed"] and op["quantity"] == int(capability.get("properties", {}).get("InitialQuantity", 1))
                    for entry in inventory.get_entries():
                        if str(entry.item_id.primary_asset_name) == identity:
                            inventory.request_drop_item(entry.instance_id, entry.quantity)
                elif kind == "LootContainer":
                    store, = [c for c in components if hasattr(c, "has_active_full_open_session")]
                    op["opened"] = store.has_active_full_open_session()
                    session = inventory.get_active_world_container_session()
                    assert op["opened"] and session and session[0] == actor, "Missing matching player container session"
                    previous_counts = quantities(inventory.get_entries())
                    entries = store.get_container_entry_views()
                    op["offered"] = quantities(entries)
                    fits = inventory.can_fit_items([ue.LootEntry(object_id=e.item_id, quantity=e.quantity) for e in entries])
                    error = inventory.take_all_from_world_container(actor, session[1])
                    if fits:
                        assert str(error) == ""
                        op["grants"] = {name: total - previous_counts.get(name, 0) for name, total in quantities(inventory.get_entries()).items()
                                        if total > previous_counts.get(name, 0)}
                    else:
                        assert error is None and quantities(inventory.get_entries()) == previous_counts
                        assert op["offered"] == quantities(store.get_container_entry_views())
                        op["refused_without_space"] = True
                        op["grants"] = {}
                        for entry in entries:
                            name = str(entry.item_id.primary_asset_name)
                            before_take = inventory_count(inventory, name)
                            error = inventory.transfer_world_container_entry_to_inventory(
                                actor, session[1], entry.instance_id, entry.quantity, ue.GameplayTag(), ue.IntPoint(-1, -1), False)
                            if error is None:
                                continue
                            assert inventory_count(inventory, name) - before_take == entry.quantity
                            op["grants"][name] = op["grants"].get(name, 0) + entry.quantity
                            for held in inventory.get_entries():
                                if held.item_id == entry.item_id:
                                    inventory.request_drop_item(held.instance_id, entry.quantity)
                                    break
                    op["remaining"] = quantities(store.get_container_entry_views())
                    inventory.request_close_world_container_session(session[1])
                else:
                    if op["prompt"] == "Close":
                        op["initial"] = before.export_text()
                        before = mesh.get_relative_transform()
                        assert (yield from focus(actor, mesh, scope, player, pc, interaction))
                        assert str(interaction.get_focused_label()) == "Open" and interaction.begin_interact_input()
                        interaction.end_interact_input()
                        player.set_actor_location(anchor + ue.Vector(350, 350, 100), False, True)
                        yield 1.5
                    op["before"] = before.export_text()
                    op["after"] = mesh.get_relative_transform().export_text()
                    op["moved"] = op["before"] != op["after"]
                    motion = next((c for c in components if hasattr(c, "get_interact_target_mesh")
                                   and c.get_interact_target_mesh() == mesh
                                   and isinstance(c, (ue.SpringRotatorComponent, ue.SpringSliderComponent))), None)
                    if motion:
                        op["open"] = motion.get_editor_property("is_open")
        if paths:
            result["open_routes"] = [passage["measurement"](player, path) for path in paths]
            result["cross_open"] = any(right["crossed"] and not left["crossed"]
                                       for left, right in zip(result["closed_routes"], result["open_routes"]))
    finally:
        if actor != player and still_placed():
            actor.destroy_actor()


def disconnected_pickup(row, doc, player, pc, anchor, interaction, inventory):
    world = player.get_world()
    actor = ue.ProjectDefinitionAcceptanceLibrary.spawn_pie_fixture(player, ue.load_asset(row["package_name"]), anchor)
    cls = actor.get_class()
    try:
        pickup = actor.get_component_by_class(ue.PickupCapabilityComponent)
        assert pickup
        pickup.destroy_component(actor)
        assert not actor.get_component_by_class(ue.PickupCapabilityComponent)
        mesh = actor.get_components_by_class(ue.StaticMeshComponent)[0]
        yield from focus(actor, mesh, "actor", player, pc, interaction)
        quantity = inventory_count(inventory, row["id"])
        handled = interaction.begin_interact_input()
        yield 0.6
        interaction.end_interact_input()
        probe = {"kind": "Pickup", "scope": "actor", "handled": handled,
                 "quantity": inventory_count(inventory, row["id"]) - quantity,
                 "consumed": actor not in ue.GameplayStatics.get_all_actors_of_class(world, cls)}
        assert not probe["consumed"] and probe["quantity"] == 0
        assert evaluate(doc, {"missing_meshes": [], "operations": [probe]}, {}) == ["Pickup on actor"]
        return probe
    finally:
        if actor in ue.GameplayStatics.get_all_actors_of_class(world, cls):
            actor.destroy_actor()


def run():
    ue.get_editor_subsystem(ue.LevelEditorSubsystem).editor_request_begin_play()
    until = time.monotonic() + 120
    while time.monotonic() < until:
        world = editor.get_game_world()
        if world and "City17" in world.get_path_name() and ue.GameplayStatics.get_player_pawn(world, 0):
            break
        yield 0.3
    else:
        raise RuntimeError("No City17 player")
    player = ue.GameplayStatics.get_player_pawn(world, 0)
    pc = ue.GameplayStatics.get_player_controller(world, 0)
    interaction = player.get_component_by_class(ue.InteractionComponent)
    inventory = player.get_component_by_class(ue.ProjectInventoryComponent)
    assert interaction and inventory
    interaction.set_editor_property("draw_debug", False)
    anchor = player.get_actor_location() + ue.Vector(0, 0, 6000)
    player.character_movement.set_movement_mode(ue.MovementMode.MOVE_FLYING)
    for row in rows:
        if row["type"] != "Object":
            continue
        result = results[row["id"]] = {}
        try:
            doc = json.loads((repo / row["source_path"]).read_bytes())
            yield from exercise(row, doc, player, pc, anchor, interaction, inventory, result)
            if row["id"] == "Cap":
                result["disconnected_control"] = yield from disconnected_pickup(
                    row, doc, player, pc, anchor + ue.Vector(4000, 0, 0), interaction, inventory)
        except Exception:
            result["error"] = traceback.format_exc()
        (out / "objects.json").write_text(json.dumps(results, indent=2))
    ue.get_editor_subsystem(ue.LevelEditorSubsystem).editor_request_end_play()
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
        (out / "finished.json").write_text(json.dumps(sorted(results)))
    except Exception:
        (out / "failure.txt").write_text(traceback.format_exc())
    ue.unregister_slate_post_tick_callback(handle)
    ue.SystemLibrary.quit_editor()

handle = ue.register_slate_post_tick_callback(tick)
