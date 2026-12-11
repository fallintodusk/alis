"""Regression controls for missing definition acceptance evidence."""
import json
from pathlib import Path
import tempfile
import unittest

from PIL import Image

from compare_definition_frames import VIEWS, compare_frames
from compare_definition_outcomes import evaluate
from definition_acceptance_inventory import object_definitions


class DefinitionAcceptanceTest(unittest.TestCase):
    def setUp(self):
        scratch = Path(__file__).resolve().parents[4] / "tmp/editor/definition_acceptance"
        scratch.mkdir(parents=True, exist_ok=True)
        tmp = tempfile.TemporaryDirectory(dir=scratch)
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.definitions = {
            "Bed": {"id": "Bed", "meshes": [{"id": "body", "asset": "/ProjectObject/SM_Bed"}]},
            "Chair": {"id": "Chair", "meshes": [{"id": "body", "asset": "/ProjectObject/SM_Chair"}]},
            "Trigger": {"id": "Trigger", "triggers": [{"id": "trigger", "kind": "Box"}]},
            "Hidden": {"id": "Hidden", "meshes": [{"id": "body", "asset": "/ProjectObject/SM_Hidden", "visibility": "Hidden"}]},
        }
        rows = []
        for identity, doc in self.definitions.items():
            path = self.root / f"{identity}.json"
            path.write_text(json.dumps(doc), encoding="utf-8")
            rows.append({"id": identity, "type": "Object", "source_path": path.name})
        self.objects = object_definitions(self.root, rows)

    def make_run(self, name, receipts, captures):
        run = self.root / name
        frames = run / "frames"
        frames.mkdir(parents=True)
        (run / "objects.json").write_text(json.dumps(receipts), encoding="utf-8")
        for identity in captures:
            for view in VIEWS:
                shade = 200 if view == "visible" else 0
                Image.new("RGB", (64, 64), (shade, shade, shade)).save(frames / f"{identity}-{view}.png")
        return run

    def test_passive_object_requires_mesh_result(self):
        bed = self.definitions["Bed"]
        for receipt in ({}, {"missing_meshes": None}):
            with self.subTest(receipt=receipt):
                self.assertEqual(evaluate(bed, receipt, {}), ["Missing mesh realization result"])
        self.assertEqual(evaluate(bed, {"missing_meshes": ["body"]}, {}), ["Authored meshes missing: ['body']"])
        self.assertEqual(evaluate(bed, {"missing_meshes": []}, {}), [])

    def test_authored_viewport_requirement_detects_blank_and_absent_receipts(self):
        for name, bed in (("blank", {"Bed": {}}), ("absent", {})):
            with self.subTest(name=name):
                run = self.make_run(name, dict(bed, Chair={"frames": list(VIEWS)}), ["Chair"])
                results = compare_frames(self.objects, [run])
                self.assertEqual(set(results), {"Bed", "Chair"})
                self.assertTrue(results["Chair"]["visible"])
                self.assertFalse(results["Bed"]["visible"])

    def test_incomplete_rerun_cannot_use_an_older_capture(self):
        good = {"frames": list(VIEWS)}
        first = self.make_run("first", {"Bed": good, "Chair": good}, ["Bed", "Chair"])
        retry = self.make_run("retry", {"Bed": good}, [])
        self.assertTrue(all(result["visible"] for result in compare_frames(self.objects, [first]).values()))
        current = compare_frames(self.objects, [first, retry])
        self.assertFalse(current["Bed"]["visible"])
        self.assertIn("Bed-visible.png", current["Bed"]["error"])
        self.assertTrue(current["Chair"]["visible"])


if __name__ == "__main__":
    unittest.main()
