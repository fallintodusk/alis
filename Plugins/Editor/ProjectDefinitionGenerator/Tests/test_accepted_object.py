"""Run via UnrealEditor-Cmd -ExecutePythonScript on Windows with ProjectObject content installed."""
import hashlib
import json
import os
from pathlib import Path
from uuid import uuid4

import unreal


def run():
    repo = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    base = repo / "Plugins/Resources/ProjectObject"
    identity = "PublicationTest" + uuid4().hex
    folder = base / "Content" / identity
    source = folder / "Hat.json"
    package = f"/ProjectObject/{identity}/{identity}"
    artifact = folder / (identity + ".uasset")
    manifest = base / "Data/Manifests/public_generated_definitions.json"
    grants_dir = repo / "Plugins/Gameplay/ProjectGAS/Content/AbilitySets"
    effect = "/Script/ProjectGAS.GE_GenericInstant"
    signature = ("Abilities:|Effects:" + effect).encode("ascii")
    set_name = "AS_" + hashlib.md5(signature).hexdigest()[:16]
    grant_file = grants_dir / (set_name + ".uasset")
    grant_package = "/ProjectGAS/AbilitySets/" + set_name
    assert not grant_file.exists() and not unreal.EditorAssetLibrary.does_asset_exist(grant_package), "Use a grant absent from the accepted catalog"
    doc = json.loads((base / "Content/HumanMade/Clothes/Head/Cap.json").read_bytes())
    doc.update(id=identity)
    doc["$schema"] = os.path.relpath(base / "Data/Schemas/object.schema.json", folder).replace(os.sep, "/")
    writer = unreal.get_engine_subsystem(unreal.DefinitionGeneratorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = None
    original_manifest = manifest.read_bytes()

    def generate():
        source.write_text(json.dumps(doc), encoding="utf-8")
        return writer.generate_from_json("Object", source.as_posix())

    folder.mkdir()
    try:
        first = generate()
        assert first.success, first.error_message
        asset = unreal.load_asset(package)
        accepted = artifact.read_bytes()
        accepted_hash = asset.get_editor_property("definition_content_hash")
        actor = actors.spawn_actor_from_object(asset, unreal.Vector(), transient=False)
        assert actor, "Object factory did not place the accepted design"
        actor_name = actor.get_path_name()
        assert actor in actors.get_all_level_actors()
        assert asset.get_outermost() not in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()

        def mesh_paths():
            return sorted(part.get_editor_property("static_mesh").get_path_name()
                          for part in actor.get_components_by_class(unreal.StaticMeshComponent)
                          if part.get_editor_property("static_mesh"))

        placed_meshes = mesh_paths()
        assert placed_meshes

        def assert_preserved():
            assert artifact.read_bytes() == accepted and manifest.read_bytes() == original_manifest
            assert asset.get_editor_property("definition_content_hash") == accepted_hash
            assert asset.get_outermost() not in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()
            assert actor in actors.get_all_level_actors() and actor.get_path_name() == actor_name
            assert mesh_paths() == placed_meshes
            assert not grant_file.exists() and not unreal.EditorAssetLibrary.does_asset_exist(grant_package)

        doc["sections"]["item"]["grantedEffects"] = [effect]
        scope = doc["capabilities"][0]["scope"]
        doc["capabilities"][0]["scope"] = ["UndefinedMesh"]
        assert not generate().success
        assert_preserved()
        doc["capabilities"][0]["scope"] = scope
        # UE asset references inside a mesh entry must resolve down to the named object.
        mesh = doc["meshes"][0]
        material = "/Engine/EngineMaterials/DefaultMaterial.MissingObject"
        saved_materials = mesh.get("materials")
        mesh["materials"] = [material]
        refused = generate()
        assert not refused.success and material in refused.error_message, refused.error_message
        assert_preserved()
        if saved_materials is None:
            del mesh["materials"]
        else:
            mesh["materials"] = saved_materials
        with artifact.open("rb"):
            refused = generate()
            assert not refused.success and "save" in refused.error_message.lower(), refused
            assert_preserved()
        result = generate()
        assert result.success and not result.skipped, result.error_message
        assert grant_file.is_file() and unreal.load_asset(grant_package)
        accepted_grants = grant_file.read_bytes()
        accepted = artifact.read_bytes()
        item = doc["sections"]["item"]
        original = item["description"]
        item["description"] = "Unpublished edit"
        with artifact.open("rb"):
            refusal = generate()
            assert not refusal.success and "save" in refusal.error_message.lower(), refusal
            assert grant_file.read_bytes() == accepted_grants and artifact.read_bytes() == accepted
        item["description"] = original
        assert generate().skipped
        unreal.log("Accepted object, dependent AbilitySet, actor, dirty flag, manifest and retry verified")
    finally:
        if actor and actor in actors.get_all_level_actors():
            actors.destroy_actor(actor)
        for owned in (package, grant_package):
            if unreal.EditorAssetLibrary.does_asset_exist(owned):
                unreal.EditorAssetLibrary.delete_asset(owned)
        source.unlink(missing_ok=True)
        if folder.is_dir():
            folder.rmdir()


run()
