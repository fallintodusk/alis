"""Editable validation profiles isolated from concurrent plugin discovery."""
from contextlib import contextmanager
from pathlib import Path
import shutil
import tempfile
from unittest.mock import patch

from World.EndToEndValidation.app import contracts, roots
from World.EndToEndValidation.app.profile_inputs import profile_input_files


@contextmanager
def editable_profile(source: Path):
    repo = roots.REPO_ROOT
    scratch = repo / "tmp/world/validation_profiles"
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch) as directory:
        root = Path(directory)
        inputs = {path for path in profile_input_files(source, repo) if path.suffix == ".json"}
        for settings in contracts.read_json(source)["profiles"].values():
            inputs.add(roots.plugin_descriptor(repo, settings["world_data_plugin"]))
            compiler = repo / settings["compiler_profile_path"]
            inputs.add((compiler.parent / contracts.read_json(compiler)["$schema"]).resolve())
        for path in inputs:
            target = root / path.relative_to(repo)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, target)

        candidate = root / source.relative_to(repo)
        with patch.object(roots, "REPO_ROOT", root), patch.object(contracts, "REPO_ROOT", root):
            yield root, candidate, contracts.load_profile(candidate)
