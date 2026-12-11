import subprocess
import sys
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

    @patch.object(schema_python, "resolve_conf", return_value=({"UE_PATH": "EngineFixture"}, None))
    @patch.object(schema_python.subprocess, "run")
    def test_incompatible_first_interpreter_falls_back(self, run, _config):
        run.side_effect = [subprocess.CompletedProcess([], 1, "", "missing referencing"),
                           subprocess.CompletedProcess([], 0, sys.executable, "")]
        self.assertEqual(schema_python.resolve_python(), sys.executable)
        self.assertEqual(run.call_count, 2)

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
