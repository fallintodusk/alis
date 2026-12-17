from __future__ import annotations

import json
import os
import re
from dataclasses import dataclass
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parents[4]


class WorldDataRootError(RuntimeError):
    pass


@dataclass(frozen=True)
class WorldDataRoots:
    plugin_name: str
    plugin_root: Path
    content_root: Path
    data_root: Path


def plugin_descriptor(repo_root: Path, plugin_name: str) -> Path:
    """Match FPluginManager discovery. A plugin's content is outside the search tree."""
    def unreadable(error: OSError) -> None:
        raise WorldDataRootError(f"Cannot inspect plugin directory: {error.filename}") from error

    descriptor = None
    for folder, children, files in os.walk(repo_root / "Plugins", onerror=unreadable):
        matches = [name for name in files if name.endswith(".uplugin")]
        if not matches:
            children[:] = [child for child in children if child.lower() != "content"]
            continue
        children.clear()
        if f"{plugin_name}.uplugin" in matches:
            if descriptor is not None or len(matches) != 1:
                raise WorldDataRootError(f"Ambiguous plugin descriptor: {plugin_name}")
            descriptor = Path(folder) / matches[0]
    if descriptor is None:
        raise WorldDataRootError(f"Missing plugin descriptor: {plugin_name}")
    return descriptor


def resolve_world_data_roots(plugin_name: str) -> WorldDataRoots:
    if re.fullmatch(r"Project[A-Za-z0-9]+", plugin_name) is None:
        raise WorldDataRootError("World-data owner is not a Project* plugin token")
    path = plugin_descriptor(REPO_ROOT, plugin_name)
    try:
        descriptor = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise WorldDataRootError("World-data plugin descriptor is unreadable") from error
    if descriptor.get("CanContainContent") is not True:
        raise WorldDataRootError("World-data owner must be content-capable")
    plugin_root = path.parent.resolve()
    content_root = plugin_root / "Content"
    return WorldDataRoots(
        plugin_name=plugin_name,
        plugin_root=plugin_root,
        content_root=content_root,
        data_root=plugin_root / "Data",
    )


def resolve_owned_data_path(data_root: Path, value: str) -> Path:
    supplied = Path(value)
    candidate = supplied if supplied.is_absolute() else REPO_ROOT / supplied
    resolved = candidate.resolve()
    if not resolved.is_relative_to(data_root.resolve()) or not resolved.is_file():
        raise WorldDataRootError("Profile path is not an existing file under the declared Data root")
    return resolved
