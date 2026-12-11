"""Replay the shared-kit fit on a selected validation territory without applying any layer."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
from collections import Counter

repo = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(repo / "tools"))
from World.CanonicalCompilation.api import canonical_active_path, materialize_canonical


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("territory", choices=("manhattan", "kazan"))
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    output = args.output.resolve()
    if not output.is_relative_to(repo / "tmp/world/building_assembly") or output.exists():
        parser.error("Choose a fresh output directory under tmp/world/building_assembly")

    data = repo / "Plugins/World/ProjectWorldData/Data"
    profiles = json.loads((data / "Profiles/EndToEndValidation/kazan_territory_v1.validation.json").read_bytes())
    settings = profiles["profiles"][args.territory]
    profile = repo / settings["compiler_profile_path"]
    active = canonical_active_path(repo, profile)
    authority_hash = digest(active)
    canonical = materialize_canonical(repo, active, profile)
    inputs = {
        "CANONICAL": canonical,
        "PROFILE": repo / settings["realization_profile"],
        "OVERLAYS": repo / settings["authored_overlay_profile"],
        "KIT": Path(__file__).resolve().parents[1] / "Data/Kits/original_test_v1.json",
    }
    hashes = {key: digest(path) for key, path in inputs.items()}
    # Bind the materialized result to the selected base or refinement in active.json.
    authority = json.loads(active.read_bytes())
    selected = authority.get("selected_refinement")
    expected = selected["result_sha256"] if selected else authority["compile_result_sha256"]
    if hashes["CANONICAL"] != expected or digest(active) != authority_hash:
        raise ValueError("Materialized result differs from the active authority")
    output.mkdir(parents=True)
    env = os.environ.copy()
    env.update({f"PROJECT_BUILDING_BASELINE_{key}": str(path) for key, path in inputs.items()})
    env.update(PROJECT_BUILDING_BASELINE_OUTPUT=str(output), PROJECT_BUILDING_BASELINE_PROFILE_ID=settings["compiler_profile"],
               PROJECT_BUILDING_BASELINE_HASH=expected, ALIS_NO_PERSISTENT_EDITOR="1")
    test = "Project.World.BuildingAssembly.FitBaseline"
    subprocess.run(["powershell", "-NoProfile", "-File", str(repo / "scripts/ue/test/unit/run_cpp_tests_safe.ps1"),
                    "-Mode", "Dev", "-Map", "/Engine/Maps/Entry", "-NoRHI", "-UseTestExitOnly",
                    "-TestFilter", test, "-ExpectedTestNames", test, "-TimeoutSeconds", "1800",
                    "-LogDirectory", str(output / "native"),
                    "-ExtraArgs", "-ProjectSkipFrontEnd -nop4"],
                   cwd=repo, env=env, check=True)
    if digest(active) != authority_hash or any(digest(path) != hashes[key] for key, path in inputs.items()):
        raise ValueError("A baseline input changed during replay")

    with (output / "sites.tsv").open(encoding="utf-8-sig", newline="") as stream:
        rows = list(csv.DictReader(stream, delimiter="\t"))
    by_id = {row["feature_id"]: row for row in rows}
    if not rows or len(by_id) != len(rows):
        raise ValueError("Empty site census or duplicate geographic building")
    shards = (canonical.parent / "canonical/features").glob("*.json")
    buildings = {f["feature_id"]: f["owner_cell_id"] for shard in shards
                 for f in json.loads(shard.read_bytes())["features"] if f["feature_class"] == "building"}
    if args.territory == "manhattan":
        anchor, irregular = "alis:osm:way:250440683", "alis:osm:way:250269730"
        cells = {buildings[anchor], buildings[irregular]}
        buildings = {key: cell for key, cell in buildings.items() if cell in cells}
    if buildings != {key: row["cell"] for key, row in by_id.items()}:
        raise ValueError("Site census differs from the authoritative building IDs and owner cells")
    report = {"territory": args.territory, "authority_sha256": authority_hash, "inputs_sha256": hashes,
              "sites": len(rows), "first_outcomes": dict(Counter(r["outcome"] for r in rows)),
              "single_volume_single_ring_corners": dict(Counter(r["corners"] for r in rows if r["corners"]))}
    (output / "summary.json").write_text(json.dumps(report, indent=2) + "\n", encoding="ascii")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
