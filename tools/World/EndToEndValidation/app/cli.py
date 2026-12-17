from __future__ import annotations

import argparse
import json
import shutil
import sys
from datetime import UTC, datetime
from pathlib import Path

from .checks import execute_checks, load_common_checks
from .contracts import (
    ValidationFailure,
    file_hash,
    load_profile,
    profile_path,
    validation_profile_contract,
    write_result,
)
from .execution import REPO_ROOT, execute
from .canonical_mode import require_world_only_changes
from .immutable_canonical import MODE as IMMUTABLE_MODE, selected_profiles, snapshot_selection
from .planning import changed_paths
from .validation import _validate_bootstrap, validate


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="ALIS world pipeline end-to-end validation")
    subcommands = parser.add_subparsers(dest="operation", required=True)
    check = subcommands.add_parser("check")
    check.add_argument("--bootstrap-preflight", required=True)
    run = subcommands.add_parser("run")
    run.add_argument("--profile", required=True)
    run.add_argument("--bootstrap-preflight", required=True)
    run.add_argument("--check-result", required=True)
    selection = run.add_mutually_exclusive_group()
    selection.add_argument("--from-canonical-authority", action="store_true")
    selection.add_argument("--from-immutable-canonical", action="store_true")
    run.add_argument("--changed-base")
    plan = subcommands.add_parser("plan")
    plan.add_argument("--base", default="HEAD")
    plan.add_argument("--from-immutable-canonical", action="store_true")
    inputs = subcommands.add_parser("refinement-inputs")
    inputs.add_argument("--profile", required=True)
    inputs.add_argument("--changed-base", required=True)
    inputs.add_argument("--candidate", action="append", required=True, metavar="PROFILE=PATH")
    inputs.add_argument("--bootstrap-preflight", required=True)
    verify_inputs = subcommands.add_parser("verify-refinement-inputs")
    verify_inputs.add_argument("--profile", required=True)
    verify_inputs.add_argument("--selection", required=True)
    verify_inputs.add_argument("--bootstrap-preflight", required=True)
    target = subcommands.add_parser('refinement-target')
    target.add_argument('--profile', required=True)
    target.add_argument('--selection', required=True)
    target.add_argument('--check-result', required=True)
    target.add_argument('--base-run', required=True)
    target.add_argument('--execute-layer', action='append', required=True)
    target.add_argument('--runtime-vantage-plan')
    target.add_argument('--bootstrap-preflight', required=True)
    verify_target = subcommands.add_parser('verify-refinement-target')
    verify_target.add_argument('--request', required=True)
    verify_target.add_argument('--bootstrap-preflight', required=True)
    accept = subcommands.add_parser("accept")
    accept.add_argument("--run", required=True)
    accept.add_argument("--profile", required=True)
    accept.add_argument("--bootstrap-preflight", required=True)
    accept.add_argument('--completion-evidence')
    enroll = subcommands.add_parser("enroll")
    enroll.add_argument("--run", required=True)
    enroll.add_argument("--profile", required=True)
    enroll.add_argument("--world", help="Enroll this exact Matrix world instead of the required package map")
    enroll.add_argument("--bootstrap-preflight", required=True)
    batch = subcommands.add_parser("requalify")
    batch.add_argument("--run", required=True)
    batch.add_argument("--profile", required=True)
    batch.add_argument("--operation-id", required=True)
    batch.add_argument("--bootstrap-preflight", required=True)
    return parser


def _base_result(operation_id: str, profile_id: str) -> dict[str, object]:
    return {
        "$schema": "https://alis.world/schemas/world-validation/validation-result-v1.json",
        "schema_version": 1,
        "operation_id": operation_id,
        "operation": "world_pipeline_validation",
        "status": "failed",
        "profile_id": profile_id,
        "checks": [],
        "metrics": {},
        "evidence": {},
        "errors": [],
    }


# Evidence retention. A territory run writes gigabytes; 91 accumulated runs once
# filled the volume and the next gate failed inside osmium with an unexplained
# "Write failed", far from the real cause. Each invocation therefore prunes older
# evidence OF ITS OWN KIND before writing new evidence: "check-" prunes checks,
# "run-" prunes runs, and neither touches the other or anything outside
# Saved/Validation/WorldPipeline. Durable authority never lives here - manifests
# reference nothing under this root - so pruning cannot break an accepted gate.
EVIDENCE_RETAINED = 5
WORK_RUNS_RETAINED = 2


def _prune_evidence(evidence_root: Path, prefix: str, retain: int = EVIDENCE_RETAINED) -> None:
    parent = evidence_root.parent
    if not parent.is_dir():
        return
    existing = sorted(
        (item for item in parent.iterdir() if item.is_dir() and item.name.startswith(prefix)),
        key=lambda item: item.name,
        reverse=True,
    )
    for stale in existing[retain:]:
        shutil.rmtree(stale, ignore_errors=True)


