"""Verify the world-body animation bindings in the generated character definitions."""

import json
from pathlib import Path

import unreal


def verify_hero_legs(retargeter):
    controller = unreal.IKRetargeterController.get_controller(retargeter)
    for side in (unreal.RetargetSourceOrTarget.SOURCE, unreal.RetargetSourceOrTarget.TARGET):
        rig = unreal.IKRigController.get_controller(controller.get_ik_rig(side))
        for chain, suffix in (("LeftLeg", "l"), ("RightLeg", "r")):
            endpoints = (str(rig.get_retarget_chain_start_bone(chain)), str(rig.get_retarget_chain_end_bone(chain)))
            if endpoints != (f"thigh_{suffix}", f"foot_{suffix}"):
                raise RuntimeError(f"Hero {side} {chain} must end at the ankle, got {endpoints}")

    enabled = [controller.get_op_controller(i).get_class().get_name()
               for i in range(controller.get_num_retarget_ops()) if controller.get_retarget_op_enabled(i)]
    if "IKRetargetFKChainsController" not in enabled or "IKRetargetRunIKRigController" in enabled:
        raise RuntimeError(f"Hero expects FK legs without a second full-body solve, got {enabled}")


def verify():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    registry.search_all_assets(True)
    options = unreal.AssetRegistryDependencyOptions(
        include_hard_package_references=True, include_soft_package_references=True)
    shared = "/ProjectAnimation/Retarget/ABP_WorldBodyRetarget"
    dependencies = {str(dep) for dep in registry.get_dependencies(shared, options)}
    if not dependencies or any(dep.startswith("/ProjectObject/") for dep in dependencies):
        raise RuntimeError(f"Invalid shared animation dependencies: {dependencies}")

    report = []
    for character in ("Hero", "GrandPa"):
        folder = f"/ProjectObject/Human/{character}"
        definition = unreal.load_asset(f"{folder}/{character}")
        bodies = [mesh for mesh in definition.get_editor_property("meshes") if str(mesh.role) == "WorldBody"]
        if len(bodies) != 1 or not bodies[0].anim_class:
            raise RuntimeError(f"{character} needs one configured WorldBody")
        anim_class = bodies[0].anim_class
        graph = anim_class.get_path_name().split(".", 1)[0]
        if not graph.startswith(folder + "/") or shared not in map(str, registry.get_dependencies(graph, options)):
            raise RuntimeError(f"{character} has an unexpected retarget graph: {graph}")
        rig = unreal.get_default_object(anim_class).get_editor_property("IKRetargeter")
        if not rig or not rig.get_path_name().startswith(folder + "/"):
            raise RuntimeError(f"{character} has no private IK retargeter")
        if character == "Hero":
            verify_hero_legs(rig)
        report.append({"character": character, "class": anim_class.get_path_name(), "retargeter": rig.get_path_name()})

    report_file = Path(unreal.Paths.project_saved_dir()) / "Inspection/retarget_asset_report.json"
    report_file.parent.mkdir(parents=True, exist_ok=True)
    report_file.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    unreal.log(f"Verified {len(report)} character retarget bindings")


if __name__ == "__main__":
    verify()
