# Raw shot capture

Renders one authored shot over an ALIS world into a raw clip for a human to cut.

Not the release route: it binds to no Candidate and touches nothing under
`Saved/CinematicRelease`, `Saved/PackageRelease` or `Saved/Validation`. Release
masters stay with [ProjectCinematic](../../Plugins/Editor/ProjectCinematic/README.md).

```powershell
.\scripts\ue\cinematic\run_shot_capture.ps1 -PlanPath tmp\cinematic\shots\<world>\<id>.json
.\scripts\ue\cinematic\run_shot_capture.ps1 -PlanPath <plan> -Preview   # composition only
```

`-Preview` renders the same camera at 480x270 with one temporal sample and promotes
to `Saved/CinematicRaw/<id>_preview/`, so a composition check can never be mistaken
for the real take. That resolution is deliberately low: a preview answers whether the
framing and the motion are right, and a void wall, a tile edge or a badly placed
subject are all obvious at a quarter of the linear resolution. Streaming and camera
path are untouched, so what a preview shows still holds at production. Roughly a
third of the time and a twentieth of the disk of a real take, with editor start-up
now the floor rather than the render. Use it for every framing change.

The wrapper cold-starts an isolated editor on the plan's map, renders through the
selected MRQ preset, checks decoded frame count, resolution and frame rate with
`ffprobe`, and promotes to `Saved/CinematicRaw/<id>/` with the clip, plan,
authenticated receipt, editor log, and first/middle/last frames. The receipt
binds the map, sequence, camera binding, preset, engine/scalability state, and
the plan, editor log, master and verification-frame hashes.
Promotion happens only after that bundle is complete. On failure, the owner stops
its editor and deletes large render scratch while retaining small diagnostics under
`tmp/cinematic/shot_capture/<run-id>/`. `Saved/` is untracked.

Why a shot looks the way it does is owned by
[visual_language.md](visual_language.md). How it is framed and moved in numbers -
speed, pitch floors, diagonal travel, water, what a corridor must clear - is owned by
the shot board:
[`scripts/ue/cinematic/shots/README.md`](../../scripts/ue/cinematic/shots/README.md).
Every rule there was paid for by a rejected take.

## Master retention

Keep masters through final-footage approval. The operator decides whether to
retain them for future edits or explicitly apply working-data cleanup after
approval. Copy the accepted compact library to `Saved/CinematicRaw/Final/` and
bind its files in the manifest before cleanup. Run
`cleanup_workspace.ps1 -RawShotWorkingData` without `-Apply` to review the full
target list. The accepted manifest authenticates `Final/`. Applying cleanup
removes the listed per-shot bundles outside `Final/` and `tmp/cinematic/` data,
including any other takes still present there.

## Packaged-game footage

