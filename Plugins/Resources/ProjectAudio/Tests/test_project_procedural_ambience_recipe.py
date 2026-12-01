"""Check that DefinitionGenerator refuses cross-field errors before mutating accepted ambience."""

import json
from pathlib import Path
from uuid import uuid4

import unreal


def run():
    root = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    audio = root / "Plugins/Resources/ProjectAudio"
    asset_id = f"DA_AmbienceValidation_{uuid4().hex}"
    source = audio / "Data/ProceduralAmbient" / f"{asset_id}.json"
    artifact = audio / "Content/Generated/ProceduralAmbient" / f"{asset_id}.uasset"
    asset_path = f"/ProjectAudio/Generated/ProceduralAmbient/{asset_id}"
    recipe = json.loads((source.parent / "outdoor_ambience.json").read_text(encoding="utf-8"))
    recipe["Id"] = asset_id
    generator = unreal.get_engine_subsystem(unreal.DefinitionGeneratorSubsystem)
    generator.discover_and_register_manifests()

    def generate(document):
        source.write_text(json.dumps(document), encoding="ascii")
        return generator.generate_from_json("ProceduralAmbientAudio", source.as_posix())

    assert not source.exists() and not artifact.exists()
    try:
        assert generate(recipe).success
        accepted = unreal.load_asset(asset_path)
        assert accepted.get_editor_property("output_gain_db") == recipe["OutputGainDb"]
        original = artifact.read_bytes()
        properties = (
            "source_json_hash", "output_gain_db", "wind_high_pass_hz", "wind_low_pass_hz",
            "bird_min_interval_seconds", "bird_max_interval_seconds",
        )
        accepted_values = tuple(accepted.get_editor_property(name) for name in properties)
        for invalid in (
            dict(recipe, WindHighPassHz=2000, WindLowPassHz=40),
            dict(recipe, BirdMinIntervalSeconds=100, BirdMaxIntervalSeconds=20),
            dict(recipe, OutputGainDb=19),
        ):
            result = generate(invalid)
            assert not result.success and "Ambience recipe" in result.error_message, result
            assert artifact.read_bytes() == original
            assert tuple(accepted.get_editor_property(name) for name in properties) == accepted_values
        omitted = dict(recipe)
        del omitted["OutputGainDb"]
        for invalid in (omitted, dict(recipe, OutputGainDb=None)):
            result = generate(invalid)
            assert not result.success and "OutputGainDb" in result.error_message, result
            assert artifact.read_bytes() == original
            assert tuple(accepted.get_editor_property(name) for name in properties) == accepted_values
        assert generate(recipe).skipped
        assert generate(dict(recipe, OutputGainDb=0)).success
        assert accepted.get_editor_property("output_gain_db") == 0
        unreal.log("Procedural ambience recipe validation PASS")
    finally:
        source.unlink(missing_ok=True)
        if unreal.EditorAssetLibrary.does_asset_exist(asset_path):
            unreal.EditorAssetLibrary.delete_asset(asset_path)


run()
