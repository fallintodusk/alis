from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch


REPO_ROOT = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(REPO_ROOT / "tools"))

from World.EndToEndValidation.app.contracts import ValidationFailure, file_hash
from World.EndToEndValidation.app import enrollment, requalification


MAP = "/ProjectWorldData/Generated/Territory/L_ProjectWorldKazanTerritory"
IDENTITY = {
    "compile_result_sha256": "a" * 64,
    "presentation_profile_sha256": "b" * 64,
    "runtime_profile_sha256": "none",
    "authored_overlay_profile_sha256": "c" * 64,
    "map_package": MAP,
}


def scope(scope_id: str, owning_layer: str, manifest_sha: str, identity: dict | None = None) -> dict:
    return {
        "scope_id": scope_id,
        "owning_layer": owning_layer,
        "manifest_sha256": manifest_sha,
        "input_identity": identity or {},
        "consumer_references": [],
        "artifact_set_sha256": "d" * 64,
    }


class EnrollmentTests(unittest.TestCase):
    def test_batch_is_closed_over_matrix_maps_and_their_own_placements(self) -> None:
        other = MAP + "Other"
        records = {MAP: {}, other: {}}
        legs = {key: dict(IDENTITY, map_package=key) for key in records}
        scopes = [scope(key, "map", "d" * 64, legs[key]) for key in records]
        placement = scope("anchor", "actor_placement", "e" * 64,
                          {"map_package": MAP, "actor_placement_profile_sha256": "f" * 64})
        placement["current_actor_placement_profile_sha256"] = "f" * 64
        placement["consumer_references"] = [MAP]
        audit = {"status": "accepted", "scopes": [*scopes, placement]}
        legs = {key: dict(identity, runtime_profile_sha256=None) for key, identity in legs.items()}
        check = requalification._preflight
        self.assertEqual(set(check(audit, set(records), records, {}, legs)), {MAP, other, "anchor"})
        with self.assertRaises(ValidationFailure):
            check(audit, {MAP}, records, {}, legs)
        placement["input_identity"]["map_package"] = "unrelated"
        with self.assertRaises(ValidationFailure):
            check(audit, set(records), records, {}, legs)

    def test_batch_accepts_only_the_carried_map_bound_to_the_selected_child(self) -> None:
        child = "e" * 64
        selected = dict(IDENTITY, compile_result_sha256=child)
        records = {MAP: {"canonical_authority": {"active_sha256": "f" * 64},
                         "realization_compile_result_sha256": child}}
        binding = {"map_scope_id": "map", "base_map_input_identity": IDENTITY,
                   "effective_map_input_identity": selected,
                   "candidate": {"active_sha256": "f" * 64, "result_sha256": child}}
        active = {"canonical_input_compatibility": [binding]}
        audit = {"status": "accepted", "scopes": [scope("map", "map", "d" * 64, IDENTITY)]}
        legs = {MAP: dict(selected, runtime_profile_sha256=None)}
        inputs = requalification._preflight(audit, {"map"}, records, active, legs)
        self.assertEqual(inputs["map"][1], selected)
        binding["candidate"]["active_sha256"] = "0" * 64
        with self.assertRaises(ValidationFailure):
            requalification._preflight(audit, {"map"}, records, active, legs)

    def test_explicit_world_selects_an_exact_durable_matrix_leg(self) -> None:
        path = REPO_ROOT / "Plugins/World/ProjectWorldData/Data/Profiles/EndToEndValidation/kazan_territory_v1.validation.json"
        profile = json.loads(path.read_text(encoding="utf-8"))

        self.assertEqual("kazan", enrollment._required_profile(profile)[0])
        self.assertEqual(
            ("manhattan", profile["profiles"]["manhattan"]),
            enrollment._required_profile(profile, "manhattan"),
        )
        with self.assertRaises(ValidationFailure) as raised:
            enrollment._required_profile(profile, "unlisted")
        self.assertEqual("enrollment_world_unknown", raised.exception.code)

    def test_wrapper_receipt_uses_realization_evidence_root(self) -> None:
        receipt = enrollment._wrapper_receipt_path("enroll-test")

        self.assertEqual(
            enrollment.REALIZATION_EVIDENCE_ROOT / "enroll-test" / "wrapper.json",
            receipt,
        )

    def test_pre_enrollment_allows_only_target_scope_fingerprint_drift(self) -> None:
        vegetation = scope("layer_territory_vegetation", "vegetation", "1" * 64, IDENTITY)
        vegetation["generator_fingerprint_is_current"] = False
        audit = {
            "status": "rejected",
            "checks": [{"name": "generator_fingerprint_current", "passed": False}],
            "failures": ["generator_fingerprint_current: vegetation stale"],
            "scopes": [vegetation],
        }

        enrollment._validate_pre_enrollment_audit(audit, MAP, {"vegetation"})

        unrelated = dict(vegetation, scope_id="layer_other_vegetation")
        unrelated["input_identity"] = {"map_package": "/ProjectWorldData/Generated/Other"}
        audit["scopes"] = [unrelated]
        with self.assertRaises(ValidationFailure) as raised:
            enrollment._validate_pre_enrollment_audit(audit, MAP, {"vegetation"})
        self.assertEqual("enrollment_pre_audit_rejected", raised.exception.code)

    def test_pre_enrollment_keeps_non_fingerprint_audit_failures_closed(self) -> None:
        audit = {
            "status": "rejected",
            "checks": [{"name": "artifacts_intact", "passed": False}],
            "failures": ["artifacts_intact: changed bytes"],
            "scopes": [],
        }

        with self.assertRaises(ValidationFailure) as raised:
            enrollment._validate_pre_enrollment_audit(audit, MAP, {"vegetation"})
        self.assertEqual("enrollment_pre_audit_rejected", raised.exception.code)

    def test_post_enrollment_adds_only_exact_territory_scopes_and_shared_consumer(self) -> None:
        old = scope("map_p0", "map", "1" * 64, {"map_package": "/ProjectWorldData/Generated/P0/L_Old"})
        prior_presentation = scope("presentation_shared", "presentation", "2" * 64, {
            "map_package": "shared", "presentation_profile_sha256": "b" * 64,
        })
        prior_presentation["consumer_references"] = ["map_p0"]
        territory_map = scope("map_territory", "map", "3" * 64, IDENTITY)
        terrain = scope("layer_territory_terrain", "terrain", "4" * 64, IDENTITY)
        water = scope("layer_territory_water", "water", "5" * 64, IDENTITY)
        presentation = scope("presentation_shared", "presentation", "6" * 64, {
            "map_package": "shared", "presentation_profile_sha256": "b" * 64,
        })
        presentation["consumer_references"] = ["map_p0", "map_territory"]
        leg_records = {MAP: {
            "compile_result_sha256": "a" * 64,
            "presentation_profile_sha256": "b" * 64,
            "runtime_profile_sha256": None,
            "authored_overlay_profile_sha256": "c" * 64,
        }}
        result = enrollment._validate_post_enrollment(
            {"scopes": [old, prior_presentation]},
            {"scopes": [old, territory_map, terrain, water, presentation]},
            MAP,
            {"terrain", "water"},
            "b" * 64,
            leg_records,
        )
        self.assertEqual(
            ["layer_territory_terrain", "layer_territory_water", "map_territory"], result
        )

        with self.assertRaises(ValidationFailure) as raised:
            enrollment._validate_post_enrollment(
                {"scopes": [old]}, {"scopes": [old, territory_map, terrain, water, presentation]},
                MAP, {"terrain", "water"}, "b" * 64, leg_records,
            )
        self.assertEqual("enrollment_presentation_consumer_mismatch", raised.exception.code)

        changed_presentation_artifacts = dict(presentation, artifact_set_sha256="e" * 64)
        with self.assertRaises(ValidationFailure) as raised:
            enrollment._validate_post_enrollment(
                {"scopes": [old, prior_presentation]},
                {"scopes": [old, territory_map, terrain, water, changed_presentation_artifacts]},
                MAP,
                {"terrain", "water"},
                "b" * 64,
                leg_records,
            )
        self.assertEqual("enrollment_existing_scope_changed", raised.exception.code)

        changed_old = dict(old, manifest_sha256="f" * 64)
        with self.assertRaises(ValidationFailure) as raised:
            enrollment._validate_post_enrollment(
                {"scopes": [old, prior_presentation]},
                {"scopes": [changed_old, territory_map, terrain, water, presentation]},
                MAP,
                {"terrain", "water"},
                "b" * 64,
                leg_records,
            )
        self.assertEqual("enrollment_existing_scope_changed", raised.exception.code)

    def test_post_enrollment_rejects_presentation_change_for_existing_map(self) -> None:
        territory_map = scope("map_territory", "map", "1" * 64, IDENTITY)
        terrain = scope("layer_territory_terrain", "terrain", "2" * 64, IDENTITY)
        roads = scope("layer_territory_roads", "roads", "3" * 64, IDENTITY)
        prior_presentation = scope("presentation_shared", "presentation", "4" * 64, {
            "map_package": "shared", "presentation_profile_sha256": "b" * 64,
        })
        prior_presentation["consumer_references"] = ["map_territory"]
        changed_presentation = dict(prior_presentation, manifest_sha256="5" * 64)
        leg_records = {MAP: {
            "compile_result_sha256": "a" * 64,
            "presentation_profile_sha256": "b" * 64,
            "runtime_profile_sha256": None,
            "authored_overlay_profile_sha256": "c" * 64,
        }}

        with self.assertRaises(ValidationFailure) as raised:
            enrollment._validate_post_enrollment(
                {"scopes": [territory_map, terrain, roads, prior_presentation]},
                {"scopes": [territory_map, terrain, roads, changed_presentation]},
                MAP,
                {"terrain", "roads"},
                "b" * 64,
                leg_records,
            )

        self.assertEqual("enrollment_existing_scope_changed", raised.exception.code)

    def test_post_enrollment_allows_only_matrix_proven_existing_map_scopes(self) -> None:
        prior_map = scope("map_territory", "map", "1" * 64, IDENTITY)
        prior_roads = scope("layer_territory_roads", "roads", "2" * 64, IDENTITY)
        presentation = scope("presentation_shared", "presentation", "3" * 64, {
            "map_package": "shared", "presentation_profile_sha256": "b" * 64,
        })
        presentation["consumer_references"] = ["map_territory"]
        unrelated = scope("map_p0", "map", "4" * 64, {
            "map_package": "/ProjectWorldData/Generated/P0/L_Old",
        })
        current_map = dict(prior_map, manifest_sha256="5" * 64)
        current_roads = dict(prior_roads, manifest_sha256="6" * 64)
        leg_records = {MAP: {
            "compile_result_sha256": "a" * 64,
            "presentation_profile_sha256": "b" * 64,
            "runtime_profile_sha256": None,
            "authored_overlay_profile_sha256": "c" * 64,
        }}

        result = enrollment._validate_post_enrollment(
            {"scopes": [prior_map, prior_roads, presentation, unrelated]},
            {"scopes": [current_map, current_roads, presentation, unrelated]},
            MAP,
            {"roads"},
            "b" * 64,
            leg_records,
        )
        self.assertEqual(["layer_territory_roads", "map_territory"], result)

        changed_unrelated = dict(unrelated, manifest_sha256="7" * 64)
        with self.assertRaises(ValidationFailure) as raised:
            enrollment._validate_post_enrollment(
                {"scopes": [prior_map, prior_roads, presentation, unrelated]},
                {"scopes": [current_map, current_roads, presentation, changed_unrelated]},
                MAP,
                {"roads"},
                "b" * 64,
                leg_records,
            )
        self.assertEqual("enrollment_existing_scope_changed", raised.exception.code)

    def test_existing_actor_placement_is_protected_during_geographic_enrollment(self) -> None:
        city = scope("map_city", "map", "1" * 64, IDENTITY)
        roads = scope("layer_roads", "roads", "2" * 64, IDENTITY)
        surface = scope("presentation_city", "presentation", "3" * 64, dict(IDENTITY, map_package="shared"))
        surface["consumer_references"] = [city["scope_id"]]
        placement = scope("actor_placement_city", "actor_placement", "4" * 64, {"map_package": MAP})
        placement["consumer_references"] = [city["scope_id"]]
        records = {MAP: dict(IDENTITY, runtime_profile_sha256=None)}

        def verify(prior, current):
            return enrollment._validate_post_enrollment(
                {"scopes": [city, roads, surface, *prior]}, {"scopes": [city, roads, surface, *current]},
                MAP, {"roads"}, IDENTITY["presentation_profile_sha256"], records,
            )

        self.assertEqual(["layer_roads", "map_city"], verify([placement], [placement]))
        for prior, current, expected in (
            ([placement], [dict(placement, manifest_sha256="5" * 64)], "enrollment_existing_scope_changed"),
            ([placement], [], "enrollment_existing_scope_changed"),
            ([], [placement], "enrollment_unexpected_scopes"),
            ([], [scope("map_foreign", "map", "6" * 64, {"map_package": "/Other"})], "enrollment_unexpected_scopes"),
        ):
            with self.subTest(expected=expected, current=current), self.assertRaises(ValidationFailure) as raised:
                verify(prior, current)
            self.assertEqual(expected, raised.exception.code)

    def test_placement_provenance_requires_its_audited_source_and_accepted_map(self) -> None:
        city = scope("map_city", "map", "1" * 64, IDENTITY)
        identity = dict(map_package=MAP, actor_placement_profile_sha256="2" * 64,
                        compile_result_sha256="none", presentation_profile_sha256="none", runtime_profile_sha256="none")
        placement = scope("actor_placement_city", "actor_placement", "3" * 64, identity)
        placement.update(consumer_references=["map_city"], current_actor_placement_profile_sha256="2" * 64,
                         generator_fingerprint_is_current=True)
        records = {MAP: dict(IDENTITY, runtime_profile_sha256=None)}
        self.assertEqual([], enrollment.verify_manifest_provenance([city, placement], records))
        for change in (
            {"current_actor_placement_profile_sha256": None}, {"current_actor_placement_profile_sha256": "4" * 64},
            {"generator_fingerprint_is_current": False}, {"consumer_references": []},
            {"consumer_references": ["map_foreign"]}, {"input_identity": dict(identity, compile_result_sha256="a" * 64)},
        ):
            with self.subTest(change=change):
                self.assertTrue(enrollment.verify_manifest_provenance([city, dict(placement, **change)], records))

    def test_matrix_canonical_authority_change_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory(dir=REPO_ROOT / "tmp") as directory:
            root = Path(directory)
            active = root / "active.json"
            materialized = root / "compile_result.json"
            active.write_text("active", encoding="utf-8")
            materialized.write_text("compile", encoding="utf-8")
            authority = {
                "authority_id": "territory:authority",
                "inputs_hash": "d" * 64,
                "bundle": {"sha256": "e" * 64},
                "compile_result_sha256": file_hash(materialized),
            }
            record = {
                "canonical_authority": {
                    "active_path": active.relative_to(REPO_ROOT).as_posix(),
                    "active_sha256": file_hash(active),
                    "authority_id": authority["authority_id"],
                    "inputs_hash": authority["inputs_hash"],
                    "bundle_sha256": authority["bundle"]["sha256"],
                    "compile_result_sha256": authority["compile_result_sha256"],
                },
                "realization_compile_result_sha256": file_hash(materialized),
            }
            enrollment._validate_matrix_authority(record, active, authority, materialized)
            active.write_text("changed", encoding="utf-8")
            with self.assertRaises(ValidationFailure) as raised:
                enrollment._validate_matrix_authority(record, active, authority, materialized)
        self.assertEqual("matrix_canonical_authority_stale", raised.exception.code)

    def test_stale_matrix_is_rejected_before_wrapper_mutation(self) -> None:
        with tempfile.TemporaryDirectory(dir=REPO_ROOT / "tmp") as directory, patch.object(
            enrollment, "ENROLLMENT_ROOT", Path(directory)
        ), patch.object(
            enrollment,
            "accepted_run_evidence",
            side_effect=ValidationFailure("common_checks_stale", "stale"),
        ), patch.object(enrollment, "_run") as run:
            with self.assertRaises(ValidationFailure) as raised:
                enrollment.enroll(
                    "run-stale",
                    "Plugins/World/ProjectWorldData/Data/Profiles/EndToEndValidation/kazan_territory_v1.validation.json",
                )
            receipts = list(Path(directory).rglob("result.json"))
            receipt_status = json.loads(receipts[0].read_text(encoding="utf-8"))["status"]
        self.assertEqual("common_checks_stale", raised.exception.code)
        self.assertEqual(1, len(receipts))
        self.assertEqual("rejected", receipt_status)
        run.assert_not_called()


if __name__ == "__main__":
    unittest.main()
