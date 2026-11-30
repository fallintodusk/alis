# Offline World time, geographic daylight and demo controls

**Done for development and adopted in both cities.** ProjectTime owns the
world-local PC clock and optional demo controls. ProjectLight positions and
drives the native lighting components. ProjectWorld supplies the cooked
geographic context and binds the two on runtime readiness. The qualified
profiles were adopted in `a136cd256`, with the elevated diagnostic's pixel
verdict corrected in `9e9305e16`.

## Verification retained

- Both cities passed grounded midnight viewport checks, including separate
  Sky Light-off and night-fill-off controls. In both cities the night-fill-off
  frame bottom reached median luma zero. The accepted night policy was retained.
- Elevated SceneCapture images failed the pixel check while matched normal
  viewport captures passed. The tour captures its elevated context through the
  main viewport after timing. The elevated diagnostic regression separately
  proved blank-frame rejection and valid-frame acceptance.
- Six Development traversals passed with zero streaming failures and clean
  exits. Frozen / 60x / Live p95 was 14.41 / 13.50 / 13.87 ms in Kazan and
  12.70 / 16.09 / 12.15 ms in Manhattan. Installed release acceptance remains
  in the 3.0.0 release plan.
- Cooked permission and invalid-context controls passed, as did the separate
  missing-UI control with restoration of the original payload digest.
- The adoption audit passed across 15 scopes and 3,097 artifacts after the
  selected World transactions. Full World Check `check-20261121T214121Z`,
  restoring Matrix `run-20261121T220946Z` and Manhattan enrollment
  `enroll-20261121T230136Z` retain their individual input scopes.

The proof bundles are under `tmp/release/3.0.0/time-light/iteration-08/`,
`iteration-09/` and `adoption/` in the release checkout.

## Owners and history

- [Clock and demo controls](../../../Plugins/World/ProjectTime/docs/architecture/structure.md)
- [Native lighting](../../../Plugins/World/ProjectLight/docs/architecture/structure.md)
- [Daylight composition and evidence](../../../Plugins/World/ProjectWorld/docs/daylight_composition.md)

Weather and more detailed celestial art remain outside this implementation.
The full investigation, refusals and implementation history are in
`git show 9e9305e16a3651bf3874dcc177f178e18801a673:todo/00_current/20261118-1151_world_plan_time_service_daylight_controls.md`.
