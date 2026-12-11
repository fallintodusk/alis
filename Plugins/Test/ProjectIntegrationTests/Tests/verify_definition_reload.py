"""Verify the independently inventoried packages in a fresh Unreal editor process."""
import json
import os
from pathlib import Path

import unreal


def verify():
    rows = json.loads(Path(os.environ["PROJECT_DEFINITION_EXPECTED"]).read_bytes())
    output = Path(os.environ["PROJECT_DEFINITION_EVIDENCE"])
    output.mkdir(parents=True, exist_ok=True)
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    registry.search_all_assets(True)
    results = []
    for row in rows:
        package = row["package_name"]
        result = {"package": package}
        results.append(result)
        try:
            asset = unreal.load_asset(package)
            assert asset and asset.get_class().get_path_name() == row["asset_class"], "missing or wrong class"
            assert asset.get_path_name() == package + "." + package.rsplit("/", 1)[1], "wrong object path"
            if isinstance(asset, unreal.PrimaryDataAsset):
                identity = unreal.SystemLibrary.get_primary_asset_id_from_object(asset)
                assert unreal.SystemLibrary.is_valid_primary_asset_id(identity), "missing primary identity"
                assert str(identity.primary_asset_name) == row["id"], "wrong primary name"
                assert unreal.SystemLibrary.get_object_from_primary_asset_id(identity) == asset, "identity lookup failed"
                result["primary_id"] = identity.to_string()
            refs = registry.get_dependencies(package, unreal.AssetRegistryDependencyOptions(
                include_soft_package_references=True, include_hard_package_references=True))
            for ref in refs:
                if not str(ref).startswith("/Script/"):
                    assert registry.get_assets_by_package_name(ref), f"missing dependency {ref}"
            result["dependencies"] = sorted(map(str, refs))
            task = unreal.AssetExportTask()
            task.object = asset
            task.exporter = unreal.ObjectExporterT3D()
            task.filename = str(output / (package.strip("/").replace("/", "__") + ".t3d"))
            task.automated = True
            task.prompt = False
            task.replace_identical = True
            assert unreal.Exporter.run_asset_export_task(task), "reflected export failed"
            result["verified"] = True
        except Exception as error:
            result["error"] = str(error)
    (output / "reload.json").write_text(json.dumps(results, indent=2), encoding="utf-8")
    failures = [r for r in results if "error" in r]
    if not results or failures:
        raise RuntimeError(f"Definition reload failed: {failures}")


verify()
