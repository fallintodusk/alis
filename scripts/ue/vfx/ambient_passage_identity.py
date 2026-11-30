"""Portable source identity for the ProjectVFX passage compiler."""

import argparse
import hashlib
from pathlib import Path


SOURCE_ROOTS = (
    "Plugins/Resources/ProjectVFX/Source",
    "Plugins/Resources/ProjectVFX/Data/Schemas",
    "Plugins/Systems/ProjectVFXSystem/Source",
)
SOURCE_SUFFIXES = {".cpp", ".h", ".cs", ".json"}
HOST_INPUTS = (
    "scripts/ue/vfx/ambient_passage_identity.py",
    "scripts/ue/vfx/generate_ambient_passages.ps1",
)


def compiler_sha256(repo_root: Path) -> str:
    paths = [repo_root / item for item in HOST_INPUTS]
    for relative in SOURCE_ROOTS:
        sources = [
            path for path in (repo_root / relative).rglob("*")
            if path.is_file() and path.suffix in SOURCE_SUFFIXES
        ]
        if not sources:
            raise ValueError(f"Missing ambient passage compiler inputs: {relative}")
        paths.extend(sources)

    rows = []
    for path in sorted(paths, key=lambda item: item.relative_to(repo_root).as_posix()):
        relative = path.relative_to(repo_root).as_posix()
        source = path.read_text(encoding="utf-8-sig")
        rows.append(f"{relative}\t{hashlib.sha256(source.encode('utf-8')).hexdigest()}\n")
    return hashlib.sha256("".join(rows).encode("utf-8")).hexdigest()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", required=True, type=Path)
    args = parser.parse_args()
    try:
        print(compiler_sha256(args.repo_root))
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
