"""Test the portable layout and optionally compare its facade runs with native PCG."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
from time import perf_counter

import jsonschema

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--pcg-facades", action="store_true", help="compare native PCG output in the live qualification editor")
args = parser.parse_args()

plugin = Path(__file__).resolve().parents[1]
repo = plugin.parents[2]
scratch = repo / 'tmp/world/building_assembly/host'
scratch.mkdir(parents=True, exist_ok=True)
kit = plugin / 'Data/Kits/original_test_v1.json'
jsonschema.Draft202012Validator(json.loads((kit.parent / '../Schemas/modular-kit.schema.json').read_text())).validate(json.loads(kit.read_text()))
exe = scratch / ('plan_test.exe' if os.name == 'nt' else 'plan_test')
module = plugin / 'Source/ProjectBuildingAssembly'
started = perf_counter()
subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++20', '-O2', '-Wall', '-Wextra',
                '-DPROJECTBUILDINGASSEMBLY_API=', '-I', str(module / 'Public'),
                str(module / 'Private/ProjectBuildingAssemblyPlan.cpp'), str(plugin / 'Tests/plan_test.cpp'),
                '-o', str(exe)], check=True)
subprocess.run([str(exe)], check=True)
print(f'Compile and test: {perf_counter()-started:.3f} seconds')

if args.pcg_facades:
    sys.path.insert(0, str(repo / "scripts/config"))
    sys.path.insert(0, str(repo / "scripts/ue/update"))
    from probe_unreal_mcp import Client, endpoint, verify
    from ue_conf import resolve_conf

    client = Client(endpoint(repo / ".mcp.json"))
    config, _ = resolve_conf(str(repo / "scripts/config"))
    verify(client, repo / "Alis.uproject", Path(config["UE_PATH"]))
    mesh_manifest = repo / "Plugins/Resources/ProjectMesh/Data/Manifests/Modules/accepted.json"
    paths = [record["output_object_path"] for record in json.loads(mesh_manifest.read_text())["records"]]
    resources = {path.rsplit(".", 1)[1]: path for path in paths}
    roles = json.loads(kit.read_text())["modules"]
    meshes = {role: resources[roles[role]] for role in ("wall", "window")}
    cases = []
    for line in subprocess.check_output([str(exe), "--facade-control"], text=True).splitlines():
        kind, *values = line.split()
        if kind == "case":
            name, cadence, accepted, floors, total = values
            cases.append(dict(name=name, cadence=int(cadence), accepted=bool(int(accepted)),
                              floors=int(floors), total=int(total), spans=[], panels=[]))
        elif kind == "span":
            cases[-1]["spans"].append([*map(int, values[:3]), *map(float, values[3:])])
        else:
            cases[-1]["panels"].append([kind, *map(float, values)])
    if [case["accepted"] for case in cases] != [True, True, False]:
        raise RuntimeError("The direct plan did not admit the two rectangles and refuse the over-budget control.")
    script = (plugin / "Tests/pcg_facades.py").read_text(encoding="utf-8")
    for case in cases:
        result = client.call("call_tool", {
            "toolset_name": "editor_toolset.toolsets.python_scripting.PythonScriptingTools",
            "tool_name": "execute_python",
            "arguments": {"script": {"language": "Python", "content": script + f"\nawait check_facades({case!r}, {meshes!r})"}},
        })
        receipt = json.loads(result["content"][0]["text"])["returnValue"]
        print(json.loads(receipt), flush=True)