Use the installed game viewport for claims about player movement and F6. The
[packaged fixed-view route](../../scripts/ue/world/README.md#packaged-fixed-view-evidence)
scouts the cooked scene offscreen and reports the actual pose. Verify ground
support and clearance before using a pose as a walking start. An MRQ camera can
reproduce that framing for an authored take. Its receipt establishes the Editor
render and camera. Verify runtime time control in the cooked viewport.

UE's `-RenderOffScreen` keeps the packaged viewport rendering without taking
desktop focus. Native `-DUMPMOVIE` can write its world frames to the isolated
`-UserDir` for diagnostic capture. It writes PNGs synchronously, omits Slate UI,
and can replace the filenames of other pending screenshots. Run it separately
from UI or named screenshot proofs. Measure source cadence independently of
the export frame rate and report any retiming in the take manifest. Use the
[cooked clock probe](../../Plugins/World/ProjectTime/docs/testing.md) for
Development-build clock readback. The 4,320x preview clock advances a full day
in 20 seconds of wall time, so a capture stall can skip visible lighting states.

## Shot plan

Schema: [`shot-plan.schema.json`](../../scripts/ue/cinematic/schemas/shot-plan.schema.json).
It holds what reproduces the shot: `id`, `map`, `duration`, `fps`, `fov`, and
two or more pose keys, plus optional `interpolation`, `resolution`, `preset` and
`timeout_seconds`.

Use `daylight` to set the world clock for a take and `include_ui` to control the
native widget pass. See [Authored daylight](#authored-daylight).

The wrapper uses the host Python and the project tooling's `jsonschema` package
to validate against this schema before opening Unreal. Both modes execute a
frozen byte copy and bind its SHA-256 to the receipt. Preview preset, resolution
and sample-count overrides are applied to the MRQ job.

Plans live in `tmp/cinematic/shots/<world>/<id>.json` and are not committed: they are
transient work for one piece of footage. The durable parts are this contract, the
route, and the shot board's rules - together enough to regenerate any plan. Why a
shot exists belongs in the shot board, not in engine schema.

`fov` is horizontal degrees; the focal length is solved from the camera's real
sensor width so the render matches the scouting still, which is captured by FOV.

The generated LevelSequence is compiled output under `Content/Cinematics/Generated/`,
gitignored and rebuilt from the plan every run - the same relationship the MRQ preset
recipes have with their assets.

## Two things that have actually bitten

**The editor renders the wrong world.** When the requested map fails to load the
editor falls back to its startup map and produces a complete, well-formed capture of
somewhere else - it has produced one of `/City17/Maps/City17_Persistent_WP` here. The
driver compares the loaded world to the request before authoring, and the wrapper
compares the receipt to the plan. Keep both.

**The render only has a small part of the world loaded around the camera.** The
cinematic GameMode updates its one World Partition streaming source from the active
view target every 0.1 seconds. During Sequencer playback that source follows the
CineCamera with a 3 km offline-capture radius:

```text
WP streaming source OK | radius=300000cm
```

The registration log records the initial source center; it does not prove that the
source stays there. A wide aerial camera can still see beyond the moving 3 km sphere,
where unloaded ground renders as a hard edge or exposes the plane beneath it. Two
routes out of this do **not** enlarge this explicit source shape, so do not spend time
on them again:

- Editing the cinematic GameMode's class default from the driver. The spawned
  instance keeps the configured radius.
- A `streaming_radius_m` plan field expanding into World Partition console commands.
  The commands demonstrably executed - all nine appeared in the log - but they widen
  the *grid* loading range, and this source sets `bUseGridLoadingRange = false`, so it
  ignores them. The measured footprint was identical with and without them. The field
  and its commands have been **removed**; do not reintroduce them. Warm-up ticks are
  now applied unconditionally, which is the part that did matter.

The rule is therefore local to every pose: frame the visible ground inside the
camera-following envelope. The 3 km radius supports city-scale skyline shots without
changing gameplay streaming. The `-Preview` pixels are the authority because frustum, terrain
relief and grid granularity make a document-only distance rule insufficient. The
pitch guidance is in the shot board.

**Scouting stills over-promise.** `capture_visual_evidence.ps1` loads the full
partition, so it shows a complete world at poses the renderer cannot fill. A framing
approved from a still can still render a void wall. Confirm composition with
`-Preview` before committing a production take.

## Verifying

The receipt says what was rendered, not whether it shows anything. Look at
`frames/first.png`, `middle.png` and `last.png`. MRQ producing bytes is not evidence.
Watch the entire moving preview at its intended playback speed before rendering a
master. Reject visible cadence breaks, exposure jumps, cell arrivals and moves
whose destination adds nothing to the opening. Review a runtime source's native
cadence before conforming it to the delivery rate.

For a production pass on an approved preview, copy its plan under a new ID and
set the delivery resolution and approved widget pass. Keep the approved preview
and plan as the comparison for framing and timing.

## Authored daylight

The optional daylight schedule sets the initial UTC while MRQ warms up. Each
output frame then selects its UTC from the authored interval and frame rate.
The adapter reads the existing clock at each rendered temporal sample in the
transient Render world and restores live time at teardown. It requires the
world's authored daylight context.

The wrapper verifies the native log before promotion. It compares the warm-up
instant and every output sample's UTC ticks to the frozen plan, including holds
and the advancing interval. An incomplete temporal frame after the verified
video range is counted separately because MRQ can start it before shutter
sampling reaches the cut boundary. The receipt's `daylight` and `include_ui` fields
describe intent. `daylight_evidence` summarizes the verified clock readbacks and
`widget_renderer_enabled` reports the effective job configuration. Check the
rendered frames for visible widget content.

The native daylight HUD can accompany fixed-time shots when the preset includes
Widget Renderer. Advancing daylight defaults to a clean view because the native
HUD's manual-preview rate would read as paused during frame-driven seeks.

## Scouting

Candidate framings are captured as authenticated stills before any camera move:

```powershell
.\scripts\ue\world\capture_visual_evidence.ps1 -Map //<plugin>/<path>/<map> `
    -VantagePlan tmp\cinematic\scout\<name>.json -OutputDirectory <dir> -ReceiptPath <receipt>
```

A vantage plan carries `capture_width`, `capture_height`, `fov_degrees` and poses with
`x`, `y`, `z`, `pitch`, `yaw` and optional per-pose `fov`. The leading `//` is required
from Git Bash, which otherwise rewrites a leading `/Plugin/...` into a Windows path and
captures the wrong world. Contract:
[Visual Verification](../../tools/World/VisualVerification/README.md).
