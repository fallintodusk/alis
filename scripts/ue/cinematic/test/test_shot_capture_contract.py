import hashlib
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import shot_capture_contract as contract


class ShotCaptureContractTest(unittest.TestCase):
    def setUp(self):
        self.plan = {
            "$schema": "shot-plan.schema.json",
            "id": "test_clock",
            "map": "/Game/Maps/Test",
            "duration": 5,
            "fps": 24,
            "fov": 75,
            "camera": [
                dict(t=t, x=0, y=0, z=0, pitch=0, yaw=0)
                for t in (0, 5)
            ],
            "daylight": {
                "start_utc": "2026-11-30T12:30:49Z",
                "rate": 24,
                "advance_start_seconds": 1,
                "advance_duration_seconds": 2,
            },
        }

    def test_freezes_validated_source_bytes(self):
        original = (json.dumps(self.plan, indent=2) + "\r\n").encode()
        scratch = Path(__file__).resolve().parents[4] / "tmp/cinematic/contract-tests"
        scratch.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch) as root:
            source, frozen = Path(root) / "source.json", Path(root) / "frozen.json"
            source.write_bytes(original)
            prepared = contract.freeze_plan(source, frozen)
            source.write_text("{}")
            self.assertEqual(frozen.read_bytes(), original)
            self.assertEqual(prepared["sha256"], hashlib.sha256(original).hexdigest())

    def test_rejects_bad_schema_and_schedule(self):
        for field, value, message in (
            ("advance_start_second", 0, "Additional properties"),
            ("start_utc", "2026-02-31T12:30:49Z", "date-time"),
            ("advance_duration_seconds", 5, "fit within the shot"),
            ("advance_duration_seconds", 0, "positive duration"),
        ):
            with self.subTest(field=field, value=value):
                plan = {**self.plan, "daylight": {**self.plan["daylight"], field: value}}
                with self.assertRaisesRegex(ValueError, message):
                    contract.parse_plan(json.dumps(plan).encode())

    def test_accepts_observed_lead_advance_and_tail_with_two_samples(self):
        events = self.events()
        evidence = contract.verify_daylight(self.plan, events, 2)
        self.assertEqual(evidence["samples"], 240)
        self.assertEqual(evidence["first_changed_frame"], 25)
        self.assertEqual(evidence["last_changed_frame"], 72)
        self.assertEqual(evidence["final_utc_ticks"] - evidence["initial_utc_ticks"], 480_000_000)

    def test_accepts_an_unscheduled_take_without_native_clock_events(self):
        del self.plan["daylight"]
        self.assertIsNone(contract.verify_daylight(self.plan, ["LogMovieRenderPipeline: Rendering"], 1))
        with self.assertRaisesRegex(ValueError, "unrequested daylight"):
            contract.verify_daylight(self.plan, self.events(), 1)

    def test_only_allows_an_incomplete_native_tail_after_the_output_range(self):
        events = self.events()
        trailing = events[-2].replace("frame=119", "frame=120")
        evidence = contract.verify_daylight(self.plan, [*events, trailing], 2)
        self.assertEqual(evidence["discarded_tail_samples"], 1)
        with self.assertRaisesRegex(ValueError, "complete daylight frame"):
            contract.verify_daylight(self.plan, [*events, trailing, trailing.replace("sample=0", "sample=1")], 2)

    def test_rejects_missing_or_wrong_native_evidence(self):
        cases = {
            "missed warmup": (0, ""),
            "skipped sample": (20, ""),
            "changed subsample": (50, self.events()[50].replace("ticks=", "ticks=1")),
            "bad final hold": (239, self.events()[239].replace("ticks=", "ticks=1")),
        }
        for label, (index, replacement) in cases.items():
            with self.subTest(label=label):
                events = self.events()
                events[index] = replacement
                with self.assertRaises(ValueError):
                    contract.verify_daylight(self.plan, events, 2)

    @staticmethod
    def events():
        start = 639_316_386_490_000_000
        prefix = "LogProjectCinematic: Display: [CaptureDaylight]"
        events = [f"{prefix} warmup ticks={start}"]
        for frame in range(120):
            ticks = start + min(max(frame - 24, 0), 48) * 10_000_000
            for sample in range(2):
                events.append(f"{prefix} frame={frame} sample={sample} count=2 ticks={ticks}")
        return events


if __name__ == "__main__":
    unittest.main()
