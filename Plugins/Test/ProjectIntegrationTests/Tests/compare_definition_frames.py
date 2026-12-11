"""Require viewport evidence for each visible authored object in the accepted inventory."""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image

from definition_acceptance_inventory import object_definitions, requires_viewport


VIEWS = ("visible", "hidden", "control", "negative")


def load_center(path):
    with Image.open(path) as image:
        width, height = image.size
        region = image.convert("RGB").crop((width // 4, height // 4, 3 * width // 4, 3 * height // 4))
        return np.asarray(region, dtype=np.int16)


def changed_pixels(visible, hidden, control):
    signal = np.abs(visible - hidden).max(axis=2)
    background = np.abs(hidden - control).max(axis=2)
    # Exclude pixels that change in the two hidden frames (animated sky, HUD and temporal noise).
    return int(np.count_nonzero((signal > 24) & (background < 8)))


def compare_frames(objects, runs):
    measured = {}
    for run in runs:
        for identity, row in json.loads((run / "objects.json").read_bytes()).items():
            if identity not in objects:
                raise ValueError(f"Unknown object receipt: {identity} in {run}")
            measured[identity] = (run, row)

    results = {}
    for identity, (_, doc) in objects.items():
        if not requires_viewport(doc):
            continue
        if identity not in measured:
            results[identity] = {"visible": False, "error": "Missing viewport receipt"}
            continue
        run, row = measured[identity]
        if not isinstance(row, dict) or row.get("frames") != list(VIEWS):
            results[identity] = {"visible": False, "error": "Missing or incomplete viewport frame list"}
            continue
        try:
            visible, hidden, control, negative = [
                load_center(run / "frames" / f"{identity}-{view}.png") for view in VIEWS
            ]
            if any(frame.shape != hidden.shape for frame in (visible, control, negative)):
                raise ValueError("Viewport frames have different dimensions")
            signal = changed_pixels(visible, hidden, control)
            control_signal = changed_pixels(negative, hidden, control)
        except (OSError, ValueError) as error:
            results[identity] = {"visible": False, "error": str(error)}
            continue
        threshold = max(64, round(0.001 * hidden.shape[0] * hidden.shape[1]))
        results[identity] = {"changed_pixels": signal, "threshold": threshold, "visible": signal >= threshold,
                             "hidden_control_pixels": control_signal}
    return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("repo", type=Path)
    parser.add_argument("inventory", type=Path)
    parser.add_argument("runs", type=Path, nargs="+", help="Base evidence directory followed by targeted reruns")
    parser.add_argument("--output", type=Path, help="Defaults to pixels.json in the last evidence directory")
    args = parser.parse_args()
    rows = json.loads(args.inventory.read_bytes())
    results = compare_frames(object_definitions(args.repo, rows), args.runs)
    output = args.output or args.runs[-1] / "pixels.json"
    output.write_text(json.dumps(results, indent=2))
    failures = [identity for identity, result in results.items()
                if not result["visible"] or result["hidden_control_pixels"] >= result["threshold"]]
    print(json.dumps({"visible_designs": len(results), "failures": failures}, indent=2))
    raise SystemExit(bool(failures))
