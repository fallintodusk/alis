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

1. [Plan the editor batch](../testing/automation.md#plan-the-editor-batch).
   Verify the [editor build](../build/workflow.md) first. Leave the operator's
   editor and its listener alone.
2. Run [`scripts/ue/test/unit/persistent_editor_start.ps1`](../../scripts/ue/test/unit/persistent_editor_start.ps1)
   with `-Mcp`. This starts or reuses the offscreen editor, enables Epic's
   listener on demand and verifies the configured loopback port, editor PID,
   project, engine build and toolsets. Repeat the command to verify reuse.
   A foreign listener blocks activation. Do not select a different port.
3. Wait for success. Serialize MCP calls with tests, compilation and generation
   in this editor. Check [session evidence](../testing/automation.md#evidence)
   if startup or verification fails.

Ordinary tests leave MCP auto-start disabled. Once enabled, the HTTP port
can stay reserved even after `ModelContextProtocol.StopServer` removes its
routes. To return the port to the operator, finish the batch, stop the owned
session and resume without `-Mcp`. Leave the session running otherwise.

For repeatable World Partition captures, cold-start the editor on the target
map. End PIE or SIE and verify that the play world has closed before exiting
the editor. A capture from a process that crashed is diagnostic evidence.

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
