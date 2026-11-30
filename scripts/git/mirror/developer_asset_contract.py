"""Shared identity rules for generated-definition release manifests."""

import hashlib
import json


GENERATED_DEFINITION_MANIFEST_VERSION = 2


def authority_selection_sha256(contract: dict, authority: dict) -> str:
    selection = {
        "contract_schema_version": contract["schema_version"],
        "authority": authority,
    }
    canonical = json.dumps(selection, sort_keys=True, separators=(",", ":"), allow_nan=False)
    return hashlib.sha256(canonical.encode("utf-8")).hexdigest()
