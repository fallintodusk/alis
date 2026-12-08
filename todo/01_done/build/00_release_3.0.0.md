# ALIS 3.0.0 release

**Status: Complete.**

The operator confirmed the release was complete on 2026-12-07. The
checklists below retain the last recorded candidate review state.
Performance review is part of the installed walkthrough. See
[retained controls](#first-r5-rejection-and-retained-controls) for measured results.

## Accepted development scope

- Manhattan's qualified Ground, Pier25 shoreline and landing, and Kazan's
  retained Water pass their development scope. The Manhattan fountain is
  approximate prototype object context.
- Keep the adopted Terrain, asphalt, concrete and Water material treatment and
  bounded Histogram exposure. Reopen a feature only for a demonstrated defect.
- Both cities use the qualified world-local PC clock and geographic daylight.
  The approved demo experience permits manual Time controls.
- Keep the approved shared distance haze. Both cities passed player-view
  readback in PIE. Flight streaming can still produce visible distant arrival.
- Outdoor ambience and visual bird passages are adopted in both demos.
  The [completed polish record](../world/20261124-1151_world_polish_release_presentation.md)
  records their development evidence.
- City17 retains its accepted legacy scope, including the SM5 material
  fallback on affected Landscape components.
- The release targets Windows. Linux remains parked.

## Candidate review

- [X] Package the Windows Shipping candidate. Build `9d76995268` is in
  `Saved/PackageRelease/KazanPlayableTour/Candidate/Windows/`.
- [ ] Verify install and reinstall and exercise both city menu/load routes.
  Reuse accepted receipts where their candidate identity and scope match.
- [ ] Review source and payload identities, dependency and rights reports, and
  size against 2.0.0, including Manhattan chunk 11 and per-owner IoStore
  deltas. Record the measured size and rationale.
- [ ] Obtain independent review of the exact candidate and record the operator's
  [installed walkthrough](#installed-walkthrough) and final decision.

### Installed walkthrough

- [ ] Check frame pacing on the packaged build in both cities, including Kazan
  flight. Record any repeatable slowdown with the build, route and settings.
  Follow [release performance triage](../../../scripts/ue/package/README.md#triage-a-packaged-performance-miss)
  for a concrete repro.
- [ ] In both cities, verify F6 layout and HUD fit, solar reference,
  city-local clock, scrub/pause, Sync with PC clock and 4,320x full-day
  preview after closing the panel. Recheck the original sky-to-shaded-street
  view and the Manhattan 05:37 seek recovery at seven seconds. Capture the
  exact motion and metered exposure if the brightness swing returns.
- [ ] Check Kazan in flight at 05:56 local, and walk both cities at midnight.
  Confirm street readability and the selected night fill. Use the actual
  player viewport for visual judgment.
- [ ] Walk and fly in both cities. Verify normal surface rendering, nearby
  collision and terrain streaming, including Pier 25 support. Listen for
  wind and calls. Watch repeated bird passages from street level and flight,
  then return to the menu and re-enter to check both effects' lifecycles.
- [ ] Replay the Manhattan opposite-shore arrival at 2026-03-21 16:00 UTC.
  From `X=20.85 Y=9.72 Z=53191.26` UE cm, yaw 25 and pitch -25 degrees,
  fly horizontally along that yaw at 250 m/s. Watch the shore between
  `X=64000 Y=30000` and `X=112000 Y=52300` for LHGrid cell
  `CEV1AZ29N4ZODXTKTS02B2MLZ`. At `X=243030 Y=113327 Z=53191`,
  look back at yaw -155 and pitch -25 degrees. Verify normal and boosted
  travel, return visibility and nearby collision. Use the current
  [World Partition verification route](../../../Plugins/World/ProjectWorld/docs/world_partition.md#editor-workflow-and-verification).

Exposure controls and receipts are under `tmp/world/time_light_review_20261124/`,
`tmp/world/night_visibility/` and `tmp/world/preview_exposure/combined/`.
The speed-down 4 comparison increased Manhattan's dusk and midnight excursions.
The selected combined seek recovery kept the road visible at seven seconds.

### First R5 rejection and retained controls

The first frozen run passed three Kazan gameplay routes with zero streaming
failures. Pooled frame p95 was **25.23 ms** against **16.781 ms** (16.67 ms
nominal). Manhattan, Shipping and public assembly did not run. Later
Development rehearsals also missed Kazan, at **21.936 / 16.670 ms**
(`d9e80e740fb02a99f1e116ccd75806f618ae80a0`) and **30.039 / 18.337 ms**
(`4007e43c4b0fa84169f5268241442af471ca5e31`). Their receipts and retained
playtest are under `tmp/release/commit-check/v3.0.0/`. Both predate the final
shared haze preset.

Evidence paths are relative to the frozen release checkout. The rejected
aggregate is `Saved/Validation/WorldRealization/playable-tour/4dcb8ce111414ae693b9732c2e5fbf8c/development/performance-aggregate.json`.
The rejected log, payload and SHA-256, comparison receipts and host samples are
under `tmp/release/r5/9e9305e16a3651bf3874dcc177f178e18801a673/`.

| Kazan comparison | Frame p95 |
|---|---:|
| Same payload, Live | 23.73 ms |
| Same payload, confirmed frozen daylight | 25.40 ms |
| Same payload, confirmed frozen midnight | 20.63 ms |
| Previous qualified payload, matched midnight on busy host | 20.31 ms |

Both frozen controls missed. The earlier payload also slowed on this host.
These runs leave the cause unresolved. The historical unsigned R5 at
`a4167f43b91403d69da0ad011aa85d319c1453e6` had an explicit INCONCLUSIVE
decision and is historical evidence only.

The [closed performance investigation](../world/20261129-2158_world_investigate_release_performance.md#outcome-and-reopening)
records the passing Manhattan replay and the Kazan miss. The installed
walkthrough was the route for the outstanding playability review.

## Release notes and footage

- [x] Update the [3.0.0 release notes source](../../../scripts/ue/package/release_notes/3.0.0.json).
  Use the signed `github/README.txt` for the GitHub body. Use a short, player-facing
  website announcement with the matching release link, following
  [2.0.0](https://fall.is/news/n000004-alis-2-0-0-world-reborn/). Both cities,
  geographic world generation and basic material recipes already shipped in
  2.0.0. The two city profiles moved from Landscape to Mesh Terrain. Check
  the surface wording against the [runtime texture owner](../../../Plugins/Resources/ProjectTexture/README.md)
  and [Editor material compiler](../../../Plugins/Resources/ProjectMaterial/README.md).
  The [procedural ambience recipe](../../../Plugins/Resources/ProjectAudio/docs/audio_assets.md#procedural-ambience)
  supports the outdoor audio highlights.
- [ ] Cross-check the final guide, archive list, public source revision, tag and
  trust links against the signed inventory.
- [ ] Approve launch screenshots from the same candidate. Associate each image
  with its city, actual local time, capture route and source/package identity.
  Select a Manhattan daylight view, a Kazan sunrise or twilight view, and one
  player-view F6 screenshot. Use the matched day/night frames for review.
- **Optional footage.** Scout the shots below with stills. Approve framing,
  then collect editable raw takes with 2-3 seconds of handles on each end.
  Check beginning, middle and end, preserve identity and settings, and keep
  original clips and receipts.
  Follow [raw capture](../../../docs/cinematics/raw_capture.md) for camera moves
  and [ProjectCinematic](../../../Plugins/Editor/ProjectCinematic/README.md) for
  release-bound MRQ masters. Record controls and walking in the installed game.
- A later video post can show both cities across one day and link back to
  the same release. Verified launch screenshots and operator approval are
  sufficient for the launch media.

| Viewer question | Editable take | Visible evidence |
| --- | --- | --- |
| Does the Sun follow this place and time? | Manhattan runtime, fixed camera. Show the F6 controls, then record a 20-second accelerated preview cycle with handles. | Same skyline and moving shadows, city-local clock, visible speed control. Record the Sync action separately. |
| Can I walk from the city to the water? | Manhattan runtime, 15-20 s along the Pier 25 landing, ending with an oblique river view. | Foot contact, asphalt at walking distance, continuous shore connection and water. |
| What does the other city look like in motion? | Kazan, 20-30 s diagonal rise over the river at twilight, with near buildings and the far bank in view. | Relief, shoreline and haze depth. Use a candidate-bound cinematic take for scale or a player flight capture for the flight experience. |

## Publication

- [ ] After candidate review, obtain explicit authorization for the exact
  mirror/tag, signing, upload, publication and promotion operations. The
  [release transaction](../../../scripts/ue/package/README.md#release-transaction)
  owns artifact and acceptance validation.
- [ ] Verify the published artifacts and identities before closing the release.
  itch.io remains a separate decision.

## Owners and history

- [Terrain and Water](../world/20261008-1543_world_investigate_road_water_alignment.md)
- [Surface materials](../world/20261008-1543_world_improve_surface_materials.md)
  and [asphalt close-up](../world/20261117-1046_world_fix_close_surface_repetition.md)
- [Exposure closure](../world/20260825-1717_world_implement_environment_cycle.md)
  and [Time and Light closure](../world/20261118-1151_world_plan_time_service_daylight_controls.md)
- [Release coordinator and failure triage](../../../scripts/ue/package/README.md#release-transaction)
- [World test depth and evidence reuse](../../../docs/testing/world_pipeline_layers.md)
- [World realization and selected-input verification](../../../scripts/ue/world/README.md#canonical-realization-contract)
- [Packaged gameplay acceptance](../../../scripts/ue/world/README.md#packaged-kazan-playable-tour-acceptance)
- [Daylight evidence](../../../Plugins/World/ProjectWorld/docs/daylight_composition.md#evidence)
- [Player exposure policy](../../../docs/config/render/render.md#current-configuration)
- [Package and installation](../../../docs/build/packaging_guide.md)
- [Release compliance](../../../docs/legal/release_compliance.md)

The full pre-cleanup decision and review record is in
`git show 9e9305e16a3651bf3874dcc177f178e18801a673:todo/00_current/00_release_3.0.0.md`.