def _prune_work_runs(
    work_parent: Path,
    prefix: str = "run-",
    retain: int = WORK_RUNS_RETAINED,
) -> None:
    if not work_parent.is_dir():
        return
    existing = sorted(
        (item for item in work_parent.iterdir() if item.is_dir() and item.name.startswith(prefix)),
        key=lambda item: item.name,
        reverse=True,
    )
    for stale in existing[retain:]:
        shutil.rmtree(stale, ignore_errors=True)


def main(argv: list[str] | None = None) -> int:
    args = _parser().parse_args(argv)
    if args.operation in {'refinement-target', 'verify-refinement-target'}:
        from .refinement_target import run_target, verify_request
        try:
            from .contracts import read_json, validate_against
            validate_against(read_json(Path(args.bootstrap_preflight)), 'bootstrap-preflight.schema.json')
            code, outcome = run_target(args) if args.operation == 'refinement-target' else (0, verify_request(Path(args.request)))
        except Exception as error:
            code, outcome = 3, {'status': 'rejected', 'code': getattr(error, 'code', 'refinement_target_failed'), 'message': str(error)}
        print(json.dumps(outcome, ensure_ascii=True), file=sys.stdout if code == 0 else sys.stderr)
        return code
    if args.operation in {"refinement-inputs", "verify-refinement-inputs"}:
        return _refinement_inputs(args)
    if args.operation == "plan":
        from .planning import main as plan_main
        return plan_main(["--base", args.base, *(["--from-immutable-canonical"] if args.from_immutable_canonical else [])])
    if args.operation in {"enroll", "requalify"}:
        from .enrollment import enroll
        from .requalification import requalify

        try:
            if args.operation == "requalify":
                outcome = requalify(args.run, args.profile, args.operation_id)
            else:
                outcome = enroll(args.run, args.profile, args.world)
        except ValidationFailure as error:
            print(json.dumps({"status": "rejected", "code": error.code, "message": str(error), "details": error.details}), file=sys.stderr)
            return 3
        print(json.dumps({"status": "accepted", **outcome}))
        return 0
    if args.operation == "accept":
        from .acceptance import accept

        try:
            outcome = accept(args.run, args.profile, args.bootstrap_preflight, completion_evidence=args.completion_evidence)
        except ValidationFailure as error:
            print(json.dumps({"status": "rejected", "code": error.code, "message": str(error)}), file=sys.stderr)
            return 3
        print(json.dumps({"status": "accepted", **outcome}))
        return 0
    stamp = datetime.now(UTC).strftime("%Y%m%dT%H%M%SZ")
    if args.operation == "check":
        evidence_root = REPO_ROOT / "Saved" / "Validation" / "WorldPipeline" / f"check-{stamp}"
        _prune_evidence(evidence_root, "check-")
        result_path = evidence_root / "result.json"
        result = _base_result(f"check:common:{stamp}", "common_checks")
        try:
            execution = execute_checks(evidence_root, Path(args.bootstrap_preflight))
            bootstrap = _validate_bootstrap(execution["environment"])
            result.update({
                "status": "accepted",
                "checks": [
                    {"check": "bootstrap_environment", "status": "passed", **bootstrap},
                    {"check": "fault_injection_and_architecture", "status": "passed", "suites": len(execution["test_suites"])},
                ],
                "metrics": {"environment": execution["environment"]},
                "evidence": execution,
            })
            exit_code = 0
        except ValidationFailure as error:
            result["status"] = "rejected"
            result["errors"] = [{"code": error.code, "message": str(error), "details": error.details}]
            exit_code = 3
        except Exception as error:
            result["errors"] = [{"code": "internal_error", "message": "Unexpected common-check failure", "details": {"type": type(error).__name__}}]
            exit_code = 6
        write_result(result_path, result)
        stream = sys.stdout if exit_code == 0 else sys.stderr
        print(json.dumps({"status": result["status"], "result": str(result_path)}, ensure_ascii=True), file=stream)
        return exit_code
    try:
        resolved_profile_path = profile_path(args.profile)
        validation_profile_hash = file_hash(resolved_profile_path)
        initial_profile_contract = validation_profile_contract(resolved_profile_path)
        profile = load_profile(resolved_profile_path)
        if validation_profile_contract(resolved_profile_path) != initial_profile_contract:
            raise ValidationFailure(
                "validation_profile_changed_during_run",
                "The validation profile or a transitive input changed while it was being loaded",
            )
    except ValidationFailure as error:
        print(json.dumps({"status": "rejected", "code": error.code, "message": str(error)}), file=sys.stderr)
        return 3
    profile_id = profile["profile_id"]
    mode = IMMUTABLE_MODE if args.from_immutable_canonical else "canonical_authority" if args.from_canonical_authority else "full"
    changed = []
    immutable_selection = None
    if mode != "full":
        if not args.changed_base:
            print(json.dumps({"status": "rejected", "code": "canonical_mode_base_missing",
                "message": "Canonical Matrix requires --changed-base for the reviewed change"}), file=sys.stderr)
            return 3
        try:
            changed = changed_paths(args.changed_base)
            if mode == IMMUTABLE_MODE:
                immutable_selection = snapshot_selection(REPO_ROOT, profile, args.changed_base, resolved_profile_path)
            else:
                require_world_only_changes(
                    changed, args.changed_base, REPO_ROOT, validation_profile=resolved_profile_path,
                )
            selected = selected_profiles(profile)
            if not selected:
                raise ValidationFailure("canonical_mode_authority_missing", "No profile has promoted canonical authority")
            profile = {**profile, "profiles": selected}
        except Exception as error:
            code = getattr(error, "code", "canonical_mode_scope_unavailable")
            print(json.dumps({"status": "rejected", "code": code, "message": str(error)}), file=sys.stderr)
            return 3
    operation_id = f"validate:{profile_id}:{stamp}"
    evidence_root = REPO_ROOT / "Saved" / "Validation" / "WorldPipeline" / f"run-{stamp}"
    _prune_evidence(evidence_root, "run-")
    _prune_work_runs(REPO_ROOT / "tmp" / "world" / "end_to_end_validation", retain=1)
    result_path = evidence_root / "result.json"
    result = _base_result(operation_id, profile_id)
    try:
        common_checks = load_common_checks(Path(args.check_result))
        execution = execute(
            profile,
            f"run-{stamp}",
            evidence_root,
            Path(args.bootstrap_preflight),
            common_checks,
            mode,
        )
        execution["changed_base"] = args.changed_base if mode != "full" else None
        execution["changed_paths"] = changed
        if immutable_selection is not None:
            execution["immutable_canonical_selection"] = immutable_selection
        if validation_profile_contract(resolved_profile_path) != initial_profile_contract:
            raise ValidationFailure(
                "validation_profile_changed_during_run",
                "The validation profile or a transitive input changed during the Matrix run",
            )
        execution["validation_profile"] = {
            "path": resolved_profile_path.relative_to(REPO_ROOT).as_posix(),
            "sha256": validation_profile_hash,
        }
        execution["profile_input_contract"] = initial_profile_contract
        result["evidence"] = execution
        checks, metrics = validate(profile, execution)
        result.update({
            "status": "accepted",
            "checks": checks,
            "metrics": metrics,
            "evidence": execution,
        })
        exit_code = 0
    except ValidationFailure as error:
        result["status"] = "rejected"
        result["errors"] = [{"code": error.code, "message": str(error), "details": error.details}]
        exit_code = 3
    except Exception as error:
        result["errors"] = [{
            "code": "internal_error",
            "message": "Unexpected end-to-end validation failure",
            "details": {"type": type(error).__name__},
        }]
        exit_code = 6
    write_result(result_path, result)
    stream = sys.stdout if exit_code == 0 else sys.stderr
    print(json.dumps({"status": result["status"], "result": str(result_path)}, ensure_ascii=True), file=stream)
    return exit_code


