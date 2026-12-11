"""Shared identity rules for generated-definition release manifests."""

import hashlib
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "ue/check/data/_lib"))
from schema_reference import declared_schema


GENERATED_DEFINITION_MANIFEST_VERSION = 3


def authority_selection_sha256(contract: dict, authority: dict) -> str:
    selection = {
        "contract_schema_version": contract["schema_version"],
        "authority": authority,
    }
    canonical = json.dumps(selection, sort_keys=True, separators=(",", ":"), allow_nan=False)
    return hashlib.sha256(canonical.encode("utf-8")).hexdigest()


def validate_definition_source(repo_root: Path, source: Path, collection: dict) -> None:
    schema_path = collection.get("schema_path")
    if not isinstance(schema_path, str) or not schema_path:
        raise ValueError(f"{source}: collection has no approved schema")
    schema = (repo_root / schema_path).resolve(strict=True)
    if not schema.is_relative_to(repo_root.resolve()):
        raise ValueError(f"{source}: approved schema is outside the repository")
    declared = declared_schema(source, json.loads(source.read_text(encoding="utf-8-sig")))
    if declared != schema:
        raise ValueError(f"{source}: declared schema {declared} differs from approved schema {schema}")
    document = json.loads(schema.read_text(encoding="utf-8-sig"))
    registration = document.get("x-alis-generator") if isinstance(document, dict) else None
    if not isinstance(registration, dict) or registration.get("Disabled"):
        raise ValueError(f"{source}: approved schema has no enabled generator registration")
    class_path = registration.get("DefinitionClass")
    expected_class = collection["asset_class"]
    if not isinstance(expected_class, str) or not re.fullmatch(
        r"/Script/[A-Za-z_][A-Za-z0-9_]*\.[A-Za-z_][A-Za-z0-9_]*", expected_class
    ):
        raise ValueError(f"{source}: invalid approved native asset class path {expected_class!r}")
    if class_path != expected_class:
        raise ValueError(f"{source}: registered asset class {class_path!r} does not match {expected_class!r}")
