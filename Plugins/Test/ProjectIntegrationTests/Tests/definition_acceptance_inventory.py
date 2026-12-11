"""Reconcile enrolled definition sources with accepted packages before regeneration."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys


def inventory(repo):
    sys.path.insert(0, str(repo / "scripts/git/mirror"))
    from refresh_developer_asset_authority import normalized_json_sha256

    reader = repo / "scripts/ue/check/data/_lib/definition_sources.py"
    scan = json.loads(subprocess.check_output([sys.executable, "-B", str(reader), "--repo", str(repo)]))
    sources = {Path(f["path"]).relative_to(repo).as_posix(): f for f in scan["files"]}
    if len(sources) != len(scan["files"]):
        raise ValueError("Duplicate discovered source")
    rows = []
    seen = set()
    packages = set()
    for owner in ("ProjectObject", "ProjectAudio", "ProjectExperienceData"):
        manifest, = (repo / "Plugins/Resources" / owner / "Data/Manifests").glob("public_generated_*.json")
        for row in json.loads(manifest.read_bytes())["assets"]:
            path = row["source_path"]
            f = sources[path]
            asset = repo / row["artifact_path"]
            if (path in seen or f["package"] in packages or row["package_name"] != f["package"]
                    or (repo / row["schema_path"]).resolve() != Path(scan["schemas"][f["type"]]).resolve()
                    or normalized_json_sha256(repo / path) != row["source_sha256"]
                    or hashlib.sha256(asset.read_bytes()).hexdigest() != row["artifact_sha256"]):
                raise ValueError(f"Accepted source, schema, package or digest mismatch: {path}")
            seen.add(path)
            packages.add(f["package"])
            rows.append(dict(row, id=f["id"], type=f["type"]))
    if not rows or seen != sources.keys():
        raise ValueError(f"Unaccounted definitions: {sorted(seen.symmetric_difference(sources))}")
    return rows


def object_definitions(repo, rows):
    objects = {}
    for row in rows:
        if row["type"] != "Object":
            continue
        identity = row["id"]
        doc = json.loads((repo / row["source_path"]).read_bytes())
        if identity in objects or doc["id"] != identity:
            raise ValueError(f"Object identity mismatch or duplicate: {identity}")
        objects[identity] = (row, doc)
    if not objects:
        raise ValueError("No object definitions in the accepted inventory")
    return objects


def requires_viewport(doc):
    return any(mesh.get("asset") and mesh.get("visibility") != "Hidden" for mesh in doc.get("meshes", []))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("repo", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.write_text(json.dumps(inventory(args.repo.resolve()), indent=2), encoding="utf-8")
