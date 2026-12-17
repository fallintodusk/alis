"""Verify the configured Epic MCP endpoint against the selected ALIS editor."""

import argparse
import http.client
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from urllib.parse import urlsplit


def endpoint(config):
    servers = json.loads(config.read_text(encoding="utf-8-sig")).get("mcpServers")
    if not isinstance(servers, dict):
        raise ValueError(f"{config} must contain an mcpServers object")
    retired = sorted({"blueprint-mcp", "ue-mcp"}.intersection(servers))
    if retired:
        raise ValueError(f"{config} contains retired Unreal MCP routes: {', '.join(retired)}")
    server = servers.get("unreal-mcp", {})
    url = urlsplit(server.get("url", ""))
    if (server.get("type") != "http" or url.scheme != "http" or url.hostname != "127.0.0.1"
            or url.username is not None or url.password is not None or not url.port
            or url.path != "/mcp" or url.query or url.fragment):
        raise ValueError(f"{config} must configure unreal-mcp on a loopback HTTP /mcp endpoint")
    return url


class EditorSlowTask(RuntimeError):
    """Epic explicitly refused execution while the editor was busy."""


class Client:
    def __init__(self, url):
        self.url = url
        self.headers = {"Content-Type": "application/json", "Accept": "application/json, text/event-stream"}
        self.sequence = 0

    def request(self, method, params, *, notification=False):
        self.sequence += 1
        body = {"jsonrpc": "2.0", "method": method, "params": params}
        if not notification:
            body["id"] = self.sequence
        connection = http.client.HTTPConnection(self.url.hostname, self.url.port, timeout=60)
        try:
            connection.request("POST", self.url.path, json.dumps(body), self.headers)
            response = connection.getresponse()
            raw = response.read()
            if not 200 <= response.status < 300:
                raise ValueError(f"MCP {method} returned HTTP {response.status}")
            if method == "initialize":
                session = response.getheader("Mcp-Session-Id")
                if not session:
                    raise ValueError("MCP initialize returned no session ID")
                self.headers["Mcp-Session-Id"] = session
        finally:
            connection.close()
        if notification:
            return None
        reply = json.loads(raw)
        if (reply.get("jsonrpc") != "2.0" or reply.get("id") != self.sequence
                or "error" in reply or not isinstance(reply.get("result"), dict)):
            raise ValueError(f"Invalid MCP reply to {method}")
        return reply["result"]

    def initialize(self):
        version = "2025-11-25"
        result = self.request("initialize", {"protocolVersion": version, "capabilities": {},
                                            "clientInfo": {"name": "alis-engine-update", "version": "1"}})
        if result.get("protocolVersion") != version:
            raise ValueError("Unexpected MCP protocol version")
        self.headers["MCP-Protocol-Version"] = version
        self.request("notifications/initialized", {}, notification=True)
        return result["_meta"]["com.epicgames.unrealengine/instance"]

    def call(self, name, arguments):
        result = self.request("tools/call", {"name": name, "arguments": arguments})
        if result.get("isError"):
            reason = " ".join(item.get("text", "") for item in result.get("content", []))
            if reason.startswith("Not run: the Unreal Editor is running a slow task,"):
                raise EditorSlowTask(reason)
            raise ValueError(f"MCP tool {name} refused the call: {reason[:400]}")
        return result


def verify(client, project, launcher, expected_pid=None):
    info = client.initialize()
    engine = launcher / "Engine"
    build = json.loads((engine / "Build/Build.version").read_text(encoding="utf-8-sig"))
    version = ".".join(str(build[key]) for key in ("MajorVersion", "MinorVersion", "PatchVersion"))
    if (Path(info["projectFile"]).resolve() != project.resolve()
            or Path(info["engineDirectory"]).resolve() != engine.resolve()
            or info["engineVersion"].split("-", 1)[0] != version
            or info["engineChangelist"] != build["Changelist"]
            or type(info["processId"]) is not int or info["processId"] <= 0
            or (expected_pid is not None and info["processId"] != expected_pid)):
        raise ValueError("Native MCP answered from a different project, engine build or process")
    deadline = time.monotonic() + 180
    reported_busy = False
    while True:
        try:
            content = client.call("list_toolsets", {})["content"]
            break
        except EditorSlowTask:
            if time.monotonic() >= deadline:
                raise
            if not reported_busy:
                print("Unreal is busy. Waiting up to 180 seconds for native tool discovery.", flush=True)
                reported_busy = True
            time.sleep(3)
    rows = [line for item in content if item.get("type") == "text" for line in item["text"].splitlines()]
    if not any(row.startswith("- EditorToolset.ActorToolset:") for row in rows):
        raise ValueError("list_toolsets did not expose the native editor actor toolset")
    print(f"Native MCP verified {project.name} on {info['engineVersion']} (PID {info['processId']})")


def run(args):
    url = endpoint(args.config)
    if args.config_only:
        print(url.port)
        return
    try:
        verify(Client(url), args.project, args.launcher, args.expected_pid)
        return
    except ConnectionRefusedError:
        if not args.start_if_idle:
            raise

    editor = args.launcher / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
    logs = args.project.resolve().parent / "tmp/engine/native-mcp"
    logs.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=logs, prefix="editor-", suffix=".log", delete=False) as handle:
        log = Path(handle.name)
    print(f"Starting editor for the native MCP check. Log: {log}", flush=True)
    process = subprocess.Popen([str(editor), str(args.project.resolve()), "/Engine/Maps/Entry",
                                "-RenderOffscreen", "-nullrhi", "-unattended", "-nosplash", "-nosound",
                                "-NoLiveCoding", "-ModelContextProtocolStartServer",
                                f"-ModelContextProtocolPort={url.port}", f"-abslog={log}"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                               creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    try:
        deadline = time.monotonic() + 900
        # The HTTP listener can answer while editor startup still blocks tool execution.
        with log.open("rb") as stream:
            marker = b"LogInit: Display: Engine is initialized."
            tail = b""
            while process.poll() is None and time.monotonic() < deadline:
                data = tail + stream.read()
                if marker in data:
                    break
                tail = data[-len(marker):]
                time.sleep(2)
            else:
                raise RuntimeError(f"Owned editor did not finish initialization (exit {process.poll()}); see {log}")
        client = Client(url)
        verify(client, args.project, args.launcher, process.pid)
        client.call("call_tool", {"toolset_name": "EditorToolset.EditorAppToolset",
                                  "tool_name": "ExitEditor", "arguments": {}})
        if process.wait(timeout=120) != 0:
            raise RuntimeError("Owned editor returned an abnormal exit")
    finally:
        if process.poll() is None:
            process.terminate()
            process.wait(timeout=30)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("config", type=Path)
    parser.add_argument("project", type=Path)
    parser.add_argument("launcher", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--config-only", action="store_true", help="Print the validated loopback port")
    mode.add_argument("--start-if-idle", action="store_true")
    mode.add_argument("--expected-pid", type=int, help="Require this running editor process")
    try:
        run(parser.parse_args())
    except (OSError, ValueError, KeyError, RuntimeError, http.client.HTTPException, subprocess.TimeoutExpired) as exc:
        sys.exit(f"Native editor MCP check failed: {exc}")
