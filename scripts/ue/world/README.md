# Canonical World Realization

`realize_canonical_world.ps1` is the supported operator-controlled UE entry point
for ProjectWorld canonical validation, application, and owned-output deletion.
`layer_input_compatibility.ps1` compares native before/after unit inventories and
accepted layer inputs. `canonical_input_compatibility.ps1` owns passive active-set
binding validation and carry. Their comparison grants no mutation authority; see
the [manifest contract](../../../Plugins/World/ProjectWorld/docs/territory_contract.md#canonical-feature-input-compatibility).
`canonical_refinement_operation.ps1` composes explicit child-input admission,
native consumed-input preflight and accepted replay. `realization_authority_publication.ps1`
coordinates publication; `canonical_selection_transition.ps1` qualifies paired
recovery through the canonical owner's API. These helpers do not replace the
World acceptance gates or authorize geographic inference.
`accept_canonical_refinement.ps1` is the thin saved-owner adapter for
[EndToEndValidation's selected-child acceptance](../../../tools/World/EndToEndValidation/README.md#selected-refinement-target-acceptance).
Its acceptance judgment stays with that owner; it uses the existing generated-content
outer recovery rather than a second transaction framework.
The optional [selected consumer adapter](selected_refinement_consumers.ps1) runs
existing read-only saved/runtime/visual tools inside that same restoration window.
It preserves generic target semantics and introduces no additional state writer.
`repair_canonical_schema_reference.ps1` composes the same outer recovery and
empty-candidate World publication for the closed
[Canonical schema-reference repair](../../../tools/World/CanonicalCompilation/terrain_refinement.md#durable-schema-reference-repair).
It changes only the two existing selectors, retains exact prior/successor evidence
under WorldAuthority, and invokes no realization writer.
Release-only public projection runs this same World owner inside a detached
checkout; [release preparation](../package/README.md#prepare_release_inputsps1)
owns that checkout and its cleanup.

## Release impact routing

Common Check runs the permanent native World regressions through
[`test/integration/verify_native_realization.ps1`](test/integration/verify_native_realization.ps1).
This host composes the existing build and safe test runner in a fresh rendered
Entry process, with scratch settings and logs. It refuses inherited diagnostic
scene inputs; source-qualified scene probes remain explicit separate tests.

`test/release_preflight_plan.py` adapts the existing World planner for the
[release preflight](../package/README.md#preparation-preflight-and-failure-triage).
World owns these selections; release preparation composes its other owners and
additive operator hints. Planning is read-only and uses the shared resolved-base,
NUL-delimited, rename-safe Git collector, including untracked inputs.

| Changed World input | Focused release checks |
|---|---|
| Source, module descriptor, generated content, or runtime probe implementation | Uncooked gameplay and receipt/policy fixtures |
| Runtime JSON | Contract validation, projection fixtures, and uncooked gameplay |
| Realization profile, Presentation, or Authored JSON | Contract validation and projection fixtures |
| Other profiles or plugin schemas | Contract validation; realization/runtime/presentation/authored schemas also select projection fixtures |
| World toolkit contract schemas | Contract validation and existing World planner requirements |
| Production World scripts and toolkit implementations | Planner-selected contract checks and unexecuted World gate requirements |
| Documentation only | Documentation hygiene; no gameplay probe |

`test/validate_release_contracts.py` reuses the inline-schema validator on all
World profiles, Runtime, Presentation and Authored documents, and validates World
plugin and toolkit schema syntax. It checks existing consumers even when only
their schema changed.
The realization schema regression and release impact fixtures accompany it.

Private PIE reads existing generated maps and Runtime JSON. It cannot prove a
changed public realization profile. Public projection consumes both private and
public realization profiles, Presentation, Authored and pinned Runtime inputs;
its focused fixtures guard those bindings before final frozen projection proof.

All changed paths go to the World owner's
[release impact planning](../../../tools/World/EndToEndValidation/README.md#release-impact-planning).
Production source, scripts, tools, generated packages/manifests, data and schemas
retain its Matrix, verify, promotion and package requirements. They are reported
as unexecuted requirements
in `world_plan`; `world_gates_executed` is false. This adapter runs no Matrix,
generation or promotion and cannot replace the owning World acceptance gates.
Release fixture edits do not select a generation Matrix merely because they are
shared proof inputs. Planner-selected L1 inputs add focused contract checks;
these do not certify the planner's full L1/Matrix requirements. Final
assembled/cooked proof remains with release preparation.

## Canonical realization contract

It accepts one exact Canonical Compilation `compile_result.json`, resolves the
configured launcher engine, and writes machine-readable evidence under
`Saved/Validation/WorldRealization/<invocation-sha256>/`. The invocation
identity covers the compile receipt, presentation, authored-overlay and
optional runtime and realization profiles, operator dirty additions, target
map, realization budgets, and representation-specific requirement so distinct runs cannot
overwrite each other's evidence.

Every run requires an explicit generated map. Validate and Apply also require
an explicit presentation profile; no reusable command or helper defaults to a
concrete data plugin. Coverage names the world-data plugin, the wrapper derives
all package/data/manifest roots from its UE descriptor, and profile paths must
stay under that plugin's `Data/` root.
Validate and Apply also require `-AuthoredOverlayProfile <path>` under that
root. It declares coordinate anchors, feature anchors, masks, and protected
authored packages; all anchors resolve before any map mutation.
Use `-RuntimeProfile <path>` only when that generated map must realize and
prove the profile-pinned gameplay route. The runtime document owns route
identity, collision/navigation extent, explicit optimization policies, and
structural budgets; omitting it keeps synthetic and non-playable fixtures free
of world-specific runtime behavior. Runtime partition identity belongs to the
map manifest only. Generated layer manifests record `runtime_profile_sha256`
as `none`, and a runtime-only change must leave every layer artifact and active
manifest entry unchanged.
Use `-RealizationProfile <path>` for the layered territory route. The profile
selects typed generator ID/version pairs and owns the layer DAG, roots, and
dirty granularity. Apply derives computed dirty units from the accepted layer
manifests. `-DirtyUnit <layer_id>=<unit_id>` may add operator work but cannot
remove computed work or dependency closure. The commandlet emits exact
per-layer inventories; the wrapper rejects missing, extra, overlapping, or
out-of-owner artifacts before publishing anything.

### Choose the smallest World operation

| What needs proof? | Route |
|---|---|
| An isolated producer change on fixture data | Run its exact verification test in the [offscreen editor](../../../docs/testing/automation.md#plan-the-editor-batch), e.g. `Project.World.Realization.Verify.BuildingMassing` |
| Accepted packages still match their manifests | [Durable authority audit](#durable-authority-audit), no editor required |
| An authored Level Instance placement changed | [Actor placement](#actor-placement) |
| Only supported surface references changed | [Material references](#material-references-without-geometric-realization) |
| A local geometric owner needs reevaluation | Selected Apply below |
| Full repeatability, reconstruction or a shared input change | Full owner workflow and the [required gates](../../../docs/testing/world_pipeline_layers.md#fresh-agent-route) |

For an accepted map, keep the complete request and add `-ExecuteLayer`.
Start with the affected owner and recursively include every generated layer
that depends on it in the realization profile. External prerequisites must
be authenticated and clean. The host rejects incomplete selections.

If buildings have no consumers, use `-ExecuteLayer buildings`. If vegetation
is the only consumer of roads, use the example below. Bind the array inside
PowerShell. Passing a comma-separated string through `powershell.exe -File`
supplies a single layer ID.

```powershell
# $request holds the approved incremental Apply arguments, including
# Mode, CompileResult, Map, profiles and ManifestRoot.
& ./scripts/ue/world/realize_canonical_world.ps1 @request -ExecuteLayer @('roads','vegetation')
```

To force one known cell, add `-DirtyUnit "roads=$cellId"`. Using this flag
alone still runs the full profile. Selecting roads and vegetation avoids
the Mesh Terrain builder and its fresh inventory. Keep full execution for
Matrix locality evidence, which compares every sibling inventory.

Check the host exit, committed transaction and matching manifest sidecar.
The result must name the requested `execution_layer_ids`. Unselected owners
still report dirty units but must emit no accepted artifacts.

Plain geometric selection requires unchanged canonical, presentation, runtime,
authored-overlay and complete realization profile identities. It cannot enroll,
reconstruct, delete or retire layers. Unselected dirty units remain pending.
Keep the accepted effective result when a refinement is active.

`-CanonicalRefinementSelection <repo-tmp-selection.json>` is the explicit initial
base-to-child route for a selected Apply. The input comes from EndToEndValidation's
`refinement-inputs`; the host verifies it through that public owner, requires the
exact admitted effective materialization, materializes the unchanged base, and
compares native before/after consumed inputs with accepted scope manifests.
Unselected inputs, current producers and shared map/profile contracts must agree.
Only the matching durable World authority can select its canonical child; a
temporary World manifest root cannot advance a production canonical pointer.
Enrollment, reconstruction, forced dirty units and material-only mutation cannot
be combined with initial child selection.

Accepted selected replay uses the durable compatibility binding and authenticated
canonical child, without depending on the original temporary selection file or
rerunning the child producer. A material-reference-only update skips native
geometry census and canonical publication. A new base/child or changed accepted
consumer requires explicit reconciliation. Plain selected Apply retains its
strict shared-input checks when no qualified binding exists.
Explicit reconstruction also consumes accepted effective compatibility. Original
carried owners retain their true base lineage only when their proved inputs,
producer and reconstructed artifacts remain exact. Later material adoption uses
the existing material authority; it may change appearance pins while geometry
pins and consumed unit identities stay strict.

Missing layer scopes in a restoring selected-child base use the existing
[canonical participant](../generated_content/README.md#canonical-selection-participant).
Its preparation capability qualifies exact admitted inputs and an already accepted
map before temporary full-Apply enrollment. It cannot authorize permanent
production enrollment or selected execution during preparation.

The scoped route saves only selected owner packages. It does not run global
partition, HLOD, runtime-route, presentation, authored-overlay or stale-output
writers. An owner requesting a broad save or dirtying the persistent map is
rejected. The host authenticates the child selection and proves unchanged map
and carried layer bytes before publishing only selected layer manifests.
Carried manifest entries retain their accepted identities. Full owned-root
snapshots remain the rollback boundary, including a failure after an accepted
child but before candidate authentication. A scoped accepted receipt proves the
selected operation; it does not certify the pending full World.

### Actor placement

`Apply -ActorPlacementOnly` places authored Level Instances in an accepted map.
ProjectWorld reads `Data/ActorPlacement/<map path under Generated>.json`
from its World Data owner. The
[placement schema](../../../Plugins/World/ProjectWorld/Data/Schemas/project_world_actor_placement.schema.json)
selects authored Level Instances by stable ID and map-local transform.
Each authored level supplies its own actors and behavior, such as outdoor
ambience or visual effects.

```powershell
.\scripts\ue\world\realize_canonical_world.ps1 -Mode Apply -ActorPlacementOnly `
  -Map /<WorldDataPlugin>/Generated/<MapPath> -ManifestRoot <authority-root>
```

Use `-EnrollManifests` for first-time enrollment under the existing
authority rules. With transient authority, `-ActorPlacementProfile` can
select a fixture under `tmp/world`. Use `-Mode Validate`
to verify the saved anchors and their accepted scope.

Save placement profiles as UTF-8 with LF line endings before Apply.
Placement records the profile's byte hash, which must match the checked-out
file for Validate and Reconstruct.

The stage requires an existing World Partition map with external actors.
It saves only the external packages for non-spatial Level Instance anchors.
Its scope lives in the existing active set with the map as consumer. Geometry
Apply verifies the accepted placement files before and after generation.
Map Delete retires the placement scope along with its map.
An explicit empty placement array removes the anchors and preserves the
enrolled scope. Full geometry `-Reconstruct` may carry a wholly absent placement
scope and report it in the manifest receipt. Restore it with
`-ActorPlacementOnly -Reconstruct` using the accepted profile after the map is
available, then run the full authority audit.
Public projection runs the placement stage after generating each map.

Both city profiles place a shared authored visual bird level. See
[ProjectWorldData composition](../../../Plugins/World/ProjectWorldData/README.md#ownership)
for the selected resource.

### Material references without geometric realization

Use `-Mode Apply -MaterialReferencesOnly -ExecuteLayer <owner-ids>` for accepted
existing road, water or building presentation owners. Keep the complete accepted
canonical, realization, runtime and authored-overlay inputs. The producer registry
declares the material role; unsupported owners refuse. Geometric dependency and
consumer-closure restrictions do not apply to references that leave geometry unchanged.

Only road, water and building declarations may change in the presentation profile.
Cloud, environment, cameras and profile identity must remain unchanged. First
adoption requires `-PriorPresentationProfile <exact-prior-source>` when the original
source is no longer available at the candidate path. Subsequent operations recover
authenticated original bytes from the existing map's accepted layer manifests.

The native operation validates all selected owners before saving, updates existing
material slots in place, retains diagnostic materials and preserves actor, mesh,
render, Nanite and collision geometry. It does not call geometric Apply, build
meshes, replace actors or save the shared map. The existing lock, snapshot, journal
and publication route owns recovery. Layer manifests preserve geometry lineage and
record material adoption separately; a repeat with equal resources makes no package
or authority writes. This acceptance does not recertify pending geometric changes.

Same-path terrain appearance changes belong to ProjectMaterial generation and need
no World reference update. Reload and inspect actual compiled terrain consumers;
Editor preview sections alone cannot establish runtime material consumption.

After adoption, ordinary selected geometric execution authenticates the original
geometry-profile bytes and protected presentation fields, and requires every material
declaration to equal the map's accepted binding. The current ProjectMaterial manifest
must still resolve each adopted declaration to the same object path. Native resolution
authenticates current instance/parent bytes and loaded state before the writer. A
retargeted instance requires the reference-only route; same-path appearance changes do
not. Selected geometry retains historical adoption provenance while updating only its
own geometry lineage. Full Apply uses the current profile and does not copy historical
adoption. Existing geometric dependency and consumer-closure restrictions remain in force.

For final read-only acceptance, the audit's `-PresentationProfile <current-profile>`
option reuses this same compatibility check and exports the exact original/
current profile hashes, map/scope membership and accepted binding destinations.
The original geometry input identity remains unchanged. Acceptance consumes that
authenticated bridge only for the presentation digest; it still requires each
map's exact compile, runtime and authored inputs, current producer fingerprints
and intact artifacts. Historical resource hashes do not invalidate accepted
same-path appearance tuning. The audit profile must belong to its world-data owner.

The registered generator pairs are complete contracts, not ID-only dispatch.
Mesh Terrain owns compiled terrain sections derived from the final canonical surface, Water owns
water-only canonical cell semantics, Roads own terrain-dependent road fragments,
Vegetation owns terrain-draped instances outside its road, water, and authored-mask
dependencies, Buildings v1 own outline massing, Buildings v2 own canonical
effective-volume massing, and Gameplay owns typed object placements.
Operator cell IDs are checked against the current domain,
computed removals may reference accepted-prior cells, and dependency halos are
clipped to real cells. Future gameplay/source-tile/object-ID generators remain
unregistered until they provide their typed domain and realization together.
Automation orchestrators may provide `-EvidencePath <path>` under
`Saved/Validation/WorldRealization/` or repository `tmp/world/`; both the wrapper
and commandlet reject other roots. Disposable probes use `tmp/world/`.
Orchestrators therefore do not need to reproduce the script's
invocation identity algorithm without weakening evidence containment.
`tmp/world/inputs/` is reserved for consumed disposable input documents and is
never an evidence destination. The host wrapper, native commandlet and direct
result writer reject that namespace, including normalized traversal and sidecars.
Mesh Terrain audit/layout receipts use the same World root and input-isolation
guards before removing an existing result file.
Result, log and atomic-write sidecars must be disjoint from the canonical input
tree and explicit profile/dirty-input files. The host checks before deleting
old evidence; native admission and direct result writing enforce the same
input-preservation boundary.

```powershell
.\scripts\ue\world\realize_canonical_world.ps1 `
  -CompileResult <path-to-compile_result.json> `
  -Map /<world-data-plugin>/Generated/<map-package> `
  -PresentationProfile <path-to-presentation.json> `
  -AuthoredOverlayProfile <path-to-authored-overlay.json> `
  -RealizationProfile <path-to-realization.json> `
  -Mode Validate
```

Use `-Mode Apply` only for the generated root owned by the compile coverage.
ProjectWorldTestData owns synthetic fixtures; ProjectWorldData owns concrete
territories. Kazan and Manhattan use their production map identities and the
registered `project_mesh_terrain:v1` adapter. Incompatible canonical dimensions
or surface contracts fail before mutation.

Modes:

- `Validate` verifies the full receipt and runs the real GeoReferencing probe
  for EPSG inputs without saving a map.
- `Apply` creates or regenerates owned actors and assets through the profile's
  selected terrain producer. A participating builder receives the layer's
  prior package paths from the saved actor inventory. An empty array means
  no prior packages. Missing or foreign paths fail before builder dispatch.
  The host runs the builder even on unchanged input. Only a fresh accepted
  audit matching the map, admitted input, geometry receipt and current file
  can replace those packages in the inventory. Missing authoring files fail.
  When profiling, measure `ProjectWorld_LoadCanonical` separately in Apply
  and in the fresh audit. The [reader](../../../Plugins/World/ProjectWorld/Source/ProjectWorldEditor/Private/ProjectWorldCanonicalCellDocuments.cpp)
  verifies inputs in both processes. Worker times overlap within each pass.
  The [commandlet host](execution_envelope.ps1) skips Unreal's embedded Python
  startup for rendered native World commands and post-apply jobs. Keep the
  external Python tools and interactive editor independent. A new job that
  needs embedded scripting must declare that requirement before using this route.
- `Delete` removes owned feature, presentation, and GeoReferencing actors,
  removes Mesh Terrain authoring and compiled artifacts, and leaves protected
  authored roots untouched. It does not load or require the former presentation
  profile.

`-MaxRoads` and `-MaxBuildings` bound source feature identities, not generated
mesh fragments. Supported territory profiles set the intended feature budget.

Each result records verified inputs, the grid-owned vertical origin, coordinate
error, actor and terrain-section counts, authored-overlay hash, per-anchor resolutions,
resolved/refused/placed/mask counts, maximum drift, presentation profile
identity, generated source bytes, and an actual-world semantic fingerprint. Repeating an unchanged Apply must
keep the fingerprint stable and update zero generated actors.

Runtime evidence additionally records the exact profile hash, route identity,
one collision probe per route-fragment cell, Recast path length, generated
source bytes, allocated procedural mesh buffer bytes, exact streaming-role
counts, a mesh-section draw-call upper bound, and executable Nanite, instancing,
and HLOD policy results. The frozen frame-time value is a target, not a
`-NullRHI` measurement. A result is rejected when any structural policy or
budget fails.
The instancing probe is required when the selected realization layers include
vegetation or vegetation actors are present. A profile that omits vegetation
records the probe as false without failing for an absent layer; full product
validation still requires an accepted instancing probe.

`audit_runtime_partition.ps1` is the read-only static gate for an existing
generated map. Pass the bounded runtime-profile paths, selected profile ID, and
an evidence path under `Saved/Validation/WorldRealization`. It measures actor
bounds, runtime-cell assignments, actor reference bundles, external-package
weight, canonical-cell identity, Mesh Terrain partition/authoring/compiled ownership, Data Layers,
loading-range coverage, and HLOD without calling realization Apply or saving
the map.

For several distinct maps at the same saved state, use one static audit.
Pass `-Batch` an array of hashtables, each with `Map`, `RuntimeProfiles`,
`SelectedProfile` and `EvidencePath`. The commandlet releases actor references
between maps. Each map keeps its own profile list and receipt. Require a
successful batch before consuming any result. [Selected refinement](selected_refinement_consumers.ps1)
uses this route for both cities.

Keep rendered Terrain work separate. Epic's World Partition builder accepts
a comma-separated map list for one builder and one set of options. Use it
only for distinct maps ready together in a disposable experiment. Revisiting
a map after a write can rebuild the same section twice because the second
visit can still see the earlier actor list. Check the package census and
reopen the saved map independently after generation. An Apply
must pass its own host checks before the builder runs. Its inventory and
the [post-commit checks](../../../tools/World/EndToEndValidation/README.md)
observe different saved states and each needs a fresh process.

For a production terrain identity migration, run
`test/integration/verify_terrain_projection.ps1` before and after Apply with
the same map, materialized canonical compile result, and expected base/section
counts. It loads the persisted map and writes every base mesh and compiled
section's output projection into the audit receipt. Compare
`terrain_projection_sha256` and the records exactly; the projection omits the
producer identity tag and package path churn. Check package paths separately
against the migration contract. This probe saves no map.

For Terrain and Map/Building checks of the same saved state, pass
`-RealizationProfile` and `-SavedWorldEvidencePath` together to that probe.
Use distinct, unused JSON paths under `Saved/Validation/WorldRealization`
for `-EvidencePath` and `-SavedWorldEvidencePath`. Supply `-ExpectedCompileHash`
when the caller has an admitted digest. Accept both receipts together only
after a successful exit. Use `test/integration/verify_saved_world_projection.ps1`
for Map/Building alone or for building samples.

Building verification clones source geometry on the game thread and hashes
up to four private copies concurrently. Render data and projection records
stay on the game thread. Compare `ProjectWorld_ProjectStaticMeshes` elapsed
time in Insights. Per-mesh digest spans overlap. The exact test
`Project.World.Realization.Verify.MeshProjection` compares the batched fields
with individual reads, including pending edits.

Realization runs remove the previous result before launching Unreal, require a
newly emitted accepted result, and propagate any nonzero Unreal process exit.
Apply and Delete also snapshot only the target map, its World Partition
external actor/object roots, and every participating layer root. Acceptance
discards that temporary snapshot; any rejected result, engine failure, or
missing receipt restores the exact prior files. An initially absent target is
restored to absence. A failed restoration preserves the recovery snapshot and
reports its absolute path. If a nonzero engine exit rolls back a child result
marked `accepted`, the wrapper removes that stale receipt. The focused
transaction regression lives under `test/`.

For the complete source-to-cooked-package territory gate, use the single command
owned by [`tools/World/EndToEndValidation/`](../../../tools/World/EndToEndValidation/README.md).

## Workspace cleanup

World tools keep reusable source/cache material and one rollback snapshot, but
completed comparisons and package copies must not accumulate indefinitely.
Preview and apply the bounded owner cleanup with:

```powershell
.\scripts\ue\world\cleanup_workspace.ps1
.\scripts\ue\world\cleanup_workspace.ps1 -Apply
```

`-Apply` plans and deletes as the owner of the
[generated-content lock](../generated_content/README.md), so it refuses while any
generator holds the lock, while it runs delegated inside another operation, and
while an outer-recovery marker is pending; the dry run reports a pending marker.
It also fails closed while Unreal/build processes or a durable transaction
journal exists. It never deletes the lock file, current canonical
materialization, source runs/cache, the latest L3 run, or the pinned execution
environment. Each applied cleanup writes a small receipt under
`Saved/Validation/WorldCleanup/`.

## Packaged fixed-view evidence

For one deterministic packaged-runtime visual check without foreground focus,
use `test/capture_packaged_fixed_view.ps1`. It enters the requested experience
through the normal menu and ProjectLoading route, waits for World Partition,
moves the possessed player to an explicit view, finds the expected subject,
and emits one screenshot plus a machine-readable component receipt. The
process runs offscreen with a hidden host window and a fresh user directory
under the requested output directory. The caller must supply every
map, view, subject, executable, and output identity; the script has no
product-specific defaults.

## Uncooked gameplay admission

```powershell
.\scripts\ue\world\test\integration\run_uncooked_playable_tour.ps1
```

This command builds the current Editor target incrementally once, runs the exact
native center-return policy and overhang-recovery tests, then probes both production cities in native
single-client PIE. It uses each packaged operation's `-DescribeOperation` adapter
and shared product-route arguments, so map, runtime, interaction, and return
policies are owned by those operations. `-City` scopes a diagnostic run;
shared runtime changes require the default two-city admission.

Full Editor PIE is required for the generated Mesh Partition maps: their uncooked
actor descriptors contain editor component classes. `UnrealEditor -game` does not
load those authoring modules. The native launch test starts from the configured
MainMenu with transient Standalone play settings, then the existing menu/loading
route enters production gameplay. It neither saves preferences nor regenerates
World content.

The test keeps the actual transient render target at 2560x1440 during startup
and map travel, before the native gate samples it. Product graphics application
can resize a PIE viewport; waiting for match readiness to set it is too late.
Native startup errors are reported before missing downstream traversal fields.

The existing real-input driver uses a capsule sweep to detect a blocking
underside during obstacle ascent. It releases forward input and backs upward
until clear, choosing an open lateral direction if the backward capsule sweep
is blocked. It keeps an open escape direction, bounded by a ten-second retreat
and the existing ascent/leg/tour limits. It never moves the pawn directly or
changes collision responses.
The exact native `Project.World.PlayableTour.OverhangRecovery` fixture proves
the physical underside, input transition, clearance, and refusal cleanup.

Receipts under `tmp/world/playable_tour/uncooked/<run-id>/` bind current effective
source, launched executable and modules, actual PIE/uncooked identity, map,
runtime hash, and selected return policy. Exact production data-plugin path/hash
digests must remain equal before/after, including refusal paths. The wrapper
requires real input, pause, ascent/descent, the same center cell's unload/reload,
blocked descent, and forward collision slide. Native FPS measurements remain
diagnostic; only an independently authenticated FPS-only refusal is admissible
after every gameplay and sample-validity check passes. The receipt explicitly
declares that it does not certify performance.

For the historical Manhattan geometry control, add `-City Manhattan
-KnownBadManhattanReturnControl`. This executes the ordinary return policy against
the same real map. Its receipt is diagnostic and never release admission. Count
it as geometry RED only when native movement actually rejects the slide, not
when startup or a metadata check fails.

## Packaged Kazan playable-tour acceptance

The standing Track P gate packages and tests the real Kazan product route with
the production character and collision-aware input-driven preview flight:

```powershell
.\scripts\ue\world\test\performance\run_kazan_playable_tour.ps1
```

One Development package is executed exactly three predetermined times. Every
process owns menu selection through ProjectLoading, possession, real
Space/WASD/Ctrl input, interaction, collision, World Partition unload/reload,
screenshots, and RTX 4070 High 1440p performance. A separate
Shipping package proves cook and product-route correctness. The operation-level
composite under `Saved/Validation/WorldRealization/playable-tour/<run-id>/`
authenticates the focused receipts and artifacts without replacing their owners.
The terminal shows each Development run number and its live game log path.
While a packaged game is running, the terminal reports elapsed time every
30 seconds. Follow the game log from another terminal with `Get-Content -Wait`.
Before replacing the Development package with Shipping, the runner passes the
same package root and executable hashes to the Manhattan existing-package mode
in `run_manhattan_showcase_prototype.ps1`. That mode runs three Development
product-route and playable-tour performance children, explicitly omits gameplay
interaction for the showcase, selects the precise final center return, checks
unchanged package bytes after each child,
and emits a Manhattan receipt under `Saved/Validation/WorldRealization/manhattan-showcase/`.
That receipt records SHA-256 identities for each child's correctness receipt,
product screenshot, performance receipt, sample CSV, diagnostic CSV, playable-tour
screenshot, and process log. Its normal-exit check requires terminal closure and
rejects fatal or assertion markers.
The default Manhattan prototype command still packages its own Development and
Shipping smokes; it is not the release performance route. The existing-package
mode never cooks or promotes a package.

After Kazan Shipping acceptance, the same coordinator passes the final Candidate's
payload and executable hashes to `-ExistingShippingPackageRoot` on the Manhattan
runner. This mode proves Manhattan product-route correctness and native Water
visibility from the same Shipping bytes. Each city authenticates its Water
viewpoint against its own active layer and canonical result. No additional cook
or package promotion belongs to this mode.

The existing SavedProjection commandlet exports six named source building rays:
one wall and roof on each of three nearby cell meshes. Shipping authenticates the
reference file, map, runtime, mesh body GUID and component transform, then compares
the same rays to current source physics within 0.05 cm. Source-plane error remains
a separate measurement; this comparison does not claim zero source-plane error.
Component rays use the native geometry-hit result and finite, component-owned
impact. Pawn blocking remains a separate configuration and gameplay requirement;
the query-filter-dependent `FHitResult::bBlockingHit` is not geometry-hit admission.
The building observer also measures impact normals and uses the possessed player's
registered capsule in native `UWorld::ComponentSweepMulti` queries at those same
named reference planes. Native object-channel and response filtering must block
on the intended building component without initial penetration or another blocker.
Capsule contact can occur away from the ray point; source/reference-plane biases
are reported separately, without a new geometry-fidelity tolerance. Rejected queries
cannot retain an earlier accepted observer result. Receipt readers require this
combined evidence, so a ray-only record cannot close building acceptance.

Development enables the existing ProjectTexture cold/warm proof log. Generic
engine material-parameter readback records bound texture paths and live resources;
the host verifier correlates these with accepted ProjectMaterial bindings and
ProjectTexture log targets. This evidence proves resource generation and reuse.
The cold/warm target is the requested output slot, which may be a normal or mask
rather than the bundle's primary output. Require the accepted semantic identity,
the primary live binding, and an actually ready bound target in the exact accepted
pattern package. An unbound sibling or a bound foreign package is not evidence.
Product viewport and native Water pixel artifacts remain separate requirements.
The final Shipping inventory, nested Manhattan receipts and current artifact
hashes are reauthenticated by [release Shipping acceptance](../package/release_shipping.py)
before the coordinator publishes its receipt and before release preparation.
The Development process uses UE's documented `-novsync` flag and the World gate
fails before sampling unless read-back proves VSync and `t.MaxFPS` are zero,
frame smoothing/fixed-rate/fixed-step/benchmark modes are disabled, and dynamic
resolution is disabled. These are process-local acceptance settings; they are
not saved to normal player settings. Fixed-timestep or best-of-run evidence
cannot satisfy the release gate.

The product correctness PNG uses a native SceneCapture2D. The playable-tour PNG
uses the same elevated pose through the game viewport after the timed route ends
and streaming and exposure settle. The blank-frame threshold still applies.
The viewport proof logs the exact camera, capture request frame and sampled UTC.
The timing gate checks the actual game viewport size. Use matched grounded
Ready player-camera views for lighting acceptance, following
[paired visual review](../../../tools/World/VisualVerification/README.md#paired-geometry-and-presentation-review).

Each Development child writes both UE's rich diagnostic CSV and an exact CSV
projection of the C++ performance collector frames. The runner requires every
child's functional, streaming, envelope, package, executable, source, and
minimum-sample evidence, then concatenates all exact frame samples and applies
the nearest-rank Frame p95 threshold. The base 60 FPS target is `16.67 ms`.
The release runner measures three CPU/GPU samples with the game stopped before
and after each of the three Development runs. The lowest of the six window
loads, where each window uses the higher of CPU and NVIDIA GPU utilization,
sets the host allowance: zero through 20% load, then one percentage point per
point of load above 20%, capped at 10%. The effective aggregate threshold is
the base target times this allowance. The receipt includes all six windows,
the selected load, the allowance, the base target, and the effective threshold.
This is an approximate busy-host release comparison, not proof that an idle
player receives 60 FPS. The native in-game threshold remains the base target;
its separate evidence contract is owned by
[World Partition](../../../Plugins/World/ProjectWorld/docs/world_partition.md#runtime-and-performance-acceptance).
An unavailable, incomplete, or invalid load measurement fails closed. Child p95 values are
reported, never averaged or selected. The measured release benchmark uses a
fixed count of three per city, separate from the runtime-profile tournament.
An individual child whose only rejection is the Frame p95 gate remains part of
the aggregate. UE requests process status 10 for that case, but packaged Windows
may report normal exit 0; the authenticated rejection receipt and normal-exit
log own the performance decision, while every abnormal process exit still fails.

Release handling of performance misses is documented in
[release preparation](../package/README.md#preparation-preflight-and-failure-triage).
The release runners preserve the native measurement and apply that decision
only after its authenticated correctness and envelope checks.

The same Shipping transaction also runs the focused Water proof in the background.
It reuses the packaged playable-tour driver's simulated `APlayerController::InputKey`
events and accepts travel relative to the actual start-to-target distance and declared
arrival radius. After the character reaches the accepted Water viewpoint, one persistent
pair of native `SceneCapture2D` sessions writes both masks from an unchanged top-down
orthographic pose anchored to the canonical Water XY. `SCS_SceneColorSceneDepth`
captures float depth in alpha through the normal Water render path. One view includes
the full scene; the other uses native `ShowOnlyComponents` for the identified Water.
Matching depths inside Water bounds encode visible Water as blue and other pixels as
black. The far clear plane lies outside those bounds. Registered Water membership
must remain identical across captures; additions or removals refuse. This changes
capture views without replacing materials, hiding actors or rebuilding geometry.
The existing `water_temporal_stability.ps1` verifier rejects any other RGB encoding,
then gates coverage/temporal flips with the retained thresholds. The same Shipping
process then writes one target-centered perspective `SCS_FinalColorLDR` image using
normal product show flags; it has no second numerical verifier and is inspected directly
for player-visible Water presentation. This route uses `RenderOffScreen` and never sends
input to the operator's Windows desktop. Before the cook,
`verify_canonical_feature_viewpoint.ps1` proves that
the configured Unreal XY maps inside the expected Water feature in the exact compile
result authenticated by the active Water manifest. The Shipping receipt binds the
target-relative travel calculation, actual pawn error, persistent capture-session
identity, numeric-mask encoding, paired visibility masks, and FinalColor camera
contract. The composite hashes all three images. Depth-derived masks check observed
coverage/occlusion stability; they cannot establish the absence of exactly coplanar
duplicate geometry. That requires separate producer/renderer evidence. Inspection of
the exact FinalColor PNG owns the normal product-appearance claim.

```mermaid
flowchart LR
    W[Unchanged World and material bindings] --> F[Full-scene HDR and depth]
    W --> O[Water-only capture view]
    F --> D[Compare float depths within Water bounds]
    O --> D
    D --> M[Binary visible-Water mask]
    M --> V[Coverage and temporal verifier]
    W --> C[Normal FinalColor capture]
    C --> I[Visual inspection]
```

`Project.World.Presentation.WaterVisibilityCapture` advances real engine frames
between fixture setup and controls. Repeated `CaptureScene` calls plus a rendering
flush do not advance the engine frame. The test also checks Shipping's same-tick
capture initialization against already-settled Water, opaque occlusion, a 0.05 cm
competitor, clear-background rejection, membership refusal and exact material binding.
Use native [GPUDump](https://dev.epicgames.com/documentation/unreal-engine/gpudump-viewer-tool-in-unreal-engine?lang=en-US)
when a capture sees no Water draw; API success and matching empty images are not proof.

The operator-review package is replaced transactionally at
`Saved/PackageRelease/KazanPlayableTour/Candidate/`; its immediate predecessor is
`PreviousCandidate/`. Failed runs restore the prior Candidate. Runtime package copies
and owner scratch are removed; accepted evidence remains under its run identity.
Automation does not promote Candidate to a final product decision. After the operator
accepts those exact bytes, an owner-local acceptance receipt binds Track V to that
package, executable, source state, runtime profile, and release operation.

Package digests authenticate immutable shipped payload. They exclude only
`Windows/Alis/LocalAppData`, which Orchestrator owns, plus `Windows/Alis/Saved` and
`Windows/Engine/Saved`, which UE owns for runtime-written state beneath a packaged
install. The runner proves that executable, pak, packaged config, and other payload
changes still move the digest; runtime state creation or updates do not masquerade as a
package mutation. Relative package paths are ordered by ordinal UTF-8 bytes before
hashing. World, ProjectCinematic, and release composition use the same contract; run
`scripts/ue/world/test/package_identity.Tests.ps1` after changing any implementation.

Release provenance keeps committed and uncommitted identity separate. `source_revision`
is the exact `git rev-parse HEAD`. `source_state_sha256` is the SHA-256 of the raw binary
tracked-diff stdout relative to that HEAD plus UTF-8 byte-sorted untracked
path/content-hash entries. The shared release identity tool owns those exact bytes. The
World Candidate and ProjectCinematic release binding must emit that dirty-state digest
byte-for-byte identically; a clean revision change is rejected through `source_revision`,
not folded into `source_state_sha256`.

## Operator mutation controls

Apply, Delete, reconstruction, and enrollment first print the exact operation,
map, replaced scopes, protected authored-content root and canonical authored terrain input,
and untouched scopes. An interactive operator must enter `yes`; automation
must opt in explicitly with `-NonInteractive`. Validate is read-only and does
not prompt.

Generation history is read from the immutable active and archived manifests:

```powershell
.\scripts\ue\world\show_generated_history.ps1 -WorldDataPlugin ProjectWorldTestData
```

It reports each scope's state, generation, acceptance time, originating run,
and manifest path. It is a read-only view, not a transaction browser or a
second authority store.

## Durable authority audit

Use `audit_generated_authority.ps1` to check whether the saved files still
match their accepted manifests. It runs without Unreal and writes one receipt.
For changes to source geography or generation logic, use the affected owner
checks. A Terrain Apply still requires its native builder and fresh inventory
even when the dirty set is empty.

```powershell
.\scripts\ue\world\audit_generated_authority.ps1 `
  -WorldDataPlugin <ProjectWorldTestData-or-ProjectWorldData> `
  -EvidencePath <receipt.json>
```

It takes the project-global content lock and the authority lock, then checks
that no transaction journal is pending, the active-manifest-set record and
every referenced manifest validate, no artifact path has two owners, every
recorded artifact is present and byte-identical, no file under the generated
roots is unowned, every consumer reference resolves to an active scope, and
every active manifest carries the CURRENT fingerprint of its owning producer.
Verification failures exit nonzero with the receipt still written.

The audit reads each artifact's length and SHA-256 from the same open stream.
The separate pre-write drift check inspects both declared paths and files
discovered under participating roots. When a map and a layer expose the same
external actor, that check hashes its exact path once. Each invocation reads
the files again, including when sizes and timestamps are unchanged.

It is a verifier, never a repair tool: it does not mutate content, manifests,
or the active set. Each producer descriptor under `Data/Producers/` declares
its ID, output revision, modules, and data inputs. The shared pipeline
descriptor declares the pipeline revision. The fingerprint includes those
revisions, the engine build identity, and declared data-input digests; source
text, descriptor formatting, and tests are not identity inputs. A changed
output implementation requires an explicit revision bump and a new verify
baseline. A stale layer fingerprint marks only that layer identity-dirty; it
does not enter the dependent layers' content dirty closure. Its producer must
refresh the layer before publishing a current fingerprint. A metadata-only
formula migration is allowed only under the
[territory identity refresh rule](../../../Plugins/World/ProjectWorld/docs/territory_contract.md).

## Fast lifecycle tests

```powershell
.\scripts\ue\world\test\run_all.ps1
```

This runs the manifest, transaction, recovery, and operator-control Pester
tests, the generated-content lock and outer-recovery tests, and the
ProjectMaterial host recovery tests. The end-to-end shared Check runs this
entrypoint once before its Matrix legs. It discovers World and shared tests
recursively and includes only the material host recovery suite from Material.

Run one lifecycle suite per checkout, including the invocation inside Check.
The [water stability fixture](test/water_temporal_stability.Tests.ps1) clears
the same scratch directory at setup and teardown. A second Check, standalone
suite or simultaneous run of that fixture can delete the first run's inputs.

The [lifecycle runner](test/run_all.ps1) groups canonical tests from both
roots in one worker so they can run alongside material and recovery tests.
Each group runs Pester 5 in a separate hidden Windows PowerShell process.
Keep tests independent of other files and keep Unreal work outside this
suite. Use disposable project roots for writes and source identity checks.
The [source fixture](test/source_state_fixture.ps1) gives the real release
verifier a private Git worktree so concurrent tests cannot change its inputs.
Check waits for all processes before the twin and native stages.

The [synthetic twin](test/integration/verify_twin_realization.ps1) compares
saved Map, Mesh Terrain and Pipeline projections. Only its isolated Apply
and fresh Verify request UE's shader job cache. This can defer material
compilation on load, so a match establishes saved state only. Use the
rendered appearance checks for shader and visual acceptance. Keep rendering,
compilation waits and the independent reload. Record, Probe, the partition
builder, final inventory and production runs use their normal shader policy.

Each batch must return a successful exit and positive count after every
assigned file ran and every discovered test passed. Skipped tests fail the
gate. File lists, output and errors are under `tmp/world/lifecycle/<run>/`.
For a focused direct Pester invocation, select the exact test file and put any
enabled `TestResult.OutputPath` under an absolute repository `tmp/` run directory.
Pester's default `testResults.xml` is generated evidence, never source content.

## 3-CORE isolated L1 lifecycle

After producing the accepted two-cell terrain/water compile result, run the
real wrapper-to-commandlet seam with:

```powershell
.\scripts\ue\world\test\integration\realization_layer_lifecycle.ps1 `
  -CompileResult <accepted-synthetic-territory-twin-compile-result.json>
```

It holds the project content lock, snapshots the TestData map and layer roots,
and uses a transient manifest authority. It proves first
enrollment, unchanged Apply, one-cell terrain-to-water closure, rejected
out-of-domain rollback, exact layer-manifest no-op, and Delete retirement. A
`Saved/Validation/WorldRealization/3-core-lifecycle/<run-id>/summary.json`
receipt and all child evidence remain for review; the outer snapshot restores
the TestData content tree even on failure. This is L1 and is not part of the
fast Pester suite or the common Check.

Add `-ProveReconstruction -ProvePackageLocality` for changed geography on
the TestData twin. The runner compiles a base, a one-cell height edit and
a river-width edit on top of that height edit. Each leg retains its own
native report and builder audit. The compiler identifies which terrain
cells changed. The river can affect terrain beyond its source feature cell.

Check source actor changes against those cells and verify committed packages
through the active manifests. The map can change with the input identity.
Unreal may replace several compiled sections for one source actor. Compare
the final incremental result with clean reconstruction of the same input
using layer semantics and the independently reloaded Terrain projection.
Fresh Mesh Terrain actor names can differ.

The summary records host wall seconds per operation after restoration.
These include Unreal startup, the builder and its inventory when required.
Fixture compilation and separate saved projection checks are outside those
timings. Use comparable inputs and cache conditions. This isolated L1 check
does not measure city-scale performance.

For the generic authored-overlay external-package and rollback proof, run:

```powershell
.\scripts\ue\world\test\integration\authored_overlay_persistence.ps1 `
  -CompileResult <accepted-synthetic-landscape-water-compile-result.json>
```

The runner is confined to `ProjectWorldTestData` and transient manifest
authority. It cold-loads an accepted anchor as a byte-preserving no-op, then
changes only that anchor, rejects the owning operation after the real external
package self-save, and proves exact package/tree restoration, unchanged active
authority, and a green read-only authority audit. The wrapper's
`-TestFailAfterSelfSavedActor` switch is internal to this proof: it refuses
production owners, interactive runs, non-Apply modes, and durable manifest
authority. The runner restores its outer TestData snapshot in `finally`, removes
owner scratch, and retains only the accepted evidence run under `Saved`.

For the production 3A topology proof, pass the explicit ProjectWorldData
compile, presentation, authored-overlay, and realization profiles plus:

```powershell
.\scripts\ue\world\test\integration\realization_layer_lifecycle.ps1 `
  -CompileResult <accepted-kazan-territory-compile-result.json> `
  -PresentationProfile <kazan-presentation-profile.json> `
  -AuthoredOverlayProfile <kazan-authored-overlay-profile.json> `
  -RealizationProfile <kazan-territory-realization-profile.json> `
  -ExpectedCellCount 210 `
  -ExpectedSampleSpacingMeters 30 `
  -MaximumGeoReferenceErrorMeters 0.01 `
  -RequireWater `
  -AllowProductionIsolation `
  -ProveReconstruction
```

Production isolation is an explicit opt-in. The runner holds the project
content lock, snapshots the exact production map, layer, presentation, and
manifest roots, and restores the outer tree even when a child fails. It proves
full Apply, manifest-stable no-op, one-cell dependency closure, rejected
out-of-domain rollback, clean semantic reconstruction, and Delete. The receipt
also authenticates Mesh Terrain partition/authoring/compiled counts, water-cell actors, georeference
error, protected Authored bytes, zero HLOD, and zero scopes after Delete. This
is review evidence only; it does not enroll durable authority or replace the
later Matrix and L3 gates.

For the production-isolated runtime-profile locality proof, run:

```powershell
.\scripts\ue\world\test\integration\runtime_profile_locality.ps1 `
  -CompileResult <accepted-kazan-territory-compile-result.json>
```

It copies current authority into a transient manifest root, migrates producer
fingerprints only inside that isolated authority, switches the map from the
baseline to one bounded candidate and back, and restores the outer generated
tree. This permits testing current producer code before durable metadata is
advanced. It accepts only when all six layer manifest entries and every layer
artifact byte remain identical. Its owner scratch is removed in `finally`.

## Reconstruction and enrollment

Matrix restores the tracked generated content to its pre-run accepted state.
For producer drift across intact maps and their shared presentation, use
[coordinated requalification](../../../tools/World/EndToEndValidation/README.md#requalify-enrolled-maps-together).
Keep the accepted packages in place for the initial audit.

For an explicitly authorized clean reconstruction from Matrix evidence,
follow these steps.

1. Enumerate the owned paths for the scope with
   `Get-ProjectWorldGeneratedPaths` - never list them by hand.
2. Remove them. Keep the shared presentation scope's consumer links under
   the same active-set transaction.
3. Run `-Mode Apply -Reconstruct -Map <package>` per map, from that gate
   run's accepted compile result. Each touched scope republishes at
   generation+1.

`-Reconstruct` verifies each participating scope against its accepted inventory,
including external actor packages. A wholly missing, previously populated
layer replays its own producer. Its accepted input hashes remain available
for dependency comparison. A partially present or modified scope refuses
before generation.

`-Reconstruct` is the named flag that authorizes regeneration from absence;
absence alone never does. `-EnrollManifests` is a different route - it
waives only the "no accepted manifest yet" refusal for a brand-new scope,
never the drift precondition, and the two flags are mutually exclusive.

`recover_generated_transaction.ps1 -WorldDataPlugin <owner>` completes or
rolls back an interrupted transaction from its journal, and is the only
supported response to a pending journal. A transaction removes its journal
before its snapshot, so an interruption leaves snapshot debris, never a journal
without its snapshot. A pending outer-recovery marker has its own resolver,
described with the [generated-content lock](../generated_content/README.md).

Acceptance ordering is owned by the territory contract
([layered regeneration contract](../../../Plugins/World/ProjectWorld/docs/territory_contract.md#layered-regeneration-contract-scale-out-precondition)):
top-level gates run BEFORE enrollment, enrollment is the last generated-tree
mutation, and the post-enrollment audit gates the read-only package. The
locked package/gate tail and its evidence-chain receipt are one command,
`bootstrap.py accept`, owned by the end-to-end validation component.
