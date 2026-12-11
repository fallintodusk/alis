"""Schema-selected definition indexes for one offline validation run."""
from functools import lru_cache
from pathlib import Path

from .definition_sources import scan


def repo_root() -> Path:
    return Path(__file__).resolve().parents[5]


def object_content_root() -> Path:
    return repo_root() / "Plugins/Resources/ProjectObject/Content"


@lru_cache(maxsize=1)
def _batch(root: Path):
    return scan(root)["files"]


def definitions(type_name: str, root: Path | None = None):
    return (row for row in _batch(root or repo_root()) if row["type"] == type_name)


def published_object_paths(type_name: str):
    return {f"{row['package']}.{row['id']}".casefold() for row in definitions(type_name)}


def discover_object_definitions():
    return {row["id"]: Path(row["path"]) for row in definitions("Object")}


def discover_dialogue_trees(root: Path | None = None):
    return {row["id"]: (Path(row["path"]), row["data"]["nodes"]) for row in definitions("Dialogue", root)}


def discover_audio_presets():
    return {row["id"]: Path(row["path"]) for row in definitions("Audio")}


def discover_loot_profiles():
    return {row["id"]: (Path(row["path"]), row["data"]) for row in definitions("LootProfileDefinition")}
