# Cooked daylight composition

World owns projection and composition of environmental time and lighting;
[ProjectTime](../../ProjectTime/README.md) owns the clock and optional controls,
and [ProjectLight](../../ProjectLight/README.md) owns lighting policy/application.

## Choosing where to store a presentation setting

- Use an existing Unreal console variable or scalability setting when it
  controls the exact renderer behavior required. Check the installed engine's
  distinction between renderer switches and properties on scene components.
- For a shared appearance that takes effect during play, keep one preset with
  the runtime owner. Apply it at the existing startup boundary to the native
  component supplied by World. The [ProjectLight gameplay haze](../../ProjectLight/docs/architecture/structure.md#composition-and-contracts)
  follows this path.
- Use the generated presentation profile when the map must persist the value
  or a generation step consumes it. Keep publication within the affected
  owners. Treat a full-profile hash as provenance for owners that consume none
  of the changed fields.

Before an Apply, name the saved packages and manifest scopes that need to
change. For a runtime-only edit, verify actual player startup and compare the
saved artifact and active manifest digests. Unexpected output churn requires
an ownership review before publication. See the
[shared haze incident](pitfalls.md#a-gameplay-haze-preset-can-republish-geometry-manifests).

## Generated context

The optional `environment_time` object in the
[runtime-profile schema](../Data/Schemas/project_world_runtime_profile.schema.json)
opts a generated map into environmental time and names its explicit native city
zone. Concrete profiles own that selection. Omitted or disabled time leaves a
static scene; a partial presentation call without a runtime profile preserves an
existing context rather than implicitly disabling it.

WorldEditor serializes one Time context and one Light component on the existing
generated, always-loaded GeoReferencing actor. It creates no second geographic
authority. The optional night fill is a component on the existing generated Sun
actor, whose rendering remains visible; the geographic AInfo is hidden in game.
Native actor/volume creation, stable identity, material bindings,
save/rollback and package manifests remain inside the World transaction.
ProjectLight receives existing native actors and validated settings; it needs
neither canonical Terrain nor UnrealEd.

Context identity/integrity validation checks the source-profile identity, explicit
zone, same-world references and generated lighting roles. Hash equality is not
cryptographic source authenticity. Source admission and package verification
remain the existing generation authority's responsibility.

Identical projection requires matching data and registered Time/Light components
and performs no writes. A valid replay re-registers existing components in place;
serialized equality alone cannot establish runtime readiness. A source-backed
replay repairs a corrupted context or binding through the same owner. Duplicate
contexts/roles refuse; an invalid input does not partially create context. Explicit opt-out
removes the owned context, controller, night fill and cosmetic sky components. The accompanying presentation application
restores declared static light settings; authored actors remain untouched.
The saved controller carries the realized lighting policy. Verify changes to
its source defaults or presentation profile through Apply, save/reload and a
no-write replay. Read the resulting settings in the cooked world.

Set `environment_time.cosmetic_stars` to `true` to opt an enabled map into
cosmetic stars. The field defaults to `false`. World saves a
hidden, non-colliding dome component on the existing visible Sun actor with an
absolute transform so Sun rotation does not turn the starfield. Its map-owned
references cook the native sphere and
[ProjectMaterial sky resources](../../../Resources/ProjectMaterial/Content/Effect/Sky/NOTICE).
Projection compares and repairs the existing component and supports withdrawing
the sky opt-in while keeping the clock. ProjectLight controls visibility.

## Runtime owner

At Game or PIE startup World supplies its single generated, always-loaded
HeightFog actor to [ProjectLight](../../ProjectLight/docs/architecture/structure.md#composition-and-contracts)
for the shared gameplay preset. This happens once, including when the map has
static daylight. Authored fog actors use their own settings. A preset edit
requires a new game session and has no generated-world publication step.

`ProjectWorldDaylightSubsystem` performs concrete composition at world BeginPlay.
It admits only standalone Game/PIE worlds, resolves the one serialized context
once, validates native generated roles, and binds that world's Time provider to
Light through Core's read-only time-view contract. Position and ENU basis come
from the cooked GeoReferencing actor. No Editor module, global registry,
cross-world fallback or second binding mechanism participates.

Default clock reads are available before demo permission is granted. The
single-player policy separately requires the loading service's confirmed
experience/arrived-world pair to belong to this exact world and the configured experience to permit
controls. World end-play and deinitialization stop the controller; Time clears
its own context/observers. A new world starts Live.

## Evidence

`Project.World.Realization.Presentation.DaylightLifecycle` uses a tiny scene with
no Terrain cells. It checks no-op, corruption repair, invalid-input refusal,
actual map save/unload/reload, serialized references, damaged component
registration, runtime provider binding, a native world tick after repair and
Game-world startup through the concrete composition subsystem. Editor persistence alone is not
runtime composition or cooked acceptance. Rendered player/UI, day/night motion
and event-aligned performance are separate acceptance checks.

`Project.World.Diagnostics.Presentation.DaylightPlayer` captures the actual Ready
player viewport. Its `-ProjectTimeProofStreet` option selects blocking road
support near the admitted preview spawn and requires a grounded Hero for every
capture. It exercises the real panel's scrub, speed and Reset handlers; pointer
gesture routing remains the separate `Project.Time.DemoUI.GestureRouting` test.
`-ProjectTimeProofVisualOnly` captures four paused times as scene views and one
separate UI view, then verifies Reset reaches Light without a cadence comparison.
Visual captures wait at least 75 seconds after each seek; resource readiness alone
does not establish settled lighting/adaptation history. This is a bounded wait
qualified against a reproduced time-jump artifact, not an automatic convergence
or night-visibility verdict. Review normal transitions separately. The cadence
and performance path retains its existing observation interval.
Allow 600 seconds in the outer runner for a full four/five-view visual proof;
the single scene/UI mode fits the narrower 300-second allowance.
UI capture targets the live panel's own Slate window; a global screenshot request
can select an Editor viewport after a scene capture. A control-pixel sanity check
rejects the known empty target but does not establish semantic UI acceptance.
`-ProjectTimeProofUiOnly` narrows this to one scene/UI pair for capture repair.
With `NightCompare` and `UiOnly`, `-ProjectTimeProofNightFloor=<EV>` selects one
bounded intermediate night-floor comparison while retaining the saved policy
outside the transient proof. Original controls may be reused only with matching
source identities, midnight time, player pose and lighting inputs; label retained
images separately from fresh ones and do not imply pixel-identical cloud animation.
The same single-view mode accepts `-ProjectTimeProofNightFillLux=<lux>` for an
isolated fill comparison at the Kazan pre-dawn or Manhattan midnight witness.
Hold exposure and camera fixed when comparing the result.
The optional `-ProjectTimeProofNightCompare` diagnostic uses matched midnight
baseline, fill-off and lower-exposure-floor views, a cloud-free view toward the
artistic night source, and solar-relative twilight. It restores transient settings
and reads the final player-view exposure configuration; this is not a GPU exposure
measurement or a new preset. These modes prove neither performance nor other
streets. Review original PNGs, retain their exact
pose/time and distinguish fresh PIE views from reused cooked evidence; a contact
sheet or successful test is not human visual acceptance.

`Project.World.Diagnostics.Presentation.DaylightHistory` is an opt-in early-window
diagnostic using the normal admitted Manhattan demo, actual clock and Hero. Pass
`-ProjectTimeHistoryArm=primary` for baseline/radiance-cache-off comparisons and
a short solar-relative 60x sunset; `scene` and `temporal` isolate Scene Lighting
Update Speed and temporal clearing only when the primary comparison warrants it.
The `runtime` arm keeps the existing binding for candidate seeks and tests the
actual ProjectLight recovery and its expiry. Controlled baselines rebind after
seeking to isolate native knobs from automatic runtime recovery. Final player-view
settings and camera positions are recorded; the runtime arm requires the faster
Scene budget at the early checkpoint and restored volume state at the late one.
It records normal 5/15/75-second views, separate native diffuse-indirect views,
actual UTC/rate, image dimensions and per-frame timings under
`-ProjectTimeProofRoot`. The controls are applied before each noon/night jump and
restored before teardown. It performs no generation or publication and requires
no untracked fixture path. Allow 660 seconds for the primary diagnostic.
The `exposure` arm replays the same November pre-dawn seek with the normal and
preview adaptation speeds. It records native exposure readback and matched
normal player views during recovery and after the temporary override expires.
The `recovery-budget` arm holds preview adaptation and Final Gather constant
while comparing Scene Lighting update speeds. Use the early matched images
and event-aligned GPU traces before selecting a recovery budget.
An externally mounted retained snapshot remains diagnostic, even if its runtime
context binds successfully; this does not authenticate current generated outputs.
Image brightness/spatial variation and Editor timings are diagnostic measurements,
not night-visibility, temporal-noise, full-cycle or release-performance acceptance.

`Project.World.Diagnostics.Presentation.CelestialAppearance` is an opt-in native
sky-art comparison using the same explicit city demo and an absolute scratch
output path in `-ProjectTimeProofRoot`.
It requires the installed Simulation template's sky material and star texture,
mounted read-only under a distinct diagnostic root. A transient copy retains both
atmospheric light disks; an unlit, non-colliding sky dome is toggled for matched
noon, solar-relative twilight and midnight views. Shader errors refuse capture.
The proof saves originals, actual time/camera metadata and native frame samples,
then removes the dome and restores the clock and quality settings. It saves no
assets, enables no plugin and changes no generated-world authority. This route
does not qualify cooked references, astronomical star/Moon accuracy or production
sky adoption; those require the normal owning resource and World lifecycle.

The Development-only Time runtime proof can capture the saved cosmetic sky from
the actual cooked player view with `-ProjectTimeRuntimeProofSkyView`.
Set `-ProjectTimeRuntimeProofRoot` to an absolute output path under the
checkout's `tmp/world/`. For a timed traversal, confirm the effective UTC and
rate in `tour-clock.txt` before using the result as a frozen or accelerated
control. Its refusal cases require an exact arrived generated map. The
normal-mode control temporarily denies the resolved experience's permission.
The absent, duplicate and corrupt context controls change the loaded components
before World BeginPlay. The missing-UI control requires a separate staged
payload with the Time UI definitions absent. The proof checks both the panel
and clock behaviour in each case. Restore the original staged payload before
comparing frozen, accelerated and Live traversal costs.

For night visibility, inspect the grounded player's actual viewport and effective
exposure. The performance tour captures its elevated context through the main
viewport after route sampling. Its blank-frame gate checks the elevated view.
To diagnose grounded visibility, hold the camera, clock and exposure policy
constant and compare Sky Light and night fill independently after lighting settles.

The Development-only grounded night proof takes an unused absolute output root
in `-ProjectWorldNightProofRoot`, an exact arrived package in
`-ProjectWorldNightProofMap`, a frozen UTC in `-ProjectWorldNightProofUtc`, and
`-ProjectWorldNightProofPose="X=... Y=... Z=..."` (road XY in Unreal centimeters,
camera yaw in degrees). Use the normal menu/load route and a demo-enabled cooked
map. The proof requires tagged road contact from the possessed Hero and captures
the 1440p High player viewport in baseline, Sky Light-off and night fill-off
order. Each image has its own view/exposure/light readback. The probe restores
light inputs and resets the clock before exit. Readback describes exposure
configuration and camera state. Review the images separately for readability.
For a camera-driven exposure comparison, pass
`-ProjectWorldNightProofCompareExposure` with the UTC and road pose for the
desired daylight phase. The Development-only probe holds the solar clock and
lets the seek recovery expire, then repeats the same street-to-sky-to-street
movement with both candidate Histogram speeds. It records final player-view
settings, eye-adaptation readback and matched viewport screenshots. The settled
street is the reference for measuring the return. Each run restores its
temporary volume changes.
For a retained elevated witness, add `-ProjectWorldNightProofTourCamera` with
its XYZ in centimeters. This runs only the elevated main-viewport comparison.
The proof retains the PNG and comparison report even if pixel validation fails.
For acceptance, the image must pass validation, both reports must be written, and
the process must exit successfully. A rejected image produces a nonzero exit and
a rejected overall receipt with the validation reason.
