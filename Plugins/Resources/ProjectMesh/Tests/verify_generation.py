"""Exercise the real resource transaction against a fresh disposable mesh catalog."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
from uuid import uuid4


if not __debug__:
    raise RuntimeError("Run the verification with Python assertions enabled.")

plugin = Path(__file__).resolve().parents[1]
repo = plugin.parents[2]
case = repo / "tmp/mesh/generation" / uuid4().hex
recipes = case / "recipes"
recipes.mkdir(parents=True)


def run(mode, *extra, rejection=None):
    operation = uuid4().hex
    child = subprocess.run(
        ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
         str(repo / "scripts/ue/material/run_material_generation.ps1"), "-Domain", "Mesh",
         "-Mode", mode, "-TestRoot", str(case), "-OperationId", operation, *extra],
        capture_output=True, text=True,
    )
    if rejection:
        if child.returncode == 0:
            raise RuntimeError(f"Expected rejection for {mode}")
        receipt = case / "evidence/Rejected/host.receipt.json"
        evidence = json.loads(receipt.read_text(encoding="utf-8-sig")) if receipt.exists() else {}
        if (evidence.get("operation_id") != operation or evidence.get("status") != "rejected"
                or rejection not in evidence.get("commandlet_error", "")):
            raise RuntimeError(f"Unexpected rejection: {child.stdout} {child.stderr}")
        return
    if child.returncode:
        raise RuntimeError(child.stdout + child.stderr)
    evidence = json.loads(child.stdout.strip().splitlines()[-1])
    assert evidence["operation_id"] == operation and evidence["status"] == "accepted"
    return evidence


def state():
    files = sorted((case / "content/Modules").glob("*.uasset")) + [case / "manifests/accepted.json"]
    return {f.name: (hashlib.sha256(f.read_bytes()).hexdigest(), f.stat().st_mtime_ns) for f in files}


for source in (plugin / "Data/Modules").glob("*.json"):
    doc = json.loads(source.read_text())
    doc["$schema"] = os.path.relpath((source.parent / doc["$schema"]).resolve(), recipes).replace("\\", "/")
    (recipes / source.name).write_text(json.dumps(doc), encoding="ascii")

assert run("Regenerate")["generated"] == 2
initial = state()
assert run("Regenerate")["skipped"] == 2 and state() == initial
assert run("Validate")["skipped"] == 2 and state() == initial
frame_path = recipes / "OpenFrame.json"
frame = json.loads(frame_path.read_text())
frame["socket"]["position_cm"][2] = -49
frame_path.write_text(json.dumps(frame))
changed = run("Regenerate")
assert (changed["generated"], changed["skipped"]) == (1, 1)
accepted = state()
assert accepted["SM_UnitBlock.uasset"] == initial["SM_UnitBlock.uasset"]
assert accepted["SM_OpenFrame.uasset"][0] != initial["SM_OpenFrame.uasset"][0]
for invalid_name in (False, "nOnE"):
    frame["socket"]["name"] = invalid_name
    frame_path.write_text(json.dumps(frame))
    run("Regenerate", rejection="Invalid mesh module definition")
    assert {k: v[0] for k, v in state().items()} == {k: v[0] for k, v in accepted.items()}
frame["socket"]["name"] = "Base"
frame["BOXES"] = frame.pop("boxes")
frame_path.write_text(json.dumps(frame))
run("Regenerate", rejection="Invalid mesh module definition")
assert {k: v[0] for k, v in state().items()} == {k: v[0] for k, v in accepted.items()}
frame["boxes"] = frame.pop("BOXES")
frame["socket"]["position_cm"][2] = -48
frame_path.write_text(json.dumps(frame))
run("Regenerate", "-InjectFailure", "post-save", rejection="Injected post-save failure")
assert {k: v[0] for k, v in state().items()} == {k: v[0] for k, v in accepted.items()}
assert run("Regenerate")["generated"] == 1
assert run("Validate")["skipped"] == 2
frame_path.write_text(json.dumps(frame, indent=2))
run("Validate", rejection="Mesh resources require regeneration")
before_refresh = state()
refresh = run("Regenerate")
assert (refresh["generated"], refresh["skipped"]) == (0, 2)
after_refresh = state()
assert after_refresh["accepted.json"][0] != before_refresh["accepted.json"][0]
assert all(after_refresh[name] == value for name, value in before_refresh.items() if name.endswith(".uasset"))
assert run("Validate")["skipped"] == 2 and state() == after_refresh
missing = case / "content/Modules/SM_OpenFrame.uasset"
missing.unlink()
run("Regenerate", rejection="Accepted mesh package missing or modified")
assert not missing.exists() and state()["accepted.json"][0] == after_refresh["accepted.json"][0]
print(f"Verified manufacture, no-op, selective rebuild, source refresh, missing-package refusal and rollback: {case}")
