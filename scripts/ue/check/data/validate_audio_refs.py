#!/usr/bin/env python3
"""Validate audio cross-references: AudioPresetAsset capability properties.

Check:
  8. AudioPresetAsset capability property -> audio preset ID must exist
"""

from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from _lib.discovery import definitions, published_object_paths
from _lib.reporting import ErrorCollector


def validate_audio_refs(errors: ErrorCollector) -> None:
    published = published_object_paths("Audio")
    for row in definitions("Object"):
        path = Path(row["path"])
        data = row["data"]
        capabilities = data.get("capabilities")
        if not isinstance(capabilities, list):
            continue

        for cap_idx, cap in enumerate(capabilities):
            if not isinstance(cap, dict):
                continue
            props = cap.get("properties")
            if not isinstance(props, dict):
                continue

            asset_path = props.get("AudioPresetAsset")
            if not isinstance(asset_path, str) or not asset_path.strip():
                continue

            if asset_path.casefold() not in published:
                errors.add(
                    path.name,
                    f"capabilities[{cap_idx}].properties.AudioPresetAsset",
                    f"references non-existent audio preset '{asset_path}'",
                )


def main() -> int:
    errors = ErrorCollector()
    print("Validating audio references...")
    validate_audio_refs(errors)
    return errors.print_summary("Audio reference validation")


if __name__ == "__main__":
    raise SystemExit(main())
