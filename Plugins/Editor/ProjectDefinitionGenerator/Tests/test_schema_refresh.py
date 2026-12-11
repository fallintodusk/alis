"""Run with UnrealEditor-Cmd -run=pythonscript against a disposable registration."""
import json
import os
from pathlib import Path
from uuid import uuid4

import unreal


def run():
    repo = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    base = repo / "Plugins/Resources/ProjectExperienceData"
    kind = "SchemaFixture" + uuid4().hex
    source_dir = base / "Data" / kind
    generated = base / "Content" / kind
    schemas = base / "Data/Schemas"
    contract = schemas / (kind + ".schema.json")
    constraint = schemas / (kind + "Name.schema.json")
    source = source_dir / "OrdinaryName.json"
    package = f"/ProjectExperienceData/{kind}/{kind}"
    artifact = generated / (kind + ".uasset")

    template = json.loads((schemas / "experience.schema.json").read_bytes())
    template.pop("$id")
    template["properties"]["AssetScanDirectory"] = {"$ref": constraint.name}
    config = template["x-alis-generator"]
    config.update(TypeName=kind, SourceSubDir=kind, GeneratedContentPath=f"/ProjectExperienceData/{kind}")
    document = {"ExperienceName": kind, "Map": "/Engine/Maps/Entry.Entry",
                "AssetScanDirectory": "/Game/Current", "$schema": "../Schemas/" + contract.name}
    writer = unreal.get_engine_subsystem(unreal.DefinitionGeneratorSubsystem)
    editor = unreal.get_editor_subsystem(unreal.DefinitionGeneratorEditorSubsystem)

    def write(path, data):
        path.write_text(json.dumps(data), encoding="utf-8")

    def generate():
        return writer.generate_from_json(kind, source.as_posix())

    assert not any(path.exists() for path in (contract, constraint, generated, source_dir))
    source_dir.mkdir()
    try:
        write(source, document)
        write(contract, template)
        write(constraint, {"type": "string"})
        document["AllowEnvironmentalTimeControls"] = True
        write(source, document)
        assert generate().success
        asset = unreal.load_asset(package)
        accepted = artifact.read_bytes()
        stamp = artifact.stat().st_mtime_ns
        assert asset and not writer.generate_from_json("Object", source.as_posix()).success
        write(constraint, {"const": "/Game/Other"})
        assert not generate().success
        assert any("/Game/Other" in row.reason for row in editor.validate_type(kind))
        assert artifact.read_bytes() == accepted and artifact.stat().st_mtime_ns == stamp

        write(constraint, {"const": "/Game/Current"})
        assert generate().skipped and artifact.stat().st_mtime_ns == stamp
        constraint.unlink()
        assert not generate().success and artifact.read_bytes() == accepted
        write(constraint, {"type": "string"})
        config.update(GeneratorVersion=2, FieldMappings=[
            {"JsonPath": "AssetScanDirectory", "PropertyName": "TraversalMode", "bRequired": True}])
        write(contract, template)
        assert any(row.needs_regeneration for row in editor.validate_type(kind))
        del document["AllowEnvironmentalTimeControls"]
        write(source, document)
        result = generate()
        assert not asset.get_editor_property("allow_environmental_time_controls")
        assert result.success and not result.skipped, result
        assert str(asset.get_editor_property("traversal_mode")) == "/Game/Current"
        assert generate().skipped
        accepted = artifact.read_bytes()

        if os.name == "nt":
            # An open Windows file denies replacement of the accepted package.
            with artifact.open("rb"):
                document["AssetScanDirectory"] = "/Game/Unsaved"
                write(source, document)
                refused = generate()
                assert not refused.success, refused
                assert str(asset.get_editor_property("traversal_mode")) == "/Game/Current", "failed save changed the live asset"
                assert artifact.read_bytes() == accepted
            document["AssetScanDirectory"] = "/Game/Current"
            write(source, document)
            assert generate().skipped

        document["ExperienceName"] = kind + "Replacement"
        write(source, document)
        refused = generate()
        assert not refused.success and "retire" in refused.error_message.lower(), refused
        assert artifact.read_bytes() == accepted and not (generated / (document["ExperienceName"] + ".uasset")).exists()
        document["ExperienceName"] = kind
        write(source, document)

        original_source = source
        nested = source_dir / "Fitted"
        nested.mkdir()
        source = source.rename(nested / source.name)
        document["$schema"] = "../" + document["$schema"]
        write(source, document)
        new_package = f"/ProjectExperienceData/{kind}/Fitted/{kind}"
        relocated = generated / "Fitted" / artifact.name
        # A saved consumer must keep resolving the same package even while unloaded.
        host_name = kind + "Host"
        host_root = f"/ProjectExperienceData/{kind}"
        host_path = host_root + "/" + host_name
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", asset.get_class())
        host = unreal.AssetToolsHelpers.get_asset_tools().create_asset(host_name, host_root, asset.get_class(), factory)
        host.set_editor_property("critical_assets", [asset])
        assert unreal.EditorAssetLibrary.save_loaded_asset(host)
        host_bytes = (generated / (host_name + ".uasset")).read_bytes()
        host_package = host.get_outermost()
        del host
        unreal.EditorLoadingAndSavingUtils.unload_packages([host_package])
        del host_package
        assert not unreal.find_object(None, host_path + "." + host_name)
        refusal = generate()
        assert not refusal.success and host_path in refusal.error_message, refusal
        assert not relocated.exists() and artifact.read_bytes() == accepted
        assert (generated / (host_name + ".uasset")).read_bytes() == host_bytes
        assert not generate().success
        host = unreal.load_asset(host_path)
        assert host.get_editor_property("critical_assets")[0] == asset
        host.set_editor_property("critical_assets", [])
        assert unreal.EditorAssetLibrary.save_loaded_asset(host)
        if os.name == "nt":
            with artifact.open("rb"):
                refusal = generate()
                assert not refusal.success and "retire old package" in refusal.error_message, refusal
                assert artifact.read_bytes() == accepted and not relocated.exists()
                assert asset.get_path_name() == package + "." + kind
                assert not unreal.EditorAssetLibrary.does_asset_exist(new_package)
        result = generate()
        assert result.success and not result.skipped, result.error_message
        assert not artifact.exists() and relocated.exists() and unreal.load_asset(new_package) == asset
        assert generate().skipped
        source = source.rename(original_source)
        nested.rmdir()
        document["$schema"] = document["$schema"][3:]
        write(source, document)
        result = generate()
        assert result.success and unreal.load_asset(package) == asset, result.error_message
        accepted = artifact.read_bytes()

        other_source = source_dir / "Other.json"
        other_id = kind + "Other"
        owner_path = f"/ProjectExperienceData/{kind}"
        other_package = owner_path + "/" + other_id
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", asset.get_class())
        private = unreal.AssetToolsHelpers.get_asset_tools().create_asset(other_id, owner_path, asset.get_class(), factory)
        assert private and unreal.EditorAssetLibrary.save_loaded_asset(private)
        other_file = generated / (other_id + ".uasset")
        private_bytes = other_file.read_bytes()
        write(other_source, {**document, "ExperienceName": other_id})
        refusal = writer.generate_from_json(kind, other_source.as_posix())
        assert not refusal.success and "independently authored" in refusal.error_message, refusal
        assert other_file.read_bytes() == private_bytes
        assert unreal.EditorAssetLibrary.delete_asset(other_package)
        assert writer.generate_from_json(kind, other_source.as_posix()).success
        other_source.unlink()
        orphan_bytes = other_file.read_bytes()
        document["AssetScanDirectory"] = "/Game/PendingChange"
        write(source, document)
        assert writer.cleanup_orphaned_assets(kind) == 0 and other_file.read_bytes() == orphan_bytes
        document["AssetScanDirectory"] = "/Game/Current"
        write(source, document)
        host.set_editor_property("critical_assets", [unreal.load_asset(other_package)])
        assert unreal.EditorAssetLibrary.save_loaded_asset(host)
        assert writer.cleanup_orphaned_assets(kind) == 0 and other_file.read_bytes() == orphan_bytes
        host.set_editor_property("critical_assets", [])
        assert unreal.EditorAssetLibrary.save_loaded_asset(host)
        assert writer.cleanup_orphaned_assets(kind) == 1 and not other_file.exists()

        contract.write_text("{", encoding="utf-8")
        assert not generate().success and artifact.read_bytes() == accepted
        contract.unlink()
        assert not generate().success and artifact.read_bytes() == accepted
        unreal.log("Schema refresh, refusal and versioned mapping verified")
    finally:
        for owned in (f"/ProjectExperienceData/{kind}/{kind}Host", package, f"/ProjectExperienceData/{kind}/Fitted/{kind}", f"/ProjectExperienceData/{kind}/{kind}Replacement",
                      f"/ProjectExperienceData/{kind}/{kind}Other"):
            if unreal.EditorAssetLibrary.does_asset_exist(owned):
                unreal.EditorAssetLibrary.delete_asset(owned)
        for path in (source, source_dir / "Other.json", contract, constraint, generated / (kind + "Host.uasset")):
            path.unlink(missing_ok=True)
        for directory in (source_dir / "Fitted", generated / "Fitted", source_dir, generated):
            if directory.exists():
                directory.rmdir()


run()
