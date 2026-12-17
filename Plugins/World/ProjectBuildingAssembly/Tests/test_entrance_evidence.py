"""Refusal paths for the native walkthrough evidence consumed by the Kazan cohort."""
import subprocess
import tempfile
import unittest
from pathlib import Path

from run_fit_baseline import digest, finish_replay, repo
from run_kazan_cohort import kit_content, walk_outcome


class EntranceEvidenceTest(unittest.TestCase):
    def setUp(self):
        scratch = repo / "tmp/world/building_assembly/evidence-tests"
        scratch.mkdir(parents=True, exist_ok=True)
        folder = tempfile.TemporaryDirectory(dir=scratch)
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        (self.root / "native").mkdir()
        self.source = self.root / "input"
        self.source.write_bytes(b"selected")
        self.authority = self.root / "active.json"
        self.authority.write_bytes(b"selected revision")
        self.hash = digest(self.authority)
        self.kit = self.root / "foundation-kit.json"
        self.kit.write_text('{"$schema": "kit.schema.json"}', encoding="ascii")
        self.inputs = {"CANONICAL": self.source, "PROFILE": self.source, "DESIGN_PACKAGE": self.source, "CANDIDATE_KIT": self.kit}
        self.hashes = {key: digest(path) for key, path in self.inputs.items()}

    def finish(self, event, code=0, treatment="shell_control", survey=True, neighborhood=False):
        lines = [f"EntranceFit site {treatment}", event]
        (self.root / "native/tests.log").write_text("\n".join("LogAutomationController: " + line for line in lines), encoding="utf-8")
        finish_replay(subprocess.CompletedProcess([], code), self.authority, self.hash,
                      self.inputs, self.hashes, self.root, "site", survey, neighborhood)

    def test_normal_walk_requires_automatic_fit_and_neighborhood_requires_return(self):
        with self.assertRaisesRegex(ValueError, "fitted treatment"):
            self.finish("EntranceObservation site traversed_and_sealed", survey=False)
        with self.assertRaisesRegex(ValueError, "return visit"):
            self.finish("EntranceObservation site traversed_and_sealed", treatment="steps", survey=False, neighborhood=True)
        self.assertFalse((self.root / "walk.json").exists())

    def test_fitted_direct_walk_cannot_stand_in_for_an_untreated_survey(self):
        self.finish("EntranceObservation site traversed_and_sealed", treatment="direct", survey=False)
        with self.assertRaisesRegex(ValueError, "does not match"):
            walk_outcome(0, self.root, "site", self.hash, self.hashes, kit_content(self.kit))

    def test_hash_failure_after_contact(self):
        self.source.write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "input changed"):
            self.finish("EntranceObservation site threshold_obstructed")
        self.assertFalse((self.root / "walk.json").exists())

    def test_timeout_without_contact(self):
        with self.assertRaisesRegex(ValueError, "Missing or ambiguous"):
            self.finish("Error: Hero walk timed out at stage 1, local cm Y=-180, mode Walking")
        self.assertFalse((self.root / "walk.json").exists())

    def test_native_error_after_contact(self):
        with self.assertRaises(subprocess.CalledProcessError):
            self.finish("EntranceObservation site threshold_obstructed", 1)
        self.assertFalse((self.root / "walk.json").exists())

    def test_cohort_requires_successful_wrapper_and_bound_observation(self):
        self.finish("EntranceObservation site threshold_obstructed")
        def read(code, site):
            return walk_outcome(code, self.root, site, self.hash, self.hashes, kit_content(self.kit))
        self.assertEqual(read(0, "site"), "approach blocked during entry")
        self.assertEqual(read(1, "site"), "test failure")
        with self.assertRaisesRegex(ValueError, "does not match"):
            read(0, "other-site")
        self.hashes["PROFILE"] = "different-profile"
        with self.assertRaisesRegex(ValueError, "does not match"):
            read(0, "site")


if __name__ == "__main__":
    unittest.main()
