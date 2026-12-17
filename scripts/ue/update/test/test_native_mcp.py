import json
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from probe_unreal_mcp import Client, endpoint, run, verify


class NativeMcpTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.project = self.root / "Game.uproject"
        self.project.touch()
        self.engine = self.root / "Engine"
        (self.engine / "Build").mkdir(parents=True)
        (self.engine / "Build/Build.version").write_text(json.dumps({
            "MajorVersion": 5, "MinorVersion": 9, "PatchVersion": 0, "Changelist": 127,
        }))
        self.instance = {"projectFile": str(self.project), "engineDirectory": str(self.engine),
                         "engineVersion": "5.9.0-127", "engineChangelist": 127, "processId": 99}
        self.client = Mock()
        self.client.initialize.return_value = self.instance
        self.client.call.return_value = {"content": [{"type": "text", "text": "- EditorToolset.ActorToolset: actor tools"}]}

    def test_discovers_tools_on_expected_instance(self):
        verify(self.client, self.project, self.root, 99)
        self.client.call.assert_called_once_with("list_toolsets", {})

    def test_persistent_session_requires_its_own_listener_and_never_launches_an_editor(self):
        config = self.root / "mcp.json"
        config.write_text('{"mcpServers":{"unreal-mcp":{"type":"http","url":"http://127.0.0.1:8000/mcp"}}}')
        args = SimpleNamespace(config=config, project=self.project, launcher=self.root, config_only=False,
                               start_if_idle=False, expected_pid=42)
        with patch("probe_unreal_mcp.Client", return_value=self.client), \
                patch("probe_unreal_mcp.subprocess.Popen") as launch:
            with self.assertRaisesRegex(ValueError, "different project, engine build or process"):
                run(args)
            self.client.call.assert_not_called()
            self.client.initialize.side_effect = ConnectionRefusedError()
            with self.assertRaises(ConnectionRefusedError):
                run(args)
            launch.assert_not_called()

    def test_wrong_instance_never_dispatches_tool(self):
        for field, value in (("engineDirectory", str(self.root)), ("projectFile", str(self.root / "Other.uproject")),
                             ("engineChangelist", 128), ("engineVersion", "5.8.0-127"), ("processId", 42)):
            with self.subTest(field=field):
                self.client.initialize.return_value = {**self.instance, field: value}
                with self.assertRaises(ValueError):
                    verify(self.client, self.project, self.root, 99)
                self.client.call.assert_not_called()

    def test_rejects_empty_tool_inventory(self):
        self.client.call.return_value = {"content": []}
        with self.assertRaises(ValueError):
            verify(self.client, self.project, self.root)

    def test_only_explicit_slow_task_refusal_retries_discovery(self):
        client = Client(None)
        busy = {"isError": True, "content": [{"text": "Not run: the Unreal Editor is running a slow task, which blocks editor tools."}]}
        modal = {"isError": True, "content": [{"text": "Not run: the Unreal Editor is showing a modal dialog."}]}
        with patch.object(client, "initialize", return_value=self.instance), \
                patch.object(client, "request", side_effect=[busy, self.client.call.return_value, modal]), \
                patch("probe_unreal_mcp.time.sleep") as wait:
            verify(client, self.project, self.root)
            with self.assertRaisesRegex(ValueError, "modal dialog"):
                verify(client, self.project, self.root)
            wait.assert_called_once()

    def test_owned_editor_finishes_startup_before_discovery(self):
        config = self.root / "mcp.json"
        config.write_text('{"mcpServers":{"unreal-mcp":{"type":"http","url":"http://127.0.0.1:8000/mcp"}}}')
        args = SimpleNamespace(config=config, project=self.project, launcher=self.root, config_only=False,
                               start_if_idle=True, expected_pid=None)
        child = Mock(pid=99)
        child.poll.side_effect = [None, None, 0]
        child.wait.return_value = 0
        log_paths = []

        def launch(argv, **kwargs):
            log_paths.append(Path(next(arg.removeprefix("-abslog=") for arg in argv if arg.startswith("-abslog="))))
            return child

        def finish_startup(_seconds):
            self.client.call.assert_not_called()
            log_paths[0].write_bytes(b"LogInit: Display: Engine is initialized.")

        self.client.initialize.side_effect = [ConnectionRefusedError(), self.instance]
        with patch("probe_unreal_mcp.Client", return_value=self.client), \
                patch("probe_unreal_mcp.subprocess.Popen", side_effect=launch), \
                patch("probe_unreal_mcp.time.sleep", side_effect=finish_startup):
            run(args)
        self.assertEqual(self.client.call.call_args_list[0].args, ("list_toolsets", {}))
        child.terminate.assert_not_called()

    def test_rejects_each_retired_route_and_accepts_unrelated_servers(self):
        config = self.root / "mcp.json"
        servers = {"unreal-mcp": {"type": "http", "url": "http://127.0.0.1:8000/mcp"},
                   "docs": {"command": "docs-server"}}
        config.write_text(json.dumps({"mcpServers": servers}))
        self.assertEqual(endpoint(config).port, 8000)
        for name in ("blueprint-mcp", "ue-mcp"):
            with self.subTest(name=name):
                config.write_text(json.dumps({"mcpServers": {**servers, name: {"command": "node"}}}))
                with self.assertRaisesRegex(ValueError, name):
                    endpoint(config)

    def test_rejects_nonlocal_or_stdio_configuration_before_connecting(self):
        path = self.root / "mcp.json"
        for server in ({"type": "http", "url": "http://192.0.2.3:8000/mcp"},
                       {"type": "stdio", "command": "node"}, {"type": "http", "url": "http://user@127.0.0.1:8000/mcp"}):
            path.write_text(json.dumps({"mcpServers": {"unreal-mcp": server}}))
            with self.assertRaises(ValueError):
                endpoint(path)
