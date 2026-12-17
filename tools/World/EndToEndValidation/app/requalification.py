"""Reapply one owner's enrolled Matrix maps under the generated-content recovery lock."""
from __future__ import annotations

import os
from pathlib import Path

from World.CanonicalCompilation.api import canonical_active_path, validate_materialized

from . import execution
from .acceptance import _run_audit, accepted_run_evidence, gated_leg_records, verify_manifest_provenance
from .canonical_evidence import validate_matrix_authority
from .contracts import ValidationFailure, file_hash, load_profile, profile_path, read_json
from .enrollment import _required_profile, validate_producer_drift
from .execution import REPO_ROOT
from .immutable_canonical import pinned_authority


def _require(condition, message: str) -> None:
    if not condition:
        raise ValidationFailure("world_requalification_rejected", message)


def _inputs(scopes: list[dict]) -> dict:
    return {s["scope_id"]: (s["owning_layer"], s["input_identity"], sorted(s["consumer_references"]))
            for s in scopes}


def _preflight(audit: dict, expected: set[str], records: dict, active: dict, legs: dict) -> dict:
    scopes = audit["scopes"]
    placements = [s for s in scopes if s["owning_layer"] == "actor_placement"]
    maps = [s["input_identity"]["map_package"] for s in placements]
    _require(set(maps) <= records.keys() and len(set(maps)) == len(maps), "Unbound or duplicate placement scope")
    for scope in placements:
        identity = scope["input_identity"]
        owners = [s["scope_id"] for s in scopes if s["owning_layer"] == "map"
                  and s["input_identity"]["map_package"] == identity["map_package"]]
        _require(len(owners) == 1 and scope["consumer_references"] == owners
                 and identity["actor_placement_profile_sha256"] == scope["current_actor_placement_profile_sha256"],
                 "Placement owner or authored input changed")
    batch = expected.union(s["scope_id"] for s in placements)
    _require(batch == set(_inputs(scopes)) and len(batch) == len(scopes), "Matrix and enrolled scopes differ")
    validate_producer_drift(audit, batch)

    # A full Apply consumes an already approved child even if a partial Apply carried its base map.
    inputs = _inputs(scopes)
    for binding in active.get("canonical_input_compatibility", []):
        key = binding["map_scope_id"]
        layer, prior, consumers = inputs[key]
        effective = binding["effective_map_input_identity"]
        record = records[prior["map_package"]]
        _require(layer == "map" and prior == binding["base_map_input_identity"]
                 and binding["candidate"]["active_sha256"] == record["canonical_authority"]["active_sha256"]
                 and binding["candidate"]["result_sha256"] == record["realization_compile_result_sha256"]
                 and effective == dict(prior, compile_result_sha256=binding["candidate"]["result_sha256"]),
                 "Carried map differs from the selected Matrix input")
        inputs[key] = (layer, effective, consumers)
    geographic = [dict(s, input_identity=inputs[s["scope_id"]][1]) for s in scopes if s not in placements]
    problems = verify_manifest_provenance(geographic, legs)
    _require(not problems, "; ".join(problems))
    return inputs


def _verify_sources(settings: dict, evidence: dict) -> None:
    for name, cfg in settings.items():
        record = evidence["profiles"][name]
        active = canonical_active_path(REPO_ROOT, REPO_ROOT / cfg["compiler_profile_path"])
        authority = pinned_authority(REPO_ROOT, evidence["immutable_canonical_selection"], name, active)
        result = Path(record["realization_compile_result"])
        validate_matrix_authority(REPO_ROOT, record, active, authority, result)
        validate_materialized(result, authority)


