"""Reconcile measured input, attachment and motion results with each authored object definition."""
import argparse
import collections
import json
import math
from pathlib import Path
import re


def vector(text):
    return tuple(float(x) for x in re.findall(r"[XYZW]=([-+.\deE]+)", text))


def rotation_yaw(transform):
    x, y, z, w = vector(transform.split("Translation")[0])
    return math.degrees(math.atan2(2*(w*z+x*y), 1-2*(y*y+z*z)))


def evaluate(doc, row, profiles):
    errors = []
    if "error" in row:
        errors.append(str(row["error"]) or "PIE observation failed")
    missing_meshes = row.get("missing_meshes")
    if not isinstance(missing_meshes, list):
        errors.append("Missing mesh realization result")
    elif missing_meshes:
        errors.append(f"Authored meshes missing: {missing_meshes}")
    if doc["id"] == "Hero" and not row.get("possessed"):
        errors.append("Unpossessed Hero")
    capabilities = doc.get("capabilities", [])
    locked = {s for c in capabilities if c["type"] == "Lockable" for s in c["scope"]}
    operations = {(op["kind"], op["scope"]): op for op in row.get("operations", [])}
    for cap in capabilities:
        kind = cap["type"]
        if kind not in ("Pickup", "Hinged", "Sliding", "LootContainer"):
            continue
        props = cap.get("properties", {})
        for scope in cap["scope"]:
            op = operations.get((kind, scope), {})
            valid = op.get("handled") and not op.get("error")
            if valid and kind == "Pickup":
                valid = op.get("consumed") and op.get("quantity") == int(props.get("InitialQuantity", 1))
            elif valid and kind == "LootContainer":
                expected = collections.Counter()
                storage = doc["sections"]["storage"]
                for entry in storage.get("seedEntries", []):
                    expected[entry["objectId"].split(":")[-1]] += entry.get("quantity", 1)
                grants = collections.Counter(op.get("grants", {}))
                observed = grants + collections.Counter(op.get("remaining", {}))
                profile_id = storage.get("lootProfileId", "").split(":")[-1]
                if profile_id:
                    profile = profiles[profile_id]
                    allowed = {e["objectId"].split(":")[-1]: e.get("quantity", 1) for e in profile["entries"]}
                    rolled = observed - expected
                    valid = all(name in allowed and qty % allowed[name] == 0 for name, qty in rolled.items())
                    picks = sum(qty // allowed[name] for name, qty in rolled.items() if name in allowed)
                    valid = valid and profile["pickCountMin"] <= picks <= profile["pickCountMax"] and expected <= observed
                else:
                    valid = observed == expected
                valid = valid and op.get("opened") and bool(grants) and (not op.get("remaining") or op.get("refused_without_space"))
            elif valid and scope in locked:
                valid = op.get("open") is False and op.get("moved") is False
            elif valid and kind == "Hinged":
                delta = rotation_yaw(op["after"]) - rotation_yaw(op["before"])
                error = (delta - float(props.get("OpenAngle", 90)) + 180) % 360 - 180
                valid = op.get("open") and abs(error) <= 2
            elif valid and kind == "Sliding":
                final = vector(op["after"].split("Translation=")[1].split("Scale3D")[0])
                if "OpenPosition" in props:
                    valid = op.get("open") and math.dist(final, vector(props["OpenPosition"])) <= 1
                else:
                    start = vector(op["before"].split("Translation=")[1].split("Scale3D")[0])
                    valid = op.get("open") and abs(math.dist(final, start) - float(props.get("OpenDistance", 100))) <= 1
            if not valid:
                errors.append(f"{kind} on {scope}")
    return errors


def main():
    from definition_acceptance_inventory import object_definitions

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("repo", type=Path)
    parser.add_argument("inventory", type=Path)
    parser.add_argument("records", type=Path, nargs="+", help="Base objects.json followed by targeted rerun receipts")
    args = parser.parse_args()
    measured = {}
    for path in args.records:
        measured.update(json.loads(path.read_bytes()))
    inventory = json.loads(args.inventory.read_bytes())
    profiles = {r["id"]: json.loads((args.repo / r["source_path"]).read_bytes())
                for r in inventory if r["type"] == "LootProfileDefinition"}
    expected = object_definitions(args.repo, inventory)
    extras = measured.keys() - expected.keys()
    if extras:
        raise ValueError(f"Unknown object receipts: {sorted(extras)}")
    failures = {}
    for identity, (row, doc) in expected.items():
        if identity not in measured:
            failures[identity] = ["Missing object receipt"]
            continue
        observation = measured[identity]
        if not isinstance(observation, dict):
            failures[identity] = ["Invalid object receipt"]
            continue
        errors = evaluate(doc, observation, profiles)
        kinds = {c["type"] for c in doc.get("capabilities", [])}
        if "/Fenestration/Door/" in row["source_path"] and kinds & {"Hinged", "Sliding"} and "Lockable" not in kinds:
            if observation.get("cross_closed") is not False or observation.get("cross_open") is not True:
                errors.append("Player capsule did not demonstrate a blocked and then traversable doorway")
        if errors:
            failures[identity] = errors
    print(json.dumps({"objects": len(expected), "failures": failures}, indent=2))
    raise SystemExit(bool(failures))


if __name__ == "__main__":
    main()
