"""Compare two Kazan fit replays and walk a preselected sample with one imported design."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
from collections import Counter

repo = Path(__file__).resolve().parents[4]
scratch = repo / "tmp/world/building_assembly"
pilot = "alis:osm:way:158486328"
limit = "Unsupported modular dimensions or terrain support envelope"


def read_census(path):
    with (path / "sites.tsv").open(encoding="utf-8-sig", newline="") as stream:
        rows = list(csv.DictReader(stream, delimiter="\t"))
    result = {row["feature_id"]: row for row in rows}
    if not result or len(result) != len(rows):
        raise ValueError(f"Invalid census at {path}")
    return result


def select_sample(rows, features):
    selected = [pilot]
    cells = {rows[pilot]["cell"]}
    bands = ((.10, .25), (.35, .50), (.55, .70), (.75, .85), (.97, 1.0))
    for low, high in bands:
        eligible = [
            row for row in rows.values()
            if row["feature_id"] in features and row["cell"] not in cells
            and row["outcome"] == "accepted" and low <= float(row["support_span_m"]) <= high
            and float(row["width_m"]) > 3 and float(row["depth_m"]) > 5
        ]
        if not eligible:
            raise ValueError(f"No detached house in span {low}-{high} m")
        # Stable selection neutral to the eventual walk result, with one site per cell.
        chosen = min(eligible, key=lambda row: hashlib.sha256(row["feature_id"].encode()).digest())
        selected.append(chosen["feature_id"])
        cells.add(chosen["cell"])
    return selected


def kit_content(path):
    value = json.loads(path.read_bytes())
    declared = (path.parent / value["$schema"]).resolve()
    value["$schema"] = declared.relative_to(repo).as_posix()
    return value


def walk_outcome(returncode, run, feature, authority, expected_inputs, expected_kit):
    if returncode != 0:
        return "test failure"
    receipt = json.loads((run / "walk.json").read_bytes())
    kit = run / "foundation-kit.json"
    hashes = receipt["inputs_sha256"]
    if (receipt["feature_id"] != feature or receipt["treatment"] != "shell_control" or receipt["neighborhood"] is not False
            or receipt["steps"] is not False or receipt["authority_sha256"] != authority
            or any(hashes[key] != value for key, value in expected_inputs.items())
            or hashlib.sha256(kit.read_bytes()).hexdigest() != hashes["CANDIDATE_KIT"] or kit_content(kit) != expected_kit):
        raise ValueError(f"Traversal receipt does not match the sample at {feature}")
    return {"traversed_and_sealed": "walked both ways and stopped at blocker",
            "threshold_obstructed": "approach blocked during entry"}[receipt["outcome"]]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    output = args.output.resolve()
    if not output.is_relative_to(scratch) or output.exists():
        parser.error("Choose a fresh output directory under tmp/world/building_assembly")

    before = read_census(args.baseline)
    after = read_census(args.candidate)
    controls = [json.loads((path / "summary.json").read_bytes()) for path in (args.baseline, args.candidate)]
    data = repo / "Plugins/World/ProjectWorldData/Data/Canonical/kazan_territory_v1"
    authority_path = data / "active.json"
    authority_bytes = authority_path.read_bytes()
    authority = json.loads(authority_bytes)
    selected = authority["selected_refinement"]
    variant = kit_content(args.candidate / "foundation-kit.json")
    if before.keys() != after.keys() or variant["parameters"]["maximum_support_span_m"] != 1.0:
        raise ValueError("The pair must cover the same sites and use the 1 m candidate")
    for report in controls:
        if report["territory"] != "kazan" or report["sites"] != len(before) or (
            report["authority_sha256"] != hashlib.sha256(authority_bytes).hexdigest()
            or report["inputs_sha256"]["CANONICAL"] != selected["result_sha256"]
        ):
            raise ValueError("The fit reports must match the selected Kazan revision")
    common = ("CANONICAL", "PROFILE", "OVERLAYS")
    if any(controls[0]["inputs_sha256"][key] != controls[1]["inputs_sha256"][key] for key in common):
        raise ValueError("The runs consumed different World inputs")
    baseline_kit = Path(__file__).resolve().parents[1] / "Data/Kits/original_test_v1.json"
    baseline_bytes = baseline_kit.read_bytes()
    original = kit_content(baseline_kit)
    candidate_hash = hashlib.sha256((args.candidate / "foundation-kit.json").read_bytes()).hexdigest()
    original_hash = hashlib.sha256(baseline_bytes).hexdigest()
    if any(report["inputs_sha256"]["KIT"] != original_hash for report in controls) or (
        controls[1]["inputs_sha256"]["CANDIDATE_KIT"] != candidate_hash or original["parameters"]["maximum_support_span_m"] != .5
    ):
        raise ValueError("The fit reports must bind the original and candidate kits")
    sample_kit = kit_content(args.candidate / "foundation-kit.json")
    variant["parameters"]["maximum_support_span_m"] = .5
    if original != variant:
        raise ValueError("Only the foundation allowance may differ")
    changed = [key for key, row in before.items() if row != after[key]]
    for key in changed:
        previous, candidate = before[key], after[key]
        if (previous["cell"], previous["corners"]) != (candidate["cell"], candidate["corners"]) or (
            previous["outcome"] != limit or candidate["outcome"] not in ("accepted", "not emitted by World classifier")
            or not .5 < float(candidate["support_span_m"]) <= 1
        ):
            raise ValueError(f"Unexpected change in {key}")

    shards = (repo / "tmp/world/canonical_compilation/materialized/kazan_territory_v1"
              / selected["effective_identity"] / "canonical/features")
    detached = {item["feature_id"] for shard in shards.glob("*.json")
                for item in json.loads(shard.read_bytes())["features"]
                if item["attributes"].get("building_class") == "detached"}
    sites = select_sample(after, detached)
    output.mkdir(parents=True)
    summary = {"canonical_sha256": selected["result_sha256"], "sites": len(before),
               "unchanged": len(before) - len(changed),
               "baseline_accepted": sum(row["outcome"] == "accepted" for row in before.values()),
               "candidate_accepted": sum(row["outcome"] == "accepted" for row in after.values()),
               "changed_outcomes": dict(Counter(after[key]["outcome"] for key in changed)),
               "selected_sites": [{"feature_id": key, "cell": after[key]["cell"],
                                   "support_span_m": float(after[key]["support_span_m"])} for key in sites],
               "walks": []}
    result = output / "cohort.json"

    def save():
        result.write_text(json.dumps(summary, indent=2) + "\n", encoding="ascii")

    save()
    design = output / "definition"
    env = dict(os.environ, ALIS_NO_PERSISTENT_EDITOR="1", PROJECT_BUILDING_DESIGN_OUTPUT=design.as_posix())
    test = "Project.Definitions.Import.BuildingDesign"
    subprocess.run(["powershell", "-NoProfile", "-File", str(repo / "scripts/ue/test/unit/run_cpp_tests_safe.ps1"),
                    "-Mode", "Dev", "-Map", "/Engine/Maps/Entry", "-NoRHI", "-UseTestExitOnly",
                    "-TestFilter", test, "-ExpectedTestNames", test, "-TimeoutSeconds", "240",
                    "-LogDirectory", str(output / "import"), "-ExtraArgs", "-ProjectSkipFrontEnd -nop4"],
                   cwd=repo, env=env, check=True)
    design_hash = hashlib.sha256((design / "KazanDetachedFixture.uasset").read_bytes()).hexdigest()
    expected_inputs = {key: controls[0]["inputs_sha256"][key] for key in (*common, "KIT")}
    expected_inputs["DESIGN_PACKAGE"] = design_hash
    for key in sites:
        run = output / key.rsplit(":", 1)[-1]
        with (output / (run.name + ".log")).open("wb") as stream:
            execution = subprocess.run([sys.executable, "-B", str(Path(__file__).with_name("run_fit_baseline.py")),
                                        "kazan", str(run), "--hero-entrance", "--survey", "--feature", key,
                                        "--design-output", str(design)], cwd=repo, stdout=stream, stderr=subprocess.STDOUT)
        log = run / "native/tests.log"
        lines = log.read_text(encoding="utf-8-sig", errors="replace").splitlines() if log.is_file() else []
        events = [line.split("LogAutomationController: ", 1)[-1] for line in lines if "LogAutomationController:" in line]
        evidence = [line for line in events if re.match(
            r"(?:Site alis:|Design ObjectDefinition:|Fitted plan |Hero (?:maximum|entered|exited)|Confirmed foundation contact|Same approach stopped|Error: Hero walk timed out)", line)]
        outcome = walk_outcome(execution.returncode, run, key, controls[0]["authority_sha256"],
                               expected_inputs, sample_kit)
        if authority_path.read_bytes() != authority_bytes:
            raise ValueError("The selected canonical revision changed during the sample")
        summary["walks"].append({"feature_id": key, "outcome": outcome, "exit_code": execution.returncode,
                                 "evidence": evidence})
        save()
        if outcome == "test failure":
            raise SystemExit(f"The walk at {key} has an unexplained test failure. See the retained log.")


if __name__ == "__main__":
    main()
