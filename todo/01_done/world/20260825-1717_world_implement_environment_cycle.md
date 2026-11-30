# World exposure and player visibility

**Done for development.** P1 adopted bounded Histogram exposure through the
existing World presentation owner. The fixed EV12 baseline could leave
player-level shade too dark. Brighter fixed exposure and Histogram were compared
in matched views before choosing the bounded policy.

- Both city packaged Development probes passed at 1440p High over three runs
  per city, with zero streaming failures. Frame p95 was 14.997 ms in Kazan and
  12.995 ms in Manhattan. Protected World state was restored.
- Retained run and package identities are in
  `tmp/world/lighting_performance-r2/` in the release checkout. The effective
  camera and exposure settings are owned by the
  [render SOT](../../../docs/config/render/render.md).
- P2 general scalability tuning was deferred. Reopen a specific renderer
  owner only if a matched measurement isolates a quality or performance gap.
- P3 geographic daylight was delivered by ProjectTime and ProjectLight.
  [Daylight composition](../../../Plugins/World/ProjectWorld/docs/daylight_composition.md)
  owns its runtime and evidence boundaries. Shared installed-game performance
  and release acceptance are tracked in the 3.0.0 release plan.

The full P1-P3 plan, rejected alternatives and validation history are in
`git show 9e9305e16a3651bf3874dcc177f178e18801a673:todo/00_current/20260825-1717_world_implement_environment_cycle.md`.
