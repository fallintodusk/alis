"""Editor-side qualification of Epic's facade graph against the portable plan."""
import json
import math
from collections import defaultdict

import unreal


def repeats(symbol, count):
    return symbol if count == 1 else f"[{symbol}]{count}"


def facade_grammar(first, count, cadence):
    prefix = min(-first % cadence, count)
    cycles, tail = divmod(count - prefix, cadence)
    pattern = "Window" if cadence == 1 else "Window," + repeats("Wall", cadence - 1)
    parts = [repeats("Wall", prefix)] if prefix else []
    if cycles:
        parts.append(repeats(pattern, cycles))
    if tail:
        parts.append("Window")
        if tail > 1:
            parts.append(repeats("Wall", tail - 1))
    return ",".join(parts)


async def check_facades(case, meshes):
    if not __debug__:
        raise RuntimeError("The facade comparison requires Python assertions.")
    if not case["accepted"]:
        assert not case["spans"] and not case["panels"] and case["total"] == 0
        return {"case": case["name"], "refused": True, "executions": 0}
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if world.get_path_name() != "/Engine/Maps/Entry.Entry":
        raise RuntimeError("Run the facade comparison on the disposable Entry map.")
    template = unreal.load_asset("/PCGPrimitives/Examples/Basics/Basics_AssignRule_BuildingFacade")
    if not template:
        raise RuntimeError("Enable PCGPrimitives in the qualification editor.")
    pcg = unreal.get_editor_subsystem(unreal.PCGEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    outer = unreal.new_object(unreal.PCGGraph)
    graph = unreal.SystemLibrary.duplicate_object(template, outer, "FacadeComparison")
    nodes = {node.get_name(): node for node in graph.get_editor_property("nodes")}
    primitives = {info.node_type: nodes[info.name] for info in pcg.get_graph_structure(graph).nodes if info.name in nodes}
    line = primitives["Subgraph(Create_Spline_line)"]
    rule = primitives["Subgraph(Assign_Rule)"]
    spawn = primitives["Subgraph(Spawn_Assets)"]
    pcg.update_node(spawn, json.dumps({"useMeshAttribute": True, "meshAttribute": "Asset", "collision": True}))
    modules = []
    for role, path in meshes.items():
        bounds = unreal.load_asset(path).get_bounding_box()
        if any(abs(value - 100) > 0.001 for value in (bounds.max - bounds.min).to_tuple()):
            raise ValueError(f"{path} falls outside the one-metre fixture kit")
        modules.append({"symbol": role.title(), "mesh": {"refPath": path}, "size": 100,
                        "scalable": True, "guessSize": False, "guessPivotOffset": True, "meshForwardAxis": "X"})

    async def generate(span, close_entrance=False):
        first, count, yaw, cross, z, bay, thickness, height = span
        grammar = facade_grammar(first, count, case["cadence"])
        if close_entrance:
            assert first == 1
            first, count, grammar = 0, count + 1, "Wall," + grammar
        center = 100 * bay * (first + count / 2)
        position = {"x": cross * 100 if yaw else center, "y": center if yaw else cross * 100, "z": z * 100}
        pcg.update_node(line, json.dumps({"length": 100 * bay * count, "position": position,
                                          "rotation": {"pitch": 0, "yaw": yaw, "roll": 0}}))
        pcg.update_node(rule, json.dumps({"grammar": grammar, "modulesInfos": modules, "spawnAssets": False,
                                          "overrideScale": {"x": 1, "y": thickness, "z": height}}))
        actor = pcg.spawn_graph_instance(graph, "FacadeComparison", unreal.Transform(scale=[25, 25, 10])).actor
        try:
            component, = actor.get_components_by_class(unreal.PCGComponent)
            messages = await pcg.execute_graph_instance(component)
            if messages:
                raise RuntimeError(str(messages))
            measured = []
            components = actor.get_components_by_class(unreal.InstancedStaticMeshComponent)
            for ism in components:
                assert ism.get_collision_enabled() == unreal.CollisionEnabled.QUERY_AND_PHYSICS
                assert ism.get_collision_response_to_channel(unreal.CollisionChannel.ECC_VISIBILITY) == unreal.CollisionResponseType.ECR_BLOCK
                for i in range(ism.get_instance_count()):
                    transform = ism.get_instance_transform(i, True)
                    station = transform.translation.y if yaw else transform.translation.x
                    measured.append((station, ism.static_mesh.get_path_name(), transform))
            if span[0] == 1:
                start = unreal.Vector(50 * bay, 100 * cross - 100, 100 * z)
                end = unreal.Vector(50 * bay, 100 * cross + 100, 100 * z)
                blocked = any(ism.line_trace_component(start, end, False, False) is not None for ism in components)
                assert blocked == close_entrance, ("Entrance collision", blocked, close_entrance)
            return sorted(measured, key=lambda panel: panel[0])
        finally:
            if not actors.destroy_actor(actor):
                raise RuntimeError("Could not remove the facade comparison actor.")

    reference = defaultdict(list)
    for role, x, y, z, width, depth, height, yaw in case["panels"]:
        reference[(yaw, x if yaw else y, z)].append((y if yaw else x, role, width, depth, height))
    counts = 0
    max_position = max_size = 0.0
    for span in case["spans"]:
        _, _, yaw, cross, z, *_ = span
        measured = await generate(span)
        panels = sorted(reference.pop((yaw, cross, z)))
        assert len(measured) == len(panels), (case["name"], len(measured), len(panels))
        for (_, mesh, transform), (station, role, width, depth, height) in zip(measured, panels):
            assert mesh == meshes[role], (case["name"], role, mesh)
            expected = (cross, station, z) if yaw else (station, cross, z)
            distance = math.dist(transform.translation.to_tuple(), [100 * value for value in expected])
            size_error = max(100 * abs(a - b) for a, b in zip(transform.scale3d.to_tuple(), (width, depth, height)))
            rotation = transform.rotation.rotator()
            assert max(abs(rotation.yaw - yaw), abs(rotation.pitch), abs(rotation.roll)) < 0.01
            assert max(distance, size_error) < 0.1, (case["name"], distance, size_error)
            max_position = max(max_position, distance)
            max_size = max(max_size, size_error)
        counts += len(measured)
    assert not reference and counts + case["floors"] + 1 == case["total"]
    entrance, = [span for span in case["spans"] if span[0] == 1]
    blocked_control = await generate(entrance, close_entrance=True)
    assert len(blocked_control) == entrance[1] + 1
    return {"case": case["name"], "runs": len(case["spans"]), "panels": counts,
            "max_center_error_cm": max_position, "max_size_error_cm": max_size,
            "entrance_clear_and_blocked_control_hit": True}