def _refinement_inputs(args: argparse.Namespace) -> int:
    from .contracts import read_json
    from .refinement_selection import snapshot_candidates, validate_candidates

    try:
        resolved = profile_path(args.profile)
        profile = load_profile(resolved)
        if args.operation == "refinement-inputs":
            candidates = {}
            for value in args.candidate:
                name, separator, path = value.partition("=")
                if not separator or not name or not path or name in candidates:
                    raise ValidationFailure("refinement_candidate_unproven", "Candidates require unique PROFILE=PATH entries")
                candidates[name] = (REPO_ROOT / path).resolve()
            result = snapshot_candidates(REPO_ROOT, profile, args.changed_base, resolved, candidates)
        else:
            selection_path = (REPO_ROOT / args.selection).resolve()
            if not selection_path.is_relative_to((REPO_ROOT / "tmp").resolve()) or not selection_path.is_file():
                raise ValidationFailure("refinement_candidate_unproven", "Input selection must be an existing repository tmp file")
            before = file_hash(selection_path)
            selected = read_json(selection_path)
            if selected.get("base_selection", {}).get("validation_profile_path") != resolved.relative_to(REPO_ROOT).as_posix():
                raise ValidationFailure("refinement_candidate_unproven", "Input selection belongs to another validation profile")
            validate_candidates(REPO_ROOT, profile, selected)
            if file_hash(selection_path) != before:
                raise ValidationFailure("refinement_candidate_unproven", "Input selection changed during verification")
            result = {"status": "accepted", "selection_sha256": before, "candidates": selected["candidates"]}
    except ValidationFailure as error:
        print(json.dumps({"status": "rejected", "code": error.code, "message": str(error)}), file=sys.stderr)
        return 3
    print(json.dumps(result, ensure_ascii=True))
    return 0
