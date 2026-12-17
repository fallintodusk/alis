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


def finish_replay(execution, active, authority_hash, inputs, hashes, output, feature, survey, neighborhood):
    if digest(active) != authority_hash or any(digest(path) != hashes[key] for key, path in inputs.items()):
        raise ValueError("A baseline input changed during replay")
    execution.check_returncode()
    if feature:
        events = [line.partition("LogAutomationController: ")[2] for line in
                  (output / "native/tests.log").read_text(encoding="utf-8-sig").splitlines()]
        markers = [line for line in events if line.startswith("EntranceObservation ")]
        allowed = ["traversed_and_sealed"] + (["threshold_obstructed"] if survey else [])
        if len(markers) != 1 or markers[0] not in [f"EntranceObservation {feature} {value}" for value in allowed]:
            raise ValueError(f"Missing or ambiguous completed traversal at {feature}: {markers}")
        fitted = [line for line in events if line.startswith("EntranceFit ")]
        treatments = ["shell_control"] if survey else ["direct", "steps"]
        if len(fitted) != 1 or fitted[0] not in [f"EntranceFit {feature} {value}" for value in treatments]:
            raise ValueError(f"Missing or ambiguous fitted treatment at {feature}: {fitted}")
        if neighborhood and events.count(f"NeighborhoodRevisit {feature}") != 1:
            raise ValueError(f"Missing qualified return visit at {feature}")
        report = {"feature_id": feature, "outcome": markers[0].split()[-1], "steps": fitted[0].endswith(" steps"),
                  "treatment": fitted[0].split()[-1], "neighborhood": neighborhood,
                  "authority_sha256": authority_hash, "inputs_sha256": hashes}
        (output / "walk.json").write_text(json.dumps(report, indent=2) + "\n", encoding="ascii")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("territory", choices=("manhattan", "kazan"))
    parser.add_argument("output", type=Path)
    parser.add_argument("--hero-entrance", action="store_true", help="Walk the selected Kazan doorway in native PIE")
    parser.add_argument("--one-metre", action="store_true", help="Replay the census with the candidate foundation allowance")
    parser.add_argument("--feature", help="Canonical building ID for the entrance test")
    parser.add_argument("--survey", action="store_true", help="Accept measured threshold contact as a traversal observation")
    parser.add_argument("--neighborhood", action="store_true", help="Walk the saved territory before and after streaming out")
    parser.add_argument("--access-census", action="store_true", help="Measure entrance access on all geometrically admitted sites")
    parser.add_argument("--design-output", type=Path, help="Directory holding the imported ProjectObject test design")
    args = parser.parse_args()
    if (args.hero_entrance or args.one_metre) and args.territory != "kazan":
        parser.error("The candidate fixture requires Kazan")
    if ((args.one_metre or args.access_census) and args.hero_entrance) or (args.neighborhood and args.survey) or (
            (args.feature or args.design_output or args.survey or args.neighborhood) and not args.hero_entrance):
        parser.error("Select one test mode. Feature and design inputs apply to the entrance test.")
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
               PROJECT_BUILDING_BASELINE_HASH=expected, PROJECT_BUILDING_BASELINE_MEASURE_ACCESS=str(int(args.access_census)), ALIS_NO_PERSISTENT_EDITOR="1")
    test = "Project.World.BuildingAssembly.FitBaseline"
    render = ["-NoRHI"]
    extra = "-ProjectSkipFrontEnd -nop4"
    if args.hero_entrance or args.one_metre:
        # Keep the original kit as the refusal control; only the foundation allowance differs.
        original = inputs["KIT"]
        design = json.loads(original.read_bytes())
        design["$schema"] = os.path.relpath((original.parent / design["$schema"]).resolve(), output).replace(os.sep, "/")
        design["parameters"]["maximum_support_span_m"] = 1.0
        candidate = output / "foundation-kit.json"
        candidate.write_text(json.dumps(design, indent=2) + "\n", encoding="ascii")
        inputs["CANDIDATE_KIT"] = candidate
        hashes["CANDIDATE_KIT"] = digest(candidate)
        env["PROJECT_BUILDING_BASELINE_CANDIDATE_KIT"] = str(candidate)
    if args.one_metre:
        env["PROJECT_BUILDING_BASELINE_KIT"] = str(candidate)
    if args.hero_entrance:
        test = "Project.World.BuildingAssembly.KazanHeroEntrance"
        render = []
        env.update(PROJECT_BUILDING_BASELINE_FEATURE_ID=args.feature or "alis:osm:way:158486328",
                   PROJECT_BUILDING_BASELINE_NEIGHBORHOOD=str(int(args.neighborhood)), PROJECT_BUILDING_BASELINE_SURVEY=str(int(args.survey)),
                   PROJECT_BUILDING_BASELINE_DESIGN_OUTPUT="")
        extra += " -ResX=1280 -ResY=720"
        env.update(PROJECT_WORLD_STRUCTURE_GAME_MODE="/Script/ProjectSinglePlay.SinglePlayerGameMode",
                   PROJECT_WORLD_STRUCTURE_PAWN_CLASS="/Script/ProjectCharacter.DefinitionCharacter",
                   PROJECT_WORLD_STRUCTURE_PAWN_DEFINITION="ObjectDefinition:Hero")
        if args.feature:
            env["PROJECT_BUILDING_BASELINE_FEATURE_ID"] = args.feature
        if args.design_output:
            design_root = args.design_output.resolve()
            package = design_root / "KazanDetachedFixture.uasset"
            if not package.is_relative_to(repo / "tmp/world/building_assembly") or not package.is_file():
                parser.error("The entrance design must be an imported scratch package.")
            env["PROJECT_BUILDING_BASELINE_DESIGN_OUTPUT"] = design_root.as_posix()
            inputs["DESIGN_PACKAGE"] = package
            hashes["DESIGN_PACKAGE"] = digest(package)
    execution = subprocess.run(["powershell", "-NoProfile", "-File", str(repo / "scripts/ue/test/unit/run_cpp_tests_safe.ps1"),
                    "-Mode", "Dev", "-Map", settings["map_package"] if args.neighborhood else "/Engine/Maps/Entry", *render, "-UseTestExitOnly",
                    "-TestFilter", test, "-ExpectedTestNames", test, "-TimeoutSeconds", "1800",
                    "-LogDirectory", str(output / "native"),
                    "-ExtraArgs", extra],
                   cwd=repo, env=env)
    finish_replay(execution, active, authority_hash, inputs, hashes, output,
                  env["PROJECT_BUILDING_BASELINE_FEATURE_ID"] if args.hero_entrance else None, args.survey, args.neighborhood)
    if args.hero_entrance:
        return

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
    if args.access_census:
        counts = Counter(row["entrance_access"] for row in rows if row["outcome"] == "accepted")
        if counts.keys() - {"direct", "steps", "massing"} or any(row["entrance_access"] for row in rows if row["outcome"] != "accepted"):
            raise ValueError("Access decisions do not cover the geometrically admitted census")
        report["entrance_access"] = counts
    (output / "summary.json").write_text(json.dumps(report, indent=2) + "\n", encoding="ascii")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
