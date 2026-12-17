# Run Scripts

Small runtime launch helpers for ALIS.

## Scripts

### `run_editor.bat`

Launches the Unreal Editor for the project. It resolves both the repository
root and the configured launcher engine; it has no machine-local project path.

Use when:
- you want a quick local editor start command
- you are validating that the project opens with the configured engine

For an existing territory, put its map package immediately after
`run_editor.bat`, before the engine flags. The wrapper forwards those arguments
unchanged.

Agents use the [shared offscreen editor](../../../docs/testing/automation.md#plan-the-editor-batch)
for automation. [MCP inspection and supervised control](../../../docs/ue_engine/mcp_editor_control.md#agent-owned-startup-and-recovery)
can use that same process.

## Notes

- Agents own routine editor startup. An absent editor is not an operator
  blocker by itself.
- Local engine paths can differ by machine and remain owned by the config SOT.
- Public mirror sanitization replaces maintainer-local paths with neutral placeholders.
- For build and packaging workflows, use the higher-level routes in:
  - [../../../docs/build/README.md](../../../docs/build/README.md)
  - [../package/README.md](../package/README.md)