def _apply(settings: dict, record: dict, placement: str | None, out: Path, replay: bool) -> None:
    package = settings["map_package"]
    out.mkdir(parents=True)
    base = [execution._powershell(), "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
            str(execution.REALIZE_SCRIPT), "-Map", package, "-NonInteractive"]

    def invoke(label: str, *args: str) -> dict:
        path = out / f"{label}.json"
        execution._run(label, [*base, *args, "-EvidencePath", str(path)], out / "logs")
        receipt = read_json(path)
        _require(receipt["status"] == "accepted" and receipt["map_package"] == package, f"{package} {label}")
        return receipt

    geo = invoke("geometry", "-Mode", "Apply", "-WorldDataPlugin", settings["world_data_plugin"],
                 "-CompileResult", record["realization_compile_result"],
                 "-RealizationProfile", str(REPO_ROOT / settings["realization_profile"]),
                 "-PresentationProfile", str(REPO_ROOT / settings["presentation_profile"]),
                 "-RuntimeProfile", str(REPO_ROOT / settings["runtime_profile"]),
                 "-AuthoredOverlayProfile", str(REPO_ROOT / settings["authored_overlay_profile"]))
    layers = geo["layer_inventories"]
    _require(geo["input_sha256"] == record["realization_compile_result_sha256"]
             and sorted(s["layer_id"] for s in layers) == sorted(s["layer_id"] for s in settings["expected_layers"]),
             f"{package} realized different inputs or layers")
    if replay:
        writes = ("created_actors", "updated_actors", "removed_actors", "self_saved_actor_mutations")
        _require(all(geo["changes"][key] == 0 for key in writes)
                 and all(s["final_dirty_units"] == [] for s in layers), f"{package} geometry replay changed")
    if placement:
        for mode in ("Apply", "Validate"):
            actors = invoke(f"placement_{mode}", "-ActorPlacementOnly", "-Mode", mode)
            _require(actors["actor_placement_profile_sha256"] == placement, f"{package} placement source changed")
            if replay or mode == "Validate":
                _require(actors["saved_anchors"] == actors["removed_anchors"] == 0, f"{package} placement changed")


def requalify(run_id: str, profile_value: str, operation_id: str) -> dict:
    marker_path, staging = execution._content_recovery_markers()
    marker = read_json(marker_path)
    _require(os.environ.get(execution.CONTENT_LOCK_TOKEN_ENV) and not staging.exists()
             and marker["operation_id"] == operation_id and marker.get("world_inventory_sha256")
             and marker["label"] == "world_requalification", "Use the World requalification lock owner")
    path = profile_path(profile_value)
    profile = load_profile(path)
    owner = _required_profile(profile)[1]["world_data_plugin"]
    _require(marker["world"]["world_data_plugin"] == owner, "World snapshot owner differs")
    run = accepted_run_evidence(run_id, profile["profile_id"])
    matrix = run["document"]
    _require(run["validation_profile"]["path"] == path.relative_to(REPO_ROOT).as_posix()
             and matrix["evidence"]["matrix_mode"] == "immutable_canonical", "Expected this profile's immutable Matrix")
    legs = gated_leg_records([run])
    settings = {name: _required_profile(profile, name)[1] for name, cfg in profile["profiles"].items()
                if cfg["world_data_plugin"] == owner}
    records = {cfg["map_package"]: matrix["evidence"]["profiles"][name] for name, cfg in settings.items()}
    presentations = {cfg["presentation_profile"] for cfg in settings.values()}
    _require(len(records) == len(settings) and len(presentations) == 1, "Expected distinct maps and one presentation")
    expected = {key for name in settings for key in
                matrix["metrics"]["profiles"][name]["unreal"]["manifest_lifecycle"]["enrolled_scopes"]}
    evidence = REPO_ROOT / "Saved/Validation/GeneratedContentRecovery" / operation_id
    before = read_json(evidence / "pre/world_audit.json")
    active = REPO_ROOT / before["active_set"]["path"]
    _require(file_hash(active) == before["active_set"]["sha256"] == marker["world"]["pre"]["active_set_sha256"],
             "World authority changed after snapshot")
    inputs = _preflight(before, expected, records, read_json(active), legs)
    placements = {identity["map_package"]: identity["actor_placement_profile_sha256"]
                  for layer, identity, _ in inputs.values() if layer == "actor_placement"}
    _verify_sources(settings, matrix["evidence"])

    for phase in ("apply", "replay"):
        for index, cfg in enumerate(settings.values()):
            package = cfg["map_package"]
            out = REPO_ROOT / "tmp/world/requalification" / operation_id / phase / str(index)
            _apply(cfg, records[package], placements.get(package), out, phase == "replay")
        audit = _run_audit(execution._powershell(), evidence, phase, evidence / f"{phase}.json", owner,
                           presentation_profile=REPO_ROOT / next(iter(presentations)))
        problems = verify_manifest_provenance(audit["scopes"], legs)
        _require(not problems and _inputs(audit["scopes"]) == inputs, "; ".join(problems) or "World inputs changed")
        if phase == "apply":
            applied = audit["active_set"]["sha256"]
        else:
            _require(applied == audit["active_set"]["sha256"], "Replay changed the active set")

    final = accepted_run_evidence(run_id, profile["profile_id"])
    _require(final["result_sha256"] == run["result_sha256"] and gated_leg_records([final]) == legs,
             "Matrix changed during requalification")
    _verify_sources(settings, final["document"]["evidence"])
    return {"operation_id": operation_id, "run_id": run_id, "active_set_sha256": applied,
            "scopes": len(inputs), "artifacts": sum(s["verified_artifact_count"] for s in audit["scopes"])}
