"""Profile the preselected eight-site cohort on a disposable copy of the saved Kazan territory."""
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import uuid

from run_fit_baseline import canonical_active_path, digest, materialize_canonical, repo

sys.path.insert(0, str(repo / "scripts/config"))
from ue_conf import resolve_conf


def territory_digest(content, map_name):
    tree = hashlib.sha256()
    paths = [*sorted((content / "Generated/Territory").rglob("*")),
             *sorted((content / "__ExternalActors__/Generated/Territory" / map_name).rglob("*"))]
    for path in paths:
        if path.is_file():
            tree.update(path.relative_to(content).as_posix().encode() + b"\0")
            with path.open("rb") as stream:
                tree.update(hashlib.file_digest(stream, "sha256").digest())
    return tree.hexdigest()


def archive_fixture(token, output):
    content = (repo / "Plugins/World/ProjectWorldTestData/Content").resolve()
    for kind in ("", "__ExternalActors__", "__ExternalObjects__"):
        source = (content / kind / "Generated/BuildingProfile" / token).resolve()
        destination = (output / "fixture" / (kind or "Content")).resolve()
        if not source.is_relative_to(content) or not destination.is_relative_to(output):
            raise ValueError("Fixture path escaped its owner")
        if source.exists():
            destination.parent.mkdir(exist_ok=True)
            source.rename(destination)


def measure_visits(output, budget):
    if not math.isfinite(budget) or budget <= 0:
        raise ValueError("The territory must declare a positive, finite frame budget")
    results = {}
    for mode in ("absent", "enabled"):
        visits = []
        for visit in range(1, 4):
            folder = output / "packaged" / mode
            with (folder / f"{visit}-resident.csv").open(newline="") as stream:
                frames = sorted(float(row["frame_ms"]) for row in csv.DictReader(stream))
            if len(frames) != 600 or not all(math.isfinite(value) and value > 0 for value in frames):
                raise ValueError(f"Invalid frame sample for {mode}, visit {visit}")
            p95 = frames[math.ceil(0.95 * len(frames)) - 1]
            visits.append({"visit": visit, "resident_p95_ms": p95, "resident_max_ms": frames[-1],
                           "within_resident_budget": p95 <= budget})
        results[mode] = visits
    return {"resident_budget_ms": budget, "visits": results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    output = args.output.resolve()
    if not output.is_relative_to(repo / "tmp/world/building_assembly") or output.exists():
        parser.error("Choose a fresh output directory under tmp/world/building_assembly")
    owner = repo / "Plugins/World/ProjectWorldData"
    settings = json.loads((owner / "Data/Profiles/EndToEndValidation/kazan_territory_v1.validation.json").read_bytes())["profiles"]["kazan"]
    active = canonical_active_path(repo, repo / settings["compiler_profile_path"])
    canonical = materialize_canonical(repo, active, repo / settings["compiler_profile_path"])
    revision = digest(canonical)
    if revision != "6bc19c8d4eff2f905d03bd7ec2b997f879c6bf65c847e058fad6ebd66170f0a8" or (
            revision != json.loads(active.read_bytes())["selected_refinement"]["result_sha256"]):
        raise ValueError("The fixed performance cohort needs the Kazan revision used in its density census")
    output.mkdir(parents=True)
    original = Path(__file__).resolve().parents[1] / "Data/Kits/original_test_v1.json"
    kit = json.loads(original.read_bytes())
    kit["$schema"] = os.path.relpath((original.parent / kit["$schema"]).resolve(), output).replace(os.sep, "/")
    kit["parameters"]["maximum_support_span_m"] = 1.0
    candidate = output / "foundation-kit.json"
    candidate.write_text(json.dumps(kit, indent=2) + "\n", encoding="ascii")
    inputs = {"CANONICAL": canonical, "PROFILE": repo / settings["realization_profile"],
              "OVERLAYS": repo / settings["authored_overlay_profile"], "KIT": candidate}
    runtime = repo / settings["runtime_profile"]
    protected = {**inputs, "AUTHORITY": active, "ORIGINAL_KIT": original, "RUNTIME_PROFILE": runtime}
    config, _ = resolve_conf(repo / "scripts/config")
    engine = Path(config["UE_PATH"])
    env = {**os.environ, "UE_PATH": str(engine), "PROJECT_BUILDING_BASELINE_HASH": revision,
           "PROJECT_BUILDING_BASELINE_OUTPUT": str(output), "PROJECT_KAZAN_PROFILE_DIR": str(output),
           **{"PROJECT_BUILDING_BASELINE_" + key: str(path) for key, path in inputs.items()}}
    source_map = settings["map_package"]
    map_name = source_map.rsplit("/", 1)[-1]
    token = uuid.uuid4().hex
    fixture = f"/ProjectWorldTestData/Generated/BuildingProfile/{token}/L_Kazan"
    native = engine / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"

    def snapshot():
        return {**{key: digest(path) for key, path in protected.items()},
                "TERRITORY": territory_digest(owner / "Content", map_name)}

    before = snapshot()

    def run(command):
        subprocess.run([str(x) for x in command], env=env, cwd=repo, check=True,
                       creationflags=subprocess.CREATE_NO_WINDOW)

    try:
        run([native, repo / "Alis.uproject", source_map, "-run=WorldPartitionBuilderCommandlet",
             "-Builder=WorldPartitionRenameDuplicateBuilder", "-NewPackage=" + fixture, "-SCCProvider=None",
             "-EnablePlugins=ProjectWorldTestData,ProjectBuildingAssembly", "-DisablePlugins=ModelContextProtocol",
             "-unattended", "-nop4", "-NullRHI", f"-abslog={output / 'duplicate.log'}"])
        test = "Project.World.BuildingAssembly.PrepareKazanProfile"
        run(["powershell", "-NoProfile", "-File", repo / "scripts/ue/test/unit/run_cpp_tests_safe.ps1",
             "-Map", fixture, "-TestFilter", test, "-ExpectedTestNames", test, "-NoRHI", "-UseTestExitOnly",
             "-TimeoutSeconds", "600", "-LogDirectory", output / "preparation",
             "-ExtraArgs", "-EnablePlugins=ProjectWorldTestData,ProjectBuildingAssembly -nop4 -ProjectSkipFrontEnd"])
        cohort = output / "cohort.tsv"
        before["COHORT"] = digest(cohort)
        protected["COHORT"] = cohort
        run(["powershell", "-NoProfile", "-File", Path(__file__).with_name("run_packaged_handoff.ps1"),
             "-Map", fixture, "-Evidence", output])
    finally:
        archive_fixture(token, output)
        if before != snapshot():
            raise ValueError("A protected territory, fit input or cohort changed during the performance run")
    budget = json.loads(runtime.read_bytes())["budgets"]["p95_frame_time_ms"]
    report = {"map": source_map, "fixture": fixture, "sha256": before, **measure_visits(output, budget)}
    (output / "profile.json").write_text(json.dumps(report, indent=2) + "\n", encoding="ascii")
    for mode, visits in report["visits"].items():
        met = sum(visit["within_resident_budget"] for visit in visits)
        print(f"{mode}: {met}/{len(visits)} resident visits met the {budget:g} ms p95 budget")


if __name__ == "__main__":
    main()
