# World development benchmarks, 15-17 December 2026

These measurements cover local iteration on stock UE 5.9 for Windows.
The largest savings came from reusing a ready editor, selecting only the
affected layers and overlapping independent tests. Use
[automation](automation.md#plan-the-editor-batch),
[World operations](../../scripts/ue/world/README.md#choose-the-smallest-world-operation)
and [gate selection](world_pipeline_layers.md#fresh-agent-route) for current
instructions. Historical timings and receipt IDs grant no acceptance.

## Scope and comparison

The host had 16 cores, 32 threads and 64 GiB. Unless stated otherwise,
times are elapsed seconds with local caches. Paired probes held inputs
constant. Gate runs also reflect load, startup and changes in test count.
Nested timers and concurrent suites overlap. Count Check once even when
Matrix lists the inherited suites. Publication, cooking and gameplay have
separate costs.

| Observation | Check | Immutable two-city Matrix | Combined |
|---|---:|---:|---:|
| Dec 15 baseline | 27m 14s | 60m 29s | 87m 43s |
| Fewer repeated reads | 18m 03s | 52m 37s | 70m 40s |
| Parallel compiler tests and prior inventory reuse | 10m 58s | 44m 38s | 55m 37s |
| Cell planning and projection | 10m 43s | 33m 01s | 43m 45s |
| Dec 16 full Apply comparison | 669.19 | 2110.43 | 2779.62 |
| Dec 16 reference | 641.87 | 1933.32 | 2575.19 |
| Dec 16 last paired gate | 494.09 | 1673.77 | 2167.86 |
| Dec 17 final development Check | 344.55 | No run | No combined measurement |

Totals were rounded after summing. Both clean builds slowed in the Dec 16
full Apply comparison and returned near baseline with unchanged generation
code. The timings did not isolate a cause.

The final Check took 78.9% less time
than the original (4.74x), or 46.3% less than the Dec 16 reference.
The 30-minute combined target was retired. A future comparison needs
equivalent work and the same independent observations. Neither a fixed
duration nor fewer launches establishes that equivalence.

## UE 5.9 baseline

The original `check-20261215T095436Z` and `run-20261215T102151Z`
covered first build, unchanged replay, road locality, rejected overlay
and clean reconstruction. Completion rechecked all materialized canonical
outputs. Kazan had 67,131 features in both inputs. Manhattan had 225,852
in the base and 225,853 after correction. The synthetic twin separately
exercised fresh compilation and incremental reuse.

The [coordinated update](../../tools/World/EndToEndValidation/README.md#requalify-enrolled-maps-together)
`d1d565f2c64e4aec9f10aec4b60718e5` took about 32m 55s outside these
timings. Its audit covered two maps, twelve layers, two placement scopes
and shared presentation. Cold replay preserved all 17 scopes and 3,101
files with no dirty units, actor mutations or placement writes. All four
bird and ambience anchors matched. The initial builders replaced all
633 sections despite valid prebuild receipts. Replay reused all 633.

- Five producer fixtures reproduced saved records with the accepted
  WaterBottle and WaterBottleSmall identities. Four cold two-cell builds
  agreed on Map, Mesh Terrain and Pipeline projections. Both visual
  variants retained 7,938 triangles per cell and their heights. After UV
  and packing changes, ten of eleven unique texel centers reproduced
  weights within one 8-bit step. One differed by 0.132. Swapping the
  ground and water slots failed all controls. The 30 m sampling only
  approximates the 1 m fixture.
- The Manhattan profile predated the selected correction. Package reads
  counted 13,524 water triangles, 1,199,620 source road triangles and
  two structure meshes. The failed run restored all 3,101 artifact hashes.
  A cold rebuild matched all 498 semantic records and 318 compiled
  sections before four layer expectations were refreshed. Relation
  20784500 counted once across two cells. Naming the map persisted the
  pier actors. [Reconstruction](../../scripts/ue/world/README.md#reconstruction-and-enrollment)
  reproduced all four actor and mesh paths and semantic hashes. Partial
  loss still refused.
- Both cities used the same unsplit Terrain definition. Each drew all
  210 units. The surfaces matched 202,710 Kazan and 201,810 Manhattan
  base samples and 2,308 Manhattan refined triangles. Blocking support
  matched canonical heights at four and nine PIE positions respectively.
  Five views per city preserved the shoreline. The Kazan bank still
  showed a road and water overlap requiring separate geographic review.
- All 154 common native tests passed. The cook control retained 117
  triangles per variant across reload. The original damaged bank still
  lost support. The [optional grid probes](../../Plugins/World/ProjectWorldMeshTerrain/README.md#final-surface-realization-and-fidelity)
  lost five of 117 faces at 30 m before compilation, including serial
  and parallel direct runs. A separate world-coordinate fixture lost
  precision on twelve triangles per variant. These probes cannot qualify
  grid splitting for production.

## Initial bottlenecks

- Static plan lookup fell from 3.238 to 0.128 s in three runs per version
  with the same candidates. Six compiler promotion tests fell from 12.21
  to 8.64 s. The full compiler suite initially rose from 478.19 to 489.76 s.
- Two-city base admission and revalidation fell from 123.19 to 24.40 s.
  Verification including both selected children fell from 134.90 to
  38.93 s. Full verifications per city fell from two to one at immutable
  completion and four to two across coordinated update phases. Pin checks
  still caught changes between phases. The owner rechecked materialized
  files, including Terrain and feature bytes. Validation fell from 550.61
  to 110.33 s across 257 and 259 tests.
- A matched 346-test compiler run fell from 506.51 to 91.60 s with bounded
  module workers and identical ordered IDs. A separate feature validation
  probe across 840 entries in four archives (1.51 GB) took 112.75 s
  serially, 16.35 s with eight workers and 9.10 s with 32. The sums
  of worker peaks were 73, 531-533 and 2,020 MiB respectively.
  A separate 210-file Manhattan trial took 7.21, 6.06 and 5.48 s with
  8, 12 and 16 processes. UE cell scheduling had a different limit.
  Its intervals covered 17.67 s of a 158.46 s replay at the eight-cell cap.
  Higher native cell limits were not tested.
- Collecting prior package paths during realization removed separate
  31.7 and 56.3 s audits. Unchanged Kazan and Manhattan runs retained
  315 and 318 compiled sections and 552 and 553 actors respectively with
  zero actor mutations. The final independent inventory remained.
  Selective actor loading lost time in both cities and was dropped.
- Batched cell planning reduced Insights planning spans from 32.78 to
  8.44 s in Kazan and 13.04 to 3.39 s in Manhattan. In a controlled
  Manhattan replay, Building Apply fell from 24.93 to 7.03 s and
  independent capture from 24.90 to 6.94 s. Full host time fell from
  208.07 to 158.46 s. First and clean projections, layer inputs,
  fingerprints, dirty sets and protected files matched. Invalid authored
  overlays still refused.

## Ready editor

Four exact tests under `Project.World.Realization` ran without compilation
in order, Verify.BaselineRules, Layers.HostBoundary, Road.CanonicalElevation
and Buildings.InputLocality. Separate launches took 264.83 s in total,
median 65.42 s per request. A fresh rendered session took 26.33 s to start
and 31.69 s for four requests, median 7.38 s. On the same ready editor,
anchored discovery, narrower source lookup and native Now dispatch cut
four rendered requests from 58.44 to 28.53 s.

Structural NullRHI medians were 1.72, 1.96 and 2.16 s. Startup varied
from 14.47 to 74.65 s, including two Zen waits. Rendered readiness still
cost about five seconds per request. Overlapping an independent locked
audit with editor startup cut time to two results from 53.28 to 39.44 s.
BuildingMassing took 39.06 s including startup and 9.96 and 9.71 s on
reuse. The test mount was empty after each request.

For planner-only work the [portable host](../../Plugins/World/ProjectBuildingAssembly/Tests/README.md)
compiled and passed in 7.79 s. The Launcher rejected a standalone
Low-Level Tests Program target before compilation.

A body-only Live Coding change ran its new marker in 8.61 s. A compile
failure in 4.07 s blocked reuse. Stale process identity preserved an
unrelated process. With the automation editor started first on a private
desktop, a second editor kept its MCP listener and remained alive after
automation stopped. Only the automation process executed the exact tests.
This covered prebuilt binaries. Concurrent builds and asset writes were
outside the test.

## Exact gates and cooking

BuildingMassing, Road, Vegetation and Water ran separately, together,
together and separately in one rendered session. Mean wall time fell from
35.448 to 14.765 s (58.3%) with one readiness wait per set. Every ID
completed once, all projections matched and no fixture files remained.
A partial selection failed in both cold and warm runs.

In a separate isolated Win64 cook using Zen, seven maps took 118.484 s
fresh and 37.682 s unchanged (68.2% less). Peak memory fell from 8,553
to 3,261 MB. The repeat reused 6,735 packages and cooked 93. Both registry
hashes matched. IncrementalValidate counted 6,804 unmodified, 93 modified
and zero false skips under its broader accounting. Adding a map took
38.582 s against 115.380 s fresh with matching registries. Removing it
took 26.149 s and restored the runtime registry, but the development
registry retained one extra entry. See [cook limits](../build/workflow.md#incremental-cook-diagnostics).
This experiment covered local diagnostics only. Fewer warnings on reuse
did not resolve existing content warnings.

## Selected generation

Matched rendered Apply calls used isolated authority, the same accepted
inputs per pair and the host transaction through commit. Outer snapshots,
comparisons and restoration were excluded. The city edit forced one existing
road unit with its vegetation consumer. Selected execution used one process,
full execution three. Kazan ran selected first and Manhattan full first.

| Local scope | Full | Selected | Reduction |
|---|---:|---:|---:|
| Kazan roads and vegetation | 162.69 | 73.14 | 55.0% |
| Manhattan roads and vegetation | 175.37 | 75.03 | 57.2% |
| Twin unchanged buildings | 86.09 | 34.67 | 59.7% |
| Twin forced building unit | 97.20 | 35.11 | 63.9% |

Selected inventories, all six owners' inputs, fingerprints and dirty
units matched. Missing vegetation refused before Unreal. A separate
appearance edit changed two Road and two Water meshes in 32.56 s.
Replay took 29.09 s with zero saves. Injected failure restored the
original bytes with no accepted receipt.

In a full Apply comparison, faster canonical reads reduced Manhattan
host time from 162.81 to 152.06 s. Kazan was flat at 135.77 to 135.87 s.
Three starts and exits cost about 58 s per city. The selected savings
apply to forced reevaluation. See [real edits](#geographic-edits) for
changed geography.

## Paired saved projections

One fresh process observed Terrain and World at the same committed state.
Two rounds compared serial city reads against separate rendered readers.
Combined times fell from 222.555 to 124.661 s and 195.183 to 120.370 s
(mean reduction 41.3%). Both reports matched byte for byte, including
Terrain, Map and Building record counts of 527/15/342 in Kazan and
530/13/282 in Manhattan. Manhattan peak rose by up to 838 MB. The cities
remained serial. Incorrect map, drift, missing or overlapping outputs and
a failed process all refused.

## Artifact verification

Three locked trials covered the same 17 scopes, 3,101 files and
236,559,961 bytes. Median audit through receipt and exit fell from
11.018 to 6.012 s (45.4%). The pre-write drift function alone fell
from 10.902 to 3.387 s (68.9%). Overlapping scans shared a digest
within one call. The next invocation read again. Same-length edits
with restored timestamps, hidden, locked, unowned and missing files
still refused. Audit fields matched apart from time. These checks
cannot predict what a native builder will write.

## Lifecycle isolation

The initial serial diagnostic took 305.24 s for 380 cases. Four hidden
PowerShell hosts took 100.17 s including one extra case. The runner
then passed 382 cases in 99.47 s. Job remoting overflowed call depth
on one of 41 recovery cases. Ordinary child processes passed all 41.
Skipped cases, empty completion files, failures and early exits refused.
See the [final worker comparison](#final-development-check).

Across 26 Matrix launches, about 477 s fell outside commandlet execution
including teardown. Apply, partition build, post-build inventory and
committed saved reads observe different package states. The measured
overhead alone cannot establish recoverable time.

## Mesh verification

Two traced Manhattan reads per version compared scalar capture with
four overlapping UE tasks on cloned mesh descriptions. Mean audit time
fell from 27.33 to 16.37 s, commandlet Main from 46.63 to 37.41 s and
peak memory from about 6,971 to 5,159 MB. Groups of four with a barrier
averaged 20.34 s in the audit. Mean script time fell from 71.06 to
65.97 s with one slower run. All eight city reads matched independent
reference reports. The scalar comparison included missing source data
and a pending vertex edit. A slower Manhattan run under memory pressure
did not establish paging as the cause.

## Ordered canonical reads

Manhattan declared 647 outputs including a 74 MiB file and 210 cell
decodes. Overlapping reads with ordered validation reduced mean load
time from 16.52 to 10.18 s and mean script time from 65.97 to 52.01 s.
Only 6.34 s of the saving occurred inside the reader. A Kazan control
went from 4.35 to 3.28 s for the load. Nine reads matched the two
reference reports for each city. Competing failures across the eighth
entry preserved the first diagnostic in input order. Moving completed
results out before releasing capacity avoided retaining buffers through
UE task references.

## Commandlet startup and paired gate

Skipping embedded Python reduced reported process peaks from 4,063 to
3,818 MB in Kazan and 5,169 to 4,883 MB in Manhattan. Script times were
mixed (40.49 to 39.53 s and 50.67 to 50.81 s). All four reads matched
the independent reports. The external pinned Python still ran.

The Dec 16 reference paired `check-20261216T101009Z` with
`run-20261216T102103Z`. The last pair used `check-20261216T143350Z`
and `run-20261216T144204Z`. The 407.33 s difference includes multiple
changes and host variation. Saved projection launches fell from eight
to four (about 309 to 155 s). The ten realization attempts, eight
builders and eight independent inventories remained. All 30 commandlet
logs confirmed embedded Python was disabled.

| Matrix operation | Kazan before / after | Manhattan before / after |
|---|---:|---:|
| First Apply | 196.47 / 186.57 | 200.60 / 183.95 |
| Unchanged | 126.68 / 124.32 | 148.16 / 131.52 |
| Road locality | 127.75 / 123.53 | 147.13 / 131.06 |
| Rejection | 34.95 / 30.11 | 43.90 / 35.95 |
| Clean rebuild | 196.03 / 193.09 | 192.84 / 177.24 |

At execution, all eight Check suites and seven Matrix checks passed.
Both refusals rolled back. Canonical identities, projection hashes and
restored authority matched across 17 scopes and 3,101 files. Rebuilt
actor package IDs can vary. Byte comparisons used unchanged packages.
These runs consumed immutable canonical inputs. See
[receipt status](#evidence-lifetime-and-production-scope) before reuse.

## Saved map lifetime

Batching the static refinement audit on distinct unchanged maps reduced
two serial calls from 51.11 to 28.92 s and 37.58 to 24.81 s. Individual
reports matched byte for byte. This route sits outside immutable Matrix.

A disposable multi-map builder probe ran Kazan, Manhattan, Kazan.
Batching looked faster (231.76 to 50.90 s and 109.27 to 40.25 s).
The reduced project had discovery warnings. After removing one section
per city, the batch exited successfully but saw 314, 317 and 314 prior
sections, built three and left an extra file. A fresh reader saw all
315 Kazan sections after the two distinct repairs. Separately, a
pinned package blocked fixture unload and cached registry state returned
a missing external actor. Direct disk checks and targeted refresh
removed the stale descriptor. Clearing memory alone did not establish
a fresh disk view.

## Geographic edits

In a two-cell TestData fixture a 5 m height change within 1 m of the
target changed one source actor. Three sections rebuilt, three were
reused and the roads halo dirtied both cells. Building bytes matched.
Incremental took 89.58 s versus 84.91 s for the same input on an empty
target. In the complete lifecycle, unchanged Apply took 92.430 s despite
reusing all six sections. Only 17.91 s was commandlet execution.
A river width of 14 m changed both Terrain inputs. Incremental and
clean runs took 93.446 and 94.653 s, rebuilt all six sections and matched
on compile identity, six-layer semantics and 8,128 samples in both
visual variants. Rollback, deletion and restoration passed. These small
edits established locality without demonstrating a wall-time gain.

All 30 Matrix commandlets had started interactive definition watching.
Restricting that startup to the editor reduced mean time before commandlet
execution from 20.29 to 15.51 s across two paired Kazan reads. Mean
execution stayed at 16.16 and 16.15 s. Both reports matched. Explicit
discovery retained six types and refused an unknown type. Sharing Zen
alone showed no net saving.

## Offline overlap

Compiler and validation took 205.01 s serially and 142.32 s together
for 347 and 262 tests. Each ran more slowly under contention. In a
later pair with 347 compiler, 263 validation and 395 lifecycle cases,
overlapping lifecycle with the first two cut wall time from 288.68 to
157.34 s (45.5%). Private Git and profile fixtures kept simultaneous
tests out of shared inputs. Mid-run source changes, missing or duplicate
suite records and child failures refused. All children finished before
the exclusive twin and native runs.

## Exact Terrain verification

Two independent constructions of the 883-face input took 15.92 and
15.34 s before the exact affine verifier change, 4.90 and 4.76 s
afterward. The separating-edge control avoided one of four clips with
identical contact heights and work counts. All 4,000 comparisons matched
certificates or refusal reasons, including 1,873 refusals. The verifier
identity advanced. The two native storage tests fell from 14.36 to
4.28 s and 14.78 to 4.65 s. Neither city selected the optional basin
path at the time.

## Twin shader waits

Only the synthetic twin's Apply and fresh Verify used
`-forceAllowShaderCompilerJobCache`. Both kept D3D12 SM6 and their
compilation waits. Combined commandlet bodies fell from 18.57 to 2.97 s
(84%). Three saved projections matched. The entire twin rose from
105.14 to 115.95 s in these Checks. Deferred shader work limits this
result to saved state. Appearance and cook require separate proof.

## Validation workers and schemas

Two validation workers ran independent modules alongside parent archive
tests. Concurrent Windows process containment tests missed readiness
deadlines. Parent-only probes retained real descendant cleanup, sentinel
survival and failure checks. The final validation suite took 100.25 s
against 168.84 s previously. Ordered discovery and execution matched.

Reusing checks for identical schema text cut 11 gangway tests from
79.81 to 18.22 s. Invalid documents and changed, invalid or missing
schemas still refused through both resolution routes. Shared input
classification and hashing averaged 3.16 then 2.33 s for the same 1,717
paths and digest. All 8,585 path classifications agreed.

## Final development Check

| Dec 17 Check UTC | Change measured | Elapsed |
|---|---|---:|
| 11:25:28 | Offline overlap | 413.52 |
| 12:49:37 | Exact affine checks | 379.39 |
| 13:16:36 | Twin shader jobs | 449.92 |
| 13:51:17 | Validation and input checks | 423.31 |
| 14:30:07 | Native discovery and lifecycle grouping | 344.55 |

| Last two runs | Before | After |
|---|---:|---:|
| Compiler (concurrent) | 113.22 | 98.11 |
| Validation (concurrent) | 100.25 | 90.38 |
| Lifecycle (concurrent) | 150.11 | 112.44 |
| Twin | 110.02 | 112.11 |
| Native including build | 125.13 | 88.73 |

The 78.76 s difference (18.6%) includes host variation. Separate controls
isolated the following costs.

- Insights attributed 11.817 s to 448 Python collection callbacks.
  The same cold rendered runner took 99.0 s stock, 85.2 s without
  embedded Python and 83.7 s with local worker discovery too. UE still
  ran 449 native collections. The readiness-to-discovery gap fell from
  5.032 to 0.028 s. All 156 starts and completions, 29 normalized reload
  reports and warning counts by category matched.
- Four, five, five and four hidden lifecycle workers took 115.48, 100.93,
  108.18 and 139.35 s alongside both Python suites. Only the first run
  repeated catalog reads. All 44 files and 397 cases matched including
  multiplicities. Five groups retained real lock, interruption and recovery
  coverage. Six groups had missed a Windows startup deadline. A separate
  directory creation trial saved only 8.57 ms per fixture and was dropped.

The consumer accepted `check:common:20261217T143007Z` with eight suites.
The 1,261 tests comprised 12 environment, 10 architecture, 76 source,
346 compiler, 264 validation, 397 lifecycle and 156 native cases. All
three twin projections matched byte for byte. All 220 TestData Content
and Data files retained their paths and hashes. The D3D12 SM6 runner
took 86.1 s, above its 60 s advisory and inside its 360 s timeout.
Further tuning needs a measured regression or a cheaper way to preserve
the same proof.

## Evidence lifetime and production scope

The original baseline receipt expired. The last paired Matrix also lost
its own Check file. Its loader refused with `common_checks_evidence_changed`.
The final development Check passed separately. The [receipt contract](../../tools/World/EndToEndValidation/README.md#execution-and-evidence)
requires the original matching evidence.

At the Dec 17 handoff, the cumulative comparison from `6097ea40a2`
through `54ecb62fd3` covered 167 paths and selected the full
`kazan_territory_v1` Matrix, with no L3 candidates or L4 requirement.
For the next producing change, [replan](world_pipeline_layers.md#fresh-agent-route)
from that base unless a subsequent acceptance covers the interval.
The optimization work left both cities enrolled. It established no
new production, package, Shipping or frame-time acceptance.
