"""Resolve the relative schema declaration shared by authoring and release checks."""

from pathlib import Path, PureWindowsPath


def declared_schema(source: Path, document: dict) -> Path:
    ref = document.get("$schema") if isinstance(document, dict) else None
    if not isinstance(ref, str) or not ref.strip() or PureWindowsPath(ref).anchor or ":" in ref or "#" in ref:
        raise ValueError(f"{source}: expected a relative $schema file path")
    return (source.parent / ref).resolve(strict=True)
