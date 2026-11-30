# Polish the ALIS 3.0.0 player view

**Status: DONE for development.** The selected polish is integrated. The
release checklist owns installed walkthrough, public payload, and performance
acceptance for the frozen candidate.

## Outcomes

| Area | Development disposition | Durable owner |
| --- | --- | --- |
| Haze and clouds | Adopt shared distance haze in both cities. Retain native cloud drift. Remove the hard fog cutoff that split clouds. | [Daylight composition](../../../Plugins/World/ProjectWorld/docs/daylight_composition.md#choosing-where-to-store-a-presentation-setting), [cloud cutoff pitfall](../../../Plugins/World/ProjectWorld/docs/pitfalls.md#a-height-fog-cutoff-can-split-a-volumetric-cloud-into-gray-patches) |
| Streaming appearance | Accept some visible arrival in the distance. Keep nearby visibility and native collision. Retain the standard source range. | [World Partition verification](../../../Plugins/World/ProjectWorld/docs/world_partition.md#editor-workflow-and-verification) |
| F6 and surfaces | Adopt the compact Time panel styling and faster shared river ripples. The native water render fixture passed after regenerating the river instance. | [ProjectTime](../../../Plugins/World/ProjectTime/README.md), [RiverCalm authoring](../../../Plugins/Resources/ProjectMaterial/docs/material_generation.md#native-river-sample) |
| Outdoor ambience | Adopt the approved louder synthesized wind and calls in both demos. The shared authored level is selected through Actor Placement. | [ProjectAudio](../../../Plugins/Resources/ProjectAudio/docs/audio_assets.md#procedural-ambience), [ProjectSoundSystem](../../../Plugins/Systems/ProjectSoundSystem/README.md#procedural-ambience), [Actor Placement](../../../scripts/ue/world/README.md#actor-placement) |
| Visual birds | Adopt staggered near and distant passages. The shared level selects a ProjectVFX asset and ProjectVFXSystem actor. | [ProjectVFX](../../../Plugins/Resources/ProjectVFX/README.md), [ProjectVFXSystem](../../../Plugins/Systems/ProjectVFXSystem/README.md) |

## Evidence and rejected alternatives

- **Distance haze.** Both cities read back the selected preset on fresh PIE
  startup. Moving the fog cutoff from 20 to 25 km moved the cloud seam on
  the same cloud. Removing it cleared the hard edge at three night flight
  angles in both cities. Review frames are under
  `tmp/world/presentation/cloud-artifact/night-isolation/`.
- **Flight coverage.** The 1,536 to 2,048 m trial made the Manhattan witness
  arrive in 1.12 s instead of 3.14 s at 250 m/s. GPU p95 rose from 12.28
  to 12.98 ms and peak activated cells from 50 to 65. At a grounded view
  the wider range raised activated cells from 44 to 62 and private bytes
  by about 35 MiB with no meaningful visual gain. The pre-placed Local Fog
  Volume left the buildings prominent at activation, so the timed fade
  implementation stopped at feasibility. The release walkthrough keeps
  the precise witness. Review evidence is under
  `tmp/release/3.0.0/world-polish/`.
- **Natural motion.** The selected cloud and Hornbeam materials already
  animate. Aerial perspective and earlier fog-density comparisons showed
  little visual gain. The checked greenery view did not warrant a density
  change. The [vegetation backlog](../../02_backlog/world/20260825-1717_world_improve_vegetation_presentation.md)
  owns future vegetation work.
- **Ambience.** Packaged Development started one source in each city and
  zero in the idle menu. Retained PIE travel verified playback over 3.5 km
  and teardown on menu return. Matched native captures measured mixer
  render p95 of 0.59 and 0.63 ms per game frame. The sampled auditions are
  acoustic references. The shipped recipe uses native synthesis. Evidence
  is under `tmp/release/3.0.0/world-polish/ambience-integration/`.
- **Birds.** The direct-mesh and cube controls isolated the tested CPU
  render failure to the fast mesh build. The earlier stateless failure
  remains undiagnosed. The migrated lifecycle passed in both saved cities
  through the menu, including repeat passes and visible distant birds at
  120 m/s. A second recipe launched four particles through the same actor.
  The World audit matched 3,101 artifacts and 17 active scopes. The saved
  review images are under `tmp/vfx/ambient-migration/review/`.
- **VFX generation authority.** The production multi-recipe test verified
  one-package regeneration, zero-write replay, retirement refusal with
  the accepted files intact, and rejection of a count that rounded to an
  integer as a float. Payload composition refused stale compiler source.
  The regenerated Kazan PIE run passed. The focused VFX dependency audit
  accepted the generated asset and authored level. The full unprojected
  checkout reported 46 unrelated dependency findings. Evidence is under
  `tmp/vfx/authority-review/`.

## History

The full decision register, experiments, and evidence references are preserved
at commit `0396a789a24d5e848fe5c4ef61a79d49b1213280`.

```powershell
git show 0396a789a24d5e848fe5c4ef61a79d49b1213280:todo/00_current/20261124-1151_world_polish_release_presentation.md
```
