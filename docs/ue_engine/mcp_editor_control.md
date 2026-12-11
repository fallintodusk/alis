# Unreal Editor MCP Control

Stable policy for agent control and inspection of a live Unreal Editor. MCP is
an optional development accelerator; deterministic scripts, tests, and
machine-readable receipts remain the acceptance authority.

## Tool Routing

The Editor enables Epic's Model Context Protocol and AllToolsets plugins. Connect
the agent to the loopback HTTP endpoint named `unreal-mcp`. Use `list_toolsets`,
`describe_toolsets` and `describe_tools` to discover installed operations.
Dispatch one at a time with `call_tool`. The native Python scripting toolset
also exposes editor APIs. [Epic's Unreal MCP guide](https://dev.epicgames.com/documentation/unreal-engine/unreal-mcp-in-unreal-editor)

Tool availability never changes ownership. Generated ProjectWorld content is
changed through its supported realization wrapper, not repaired manually over
MCP. An exploratory editor change must be encoded in its owning profile or
generator and reproduced through the normal command before acceptance.

## Security and Concurrency

- Official Unreal MCP is loopback-only and Editor-only. Never expose it over
  LAN, VPN, a reverse proxy, a tunnel, or a public interface.
- Never overlap official MCP calls. They execute serially on Unreal's game
  thread.
- Serialize editor mutations across all agents.
- Run read-only inspection after active editor mutations finish.
- Keep Semantic Search AI mode and indexing inactive until its provider, cost,
  asset-data transfer, and clear-text per-user credential storage are approved.

## Connection Proof

Initialize the configured endpoint with a fresh client. Compare the returned
project file, engine directory and build identity with the intended editor,
then call `list_toolsets`. The engine updater exercises this contract through
the [native probe](../../scripts/ue/update/probe_unreal_mcp.py).
Clients that attach at startup can require a reload after the editor begins
listening. A probe using NullRHI proves editor connectivity. Rendering checks
require an editor with rendering enabled.

The configuration template is owned by
[`scripts/config/mcp.json.example`](../../scripts/config/mcp.json.example).
Official plugin activation and its Editor-only target are owned by
[`Alis.uproject`](../../Alis.uproject). Do not copy machine-local roots or
credentials into tracked files or duplicate activation state in another doc.

## Agent-owned startup and recovery

An agent that needs a live editor owns routine startup. Do not stop and ask the
operator merely because `UnrealEditor.exe` or an MCP listener is absent.

1. Check for an existing `UnrealEditor` process. Never terminate an existing
   interactive editor just to obtain a fresh connection.
2. If none exists, launch the project in the background through
   [`run_editor.bat`](../../scripts/ue/run/run_editor.bat). That script resolves
   the project root and launcher engine from repository-owned paths.
   Use the offscreen agent invocation in the
   [run instructions](../../scripts/ue/run/README.md), which retains rendering
   without activating an editor window. Hiding the launcher shell alone does
   not prevent the editor's own window from gaining focus.
3. Wait for `LogInit: Display: Engine is initialized` and the required
   loopback listener. Pass `-ModelContextProtocolStartServer` at launch, or use
   `ModelContextProtocol.StartServer` in the open editor. Check the identity
   returned by the server before dispatching tools.
4. Retry the connection proof, then perform editor calls sequentially.
5. If startup fails because editor binaries are stale, use the project build
   route in [`workflow.md`](../build/workflow.md), relaunch, and inspect
   `Saved/Logs/Alis.log`. Escalate only an actual build/startup failure or an
   operation that requires human interaction.

### UE 5.8.1 map-switch and shutdown boundaries

- Do not live-switch from an SM5 preview world to the generated Kazan SM6 map
  with `MAP LOAD ... FEATURELEVEL=...`. UE 5.8.1 can finish World Partition
  initialization and then assert in `GetGlobalShaderMap` while releasing the
  prior render scene. Start a cold editor process with the target map package
  on its command line instead. A successful cold start is the required control
  before attributing the live-switch failure to project content.
- A live editor that has used Sequencer/Details integration can crash during
  `QUIT_EDITOR` after world and MCP teardown are already complete. The observed
  UE 5.8.1 stack enters `UBrowseToAssetOverrideSubsystem` from a Details refresh
  while `FLevelEditorSequencerIntegration` is releasing resources. Preserve the
  crash context and verify terminal receipts/logs; do not treat this engine
  shutdown stack as generated-world corruption or add a World-code workaround.
- End active PIE/SIE and confirm that the play world is gone before issuing a
  command that exits the Editor. Exiting during a play session can write all
  captures and then fail in `UExternalDataLayerEngineSubsystem::Get` during
  `UEditorEngine::TeardownPlaySession`. Preserve the images as diagnostics;
  file authentication does not turn an abnormal native exit into PASS.
- The unattended visual-evidence wrapper remains the preferred no-window route
  when fixed scene-capture vantages are sufficient. A green capture receipt
  authenticates files, dimensions, hashes, and frame freshness only. The agent
  must still inspect the images and reject a set that does not frame its stated
  subject.

## Evidence Boundary

### Player-view dimensions

Embedded PIE can retain the editor panel's render-target size after `r.SetRes`
changes system-resolution metadata. World Editor builds with development tests
expose
`project.world.test.ensure_player_viewport`, which calls the existing
[uncooked-session viewport helper](../../Plugins/World/ProjectWorld/Source/ProjectWorldEditor/Private/Tests/ProjectWorldUncookedSessionTest.cpp)
to fix the active PIE render target at 2560x1440. It refuses without an active
PIE game viewport and changes no saved world or renderer-quality policy.
Confirm the PlayerController viewport readback and the resulting PNG dimensions;
neither a configured resolution nor command-dispatch success proves the size.
Record screen percentage and dynamic-resolution settings separately.

MCP may provide live evidence for:

- the loaded world and actor/component state;
- `Map Check` and exact automation-test dispatch;
- coordinate and GeoReferencing probes;
- fixed-view screenshots and visual inspection.

An MCP command returning `queued` or `success` proves dispatch only. Confirm
the terminal test result or `Map Check` counts in the editor log. Screenshots
and live queries support review but do not replace accepted receipts.

Keep transient screenshots and MCP output under ignored `tmp/` evidence
roots. Feature-specific verification owns the exact map, profile, probes, and
acceptance comparisons.
