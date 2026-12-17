import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import schema_python
from ue_conf import UEConfError


class SchemaPythonTests(unittest.TestCase):
    def setUp(self):
        schema_python.resolve_python.cache_clear()
        self.addCleanup(schema_python.resolve_python.cache_clear)

    @unittest.skipUnless(sys.platform == "win32", "Epic's Windows interpreter selector")
    def test_engine_chooses_interpreter_directory(self):
        scratch = Path(__file__).resolve().parents[3] / "tmp/config/schema-python"
        scratch.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch, prefix="Engine & tools ") as folder:
            helper = Path(folder) / "Engine/Source/ThirdParty/Python3/PythonVersions.bat"
            helper.parent.mkdir(parents=True)
            helper.write_text('@echo off\nif not "%1"=="Win64" exit /b 1\n'
                              'set "PYTHON_EXE=%~dp0selected version\\python.exe"\n')
            self.assertEqual(schema_python.engine_python(folder), str(helper.parent / "selected version/python.exe"))
            helper.write_text("@exit /b 1\n")
            with self.assertRaises(subprocess.CalledProcessError):
                schema_python.engine_python(folder)

    @unittest.skipUnless(sys.platform == "win32", "Epic's Windows interpreter selector")
    @patch.object(schema_python, "engine_python", return_value="engine-python")
    @patch.object(schema_python, "resolve_conf", return_value=({"UE_PATH": "EngineFixture"}, None))
    @patch.object(schema_python.subprocess, "run")
    def test_incompatible_first_interpreter_falls_back(self, run, _config, engine):
        run.side_effect = [subprocess.CompletedProcess([], 1, "", "missing referencing"),
                           subprocess.CompletedProcess([], 0, sys.executable, "")]
        self.assertEqual(schema_python.resolve_python(), sys.executable)
        self.assertEqual(run.call_count, 2)
        engine.assert_called_once_with("EngineFixture")
        self.assertEqual(run.call_args.args[0][0], "engine-python")

    @patch.object(schema_python, "resolve_conf")
    @patch.object(schema_python.subprocess, "run")
    def test_capable_interpreter_needs_no_lookup(self, run, config):
        run.return_value = subprocess.CompletedProcess([], 0, sys.executable, "")
        self.assertEqual(schema_python.resolve_python(), sys.executable)
        config.assert_not_called()

    @patch.object(schema_python.subprocess, "run", side_effect=OSError("cannot launch interpreter"))
    def test_missing_environment_refuses_with_diagnostic(self, _run):
        with self.assertRaisesRegex(RuntimeError, "cannot launch interpreter"):
            schema_python.resolve_python()

    @patch.dict("os.environ", {"UE_PATH": ""})
    @patch.object(schema_python.shutil, "which", side_effect=["path-python", None, None])
    @patch.object(schema_python, "resolve_conf", side_effect=UEConfError("invalid engine config"))
    @patch.object(schema_python.subprocess, "run")
    def test_bad_engine_hint_allows_capable_path_interpreter(self, run, _config, _which):
        run.side_effect = [subprocess.CompletedProcess([], 1, "", "missing referencing"),
                           subprocess.CompletedProcess([], 0, sys.executable, "")]
        self.assertEqual(schema_python.resolve_python(), sys.executable)
        self.assertEqual(run.call_args.args[0][0], "path-python")

    @patch.object(schema_python, "resolve_conf", side_effect=PermissionError("engine config unreadable"))
    @patch.object(schema_python.subprocess, "run", side_effect=OSError("cannot launch interpreter"))
    def test_no_interpreter_reports_config_and_probe_failures(self, _run, _config):
        with self.assertRaises(RuntimeError) as failure:
            schema_python.resolve_python()
        self.assertIn("engine config unreadable", str(failure.exception))
        self.assertIn("cannot launch interpreter", str(failure.exception))
