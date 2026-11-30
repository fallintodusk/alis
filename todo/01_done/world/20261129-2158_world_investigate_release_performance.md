# Trace release performance and preserve visual references

**Status:** DONE - bounded investigation complete. No renderer change selected.

- **Scope** Packaged Kazan and Manhattan presentation and render-thread performance.
- **Stable documentation owners** [World Partition verification](../../../Plugins/World/ProjectWorld/docs/world_partition.md#editor-workflow-and-verification), [daylight verification](../../../Plugins/World/ProjectWorld/docs/daylight_composition.md), and [World visual evidence](../../../tools/World/VisualVerification/README.md).

## Outcome and reopening

The retained Development build from source `9d76995268` passed the latest
Manhattan route at 14.48 ms p95. Kazan measured 17.72 ms against 16.67 ms.
Both passed gameplay, collision and streaming checks. Several Kazan hitches
followed a graphics-queue wait. Ordinary slow frames showed more CPU-side
render work across several blocks. Stationary controls varied even with
zero cell transitions, and the controlled CPU load did not reproduce the
slowdown. HZB and extra query buffering did not qualify as improvements.

The operator's Shipping walkthrough owns the remaining playability review.
Reopen only for a repeatable slowdown under comparable conditions or a
specific player repro. Follow [release performance triage](../../../scripts/ue/package/README.md#triage-a-packaged-performance-miss)
and the existing [World profiling method](../../../Plugins/World/ProjectWorld/docs/world_partition.md#runtime-and-performance-acceptance).

## Contents

- [Authority](#authority-register)
- [Evidence](#verified-evidence)
- [Query-buffer comparison](#query-buffer-comparison)
- [Windows scheduling evidence](#windows-scheduling-evidence)
- [Untraced default replays](#untraced-default-replays)
- [Offscreen presentation](#offscreen-presentation)
- [Graphics queue growth](#graphics-queue-growth)
- [Typical frame cost by route section](#typical-frame-cost-by-route-section)
- [Lossless scheduling and both-city controls](#lossless-scheduling-and-both-city-controls)
- [Stationary Kazan control](#stationary-kazan-control)
- [Completed checks](#implementation-tasks)

## Goal

Explain what causes the packaged frame-time tail, identify any release change that worsened it, and improve it while retaining the approved visual quality. Provide reproducible pictures that show each city's appearance and the surface detail players see.

## Authority register

### Operator decisions

- **D1:** Investigate the possible performance regression with Unreal Insights and check for missed causes.
  - Effect: collect trace and matched runtime evidence before proposing a production setting.
  - Reason: establish what introduced the slowdown.
  - Date/source: 2026-11-29 operator request.
- **D2:** Create reference pictures at different angles, including precise materials and textures and morning, daytime, evening, and night.
  - Effect: verify appearance alongside performance.
  - Reason: not stated.
  - Date/source: 2026-11-29 operator request.
- **D3:** Try improvements using commands during investigation.
  - Effect: use reversible process-local diagnostics.
  - Reason: not stated.
  - Date/source: 2026-11-29 operator request.

- **D4:** Execute the process-local HZB experiment with the visibility scheduler held at `1`.
  - Effect: compare A/B/A in both cities with in-run host samples, use separate Insights traces to verify the occlusion path, and compare the player views. Production adoption and R5 remain separate checkpoints.
  - Reason: check whether switching primitive occlusion reduces the observed synchronization stalls while preserving appearance and gameplay.
  - Date/source: 2026-11-30 operator approval.

- **D5:** Run a targeted packaged Kazan capture with the current occlusion default.
  - Effect: follow reproduced slow frames through Unreal task, rendering and GPU timing. Use OS scheduling or PIX evidence where available. Production settings remain at the accepted defaults.
  - Reason: identify what holds up the current release path.
  - Date/source: 2026-11-30 operator approval of the capture.
- **D6:** Execute the dependency-first follow-up.
  - Effect: reanalyse D5, collect one targeted capture for the missing submission link, and run the supported reversible comparison. Durable settings and frozen R5 remain separate.
  - Reason: verify the bottleneck before changing renderer settings.
  - Date/source: 2026-11-30 operator request to implement the updated TODO.
- **D7:** Continue with Windows scheduling tools and install missing tooling if needed.
  - Effect: use a scoped elevated recording with the retained packaged route. Keep renderer defaults and the R5 gate fixed.
  - Reason: distinguish actual CPU work from Windows scheduling and synchronization delays.
  - Date/source: 2026-11-30 operator request to continue after the dependency follow-up.
- **D8:** Repeat untraced measurements with the current defaults and compare GPU workloads for recurring hitches.
  - Effect: measure the retained payload without renderer overrides. Use existing GPU traces first and qualify any release through the frozen R5 route.
  - Reason: determine whether the defaults are sufficient for release and isolate the remaining frame-time tail.
  - Date/source: 2026-11-30 operator request to implement the reviewed follow-up.
- **D9:** Check whether offscreen rendering changes the performance measurements.
  - Effect: compare presentation paths in isolation and identify the appropriate player measurement route. Preserve the existing frame budget and complete frame samples.
  - Reason: identify any benchmark-induced graphics backlog before changing rendering behavior.
  - Date/source: 2026-11-30 operator request after the offscreen review.
- **D10:** Follow queue growth before the known hitches and verify the dependency that releases each wait.
  - Effect: reanalyse the retained Unreal and Windows traces before another runtime experiment.
  - Date/source: 2026-11-30 operator request to start the queue investigation.
- **D11:** Measure typical execution cost by block on the same PC.
  - Effect: run two unchanged 1440p controls, compare complete matched route sections, and profile the sustained cost with one separate diagnostic trace.
  - Date/source: 2026-11-30 operator request to prioritise ordinary frame cost over individual hitches.
- **D12:** Complete the same-PC scheduling proof and verify both city routes.
  - Effect: bind the packaged Unreal trace to lossless Windows CPU events and run separate untraced controls with the current renderer settings.
  - Date/source: 2026-11-30 operator request to execute the remaining diagnostic tests.
- **D13:** Compare frame cost at a fixed view on the same PC.
  - Effect: use the retained package's native stationary centre measurement and apply a bounded diagnostic CPU load in one of three runs.
  - Date/source: 2026-11-30 operator approval of the fixed-scene Kazan comparison.
- **D14:** Close the investigation and review remaining performance during operator playtesting.
  - Effect: record the measured miss and its evidence. A fresh R5 run is outside this handoff.
  - Date/source: 2026-11-30 operator instruction to close the todo without R5.

### Working assumptions

- **A1 [ACTIVE]:** Start with the worse Kazan route and use Manhattan for transfer verification after a credible improvement. Keep the established 1440p High D3D12 envelope and the existing release budget.
- **A2 [ACTIVE]:** Matched daypart aerial views and daytime/midnight street views cover overall appearance. Three tighter material witnesses cover asphalt, concrete, and water. Keep actual viewport and diagnostic SceneCapture evidence identified by their renderer.

## Non-goals

New capture infrastructure, geography regeneration, broad rendering retuning, performance waivers, release signing, and publication.

## Verified evidence

- R5 recorded pooled Frame/Render/GPU p95 of **23.95/23.92/11.30 ms** for Kazan and **18.77/18.78/9.93 ms** for Manhattan. Both cities had zero streaming failures. See the [Development acceptance owner](../../../scripts/ue/world/test/performance/run_kazan_playable_tour.ps1) and scratch operation `bff3166f7ee543eab21595567c2313c1`.
- The earlier frozen Kazan candidate at `9e9305e16a` had **25.23/25.23/10.95 ms** pooled. This symptom predates the later visual flock, outdoor ambience, and final distance-haze settings. The historical comparison leaves the incremental cost of each change unverified.
- The retained Development payload replayed Kazan at 1440p High with the clock held at 12:00 Kazan local time and zero streaming failures. Its traced run reported **19.38/19.33/10.36 ms** Frame/Render/GPU p95. The detailed trace adds overhead, so the untraced control owns absolute comparisons.
- Installed Unreal Insights successfully exported CPU timing after opening the trace in viewer mode with `-AutoQuit -ExecOnAnalysisCompleteCmd="@=<response-file>"`. The `-NoUI` attempts ended before export. Keep the effective trace and response arguments for replay.
- In the UE 5.8.3 render-thread export from trace seconds 35-155, the worst frame took **62.72 ms**, including **53.07 ms** in `WaitForVisibilityTasks`. Eight of the ten worst frames spent at least 23 ms there. In the two longest frames, the corresponding visibility workers spent **53.39 ms** and **42.09 ms** inside `WaitForLastOcclusionQuery`'s `RHIGetRenderQueryResult(..., true)` scope. The worker exports overlap the render waits and finish within 0.2 ms of them. This identifies the hardware-query synchronization stall in those frames. Its frequency on a quiet host and the reason the query was late need separate proof. The slowest 5% also includes frames with little visibility waiting.
- 12 native player-viewport PNGs use the same retained Development payload and normal loading path, with matched morning, noon, evening, and midnight aerial angles per city plus road-level noon and midnight views. Three fixed-view noon images show Kazan asphalt, concrete, and river in a diagnostic SceneCapture. The raw images, pose/time and hash receipts, and contact sheets are under `tmp/release/3.0.0/reference/20261129/`. The frame-time run was separate from these captures.
- The earlier unsigned run accepted the Shipping player package with inconclusive performance. Its separate public source validation stopped on the release checklist. That packaging failure is outside D1-D3.

### Command comparison

Each untraced run used the full Kazan route, the same frozen UTC, and the same payload. The log confirmed the value set through `-ExecCmds`. Gameplay and streaming passed in all arms.

| Arm | `r.Visibility.TaskSchedule` | Frame p95 / p99 (ms) | Render / GPU p95 (ms) | Host CPU before / after |
| --- | ---: | ---: | ---: | ---: |
| A1 | 1 | 17.39 / 21.81 | 17.36 / 9.28 | 35.3% / 19.7% |
| B | 0 | 12.54 / 15.29 | 12.51 / 9.41 | 10.3% / 9.0% |
| A2 | 1 | 13.08 / 16.28 | 13.08 / 9.34 | 5.7% / 4.0% |
| Earlier retained build | 1 | 12.63 / 16.53 | 12.62 / 9.48 | 6.0% / 1.0% |
| HZB candidate, `r.HZBOcclusion 1` | 1 | 12.89 / 14.39 | 9.07 / 9.34 | 9.7% / 9.3% |

The default itself recovered 4.31 ms between controls. The test leaves a possible 0.54 ms benefit to verify under repeatable load. The prior build and current A2 used the same runtime profile identity and each passed on the quieter host. Their 0.45 ms p95 difference, with current p99 slightly lower, is insufficient to assign a release-content regression. Retain the default `1`. To repeat manually in the console, query `r.Visibility.TaskSchedule`, try `r.Visibility.TaskSchedule 0`, and restore the recorded value, normally `r.Visibility.TaskSchedule 1`. These commands are diagnostic.

The initial Kazan HZB pass recorded zero frames above 25 ms out of 15,167 samples. The quieter default control recorded nine out of 16,275. Both passed gameplay and streaming. That single comparison motivated D4. Use `r.HZBOcclusion 1` to replay the isolated trial and restore the prior value afterward. The tested Windows default is `0`.

### Isolated HZB experiment

Use the retained Development payload `9af73e07a3e0` from source `9d76995268` and the existing playable routes. All arms use D3D12 at 2560 x 1440 High with time fixed at local noon, independent process state, and console readback for HZB and the scheduler. Sample CPU load and the game's active GPU engine during each route. Use scratch `tmp/release/3.0.0/reference/20261130-hzb/` for logs, raw samples, and captures.

| Route / arm | Frame p95 / p99 (ms) | Render / GPU p95 (ms) | Frames >25 ms / total | Other CPU p50 / p95 |
| --- | ---: | ---: | ---: | ---: |
| Kazan A1 | 17.67 / 23.47 | 17.62 / 10.45 | 82 / 13,458 | 17.8% / 34.6% |
| Kazan B (HZB) | 16.33 / 19.36 | 11.36 / 10.01 | 16 / 12,728 | 15.4% / 27.7% |
| Kazan A2 | 15.31 / 19.23 | 15.26 / 10.42 | 27 / 14,131 | 17.6% / 33.1% |
| Manhattan A1 | 17.15 / 21.81 | 17.11 / 9.56 | 45 / 14,927 | 17.0% / 39.7% |
| Manhattan B (HZB) | 16.12 / 19.33 | 11.24 / 9.74 | 10 / 13,866 | 13.1% / 18.8% |
| Manhattan A2 | 14.70 / 17.19 | 14.65 / 9.64 | 10 / 15,196 | 14.5% / 24.1% |

All six arms passed gameplay, collision, and centre-cell unload/reload, with zero streaming failures. The first control in each city missed the raw 16.67 ms diagnostic gate. Both HZB arms passed and lowered Render p95 against both controls. Both repeat controls had lower Frame p95 and p99 than HZB. Kazan HZB reduced the fraction of frames above 25 ms against both controls. Manhattan HZB and its repeat control each recorded 10 such frames, with different sample counts.

The background CPU estimate was lower in both candidate arms, especially at p95. The sampled GPU engine with the most game work recorded zero outside utilization at p95 in all six arms. That counter covers the sampled engine only. These runs demonstrate the host variance and a repeatable render-time signal. The net frame-time benefit remains unqualified.

#### Native trace and player views

A separate Kazan trace pair used the same route definition and launch settings with `-trace=cpu,frame,gpu,bookmark -statnamedevents`. Installed Unreal Insights exported the 35-155 s window with the same timer filters in both arms. `BuildHZB` appeared in both. `SubmitHZB` and `STAT_MapHZBResults` appeared only with HZB.

| Timer | Hardware queries | HZB |
| --- | ---: | ---: |
| `GPUBound_WaitingForGPUForOcclusionQueries_SeeGPUTrack` | 7,039 calls, 834 over 5 ms, 65.55 ms max | 0 calls |
| `WaitForVisibilityTasks` | 635 over 5 ms, 65.10 ms max | 0 over 5 ms, 0.07 ms max |
| `STAT_MapHZBResults` | 0 calls | 9,355 calls, 5.39 ms p95, 11.78 ms max |

The HZB path removed the measured hardware-query wait and introduced depth-result readback. Both traced processes passed correctness and missed the raw frame-time gate. The untraced series owns performance comparison. The cause of late hardware results and the remaining frame-time tail are open.

Eight matched player-viewport images showed no visible missing geometry, surface-detail loss, or night-readability regression in the sampled aerial day/evening and street-level day/night views. Both native tours exercised ordinary 120 m/s flight, turning, collision and centre-cell reload. In-motion visual acceptance across rapid turns and 600 m/s boosted flight remains open for any future adoption.

#### HZB accounting and the full route

UE's `ChartCreation.cpp` reads `GRenderThreadTime`, and `SlateRHIRenderer.cpp` subtracts idle time that includes `FHZBOcclusionTester::MapResults`. The full-frame metric uses `TrueDeltaSeconds`. The untraced CSVs show roughly 4 ms median HZB query idle in both cities. In Kazan, adding that wait to the corresponding render sample before computing p95 gives 16.35 ms against 11.45 ms for the render counter and 16.40 ms for the full-frame CSV counter.

Aligning the trace with the chart samples showed hardware queries versus HZB at **18.38 / 16.65 ms** Frame p95 in the original 35-155 s window and **14.54 / 23.25 ms** on the final return and descent. The worst HZB return frame overlapped **13.80 ms** in `STAT_RHIMETHOD_MapStagingSurface_Flush`. The original window and the render counter both overstated the full-route benefit. See `frame-attribution/` in the diagnostic root above.

### Current-default hitch follow-up

The D5 packaged 1440p High Kazan replay read back `r.HZBOcclusion=0` and `r.Visibility.TaskSchedule=1` with `Task`, `Gpu`, `RenderCommands` and `RHICommands` enabled. Gameplay and centre-cell unload/reload passed with zero streaming failures. The trace aligned with 12,226 route samples within 0.024 ms p95. See `default-hitch-trace-kazan-a/causal-windows.json`, `query-window.csv`, and `worst-window.csv` in the diagnostic root above.

| Witness | Measured path | Open dependency |
| --- | --- | --- |
| Frame 8817 at 128.435 s, 27.74 ms | Worker waited 18.13 ms in D3D12 `SyncPoint_Wait` inside the occlusion query read. Render waited 17.88 ms for visibility and resumed 0.20 ms after the worker. | Which submission or scheduling delay made that query batch finish late. |
| Frame 8614 at 125.919 s, 56.13 ms | Game thread spent 16.56 ms at the pre-physics task-group barrier and 33.04 ms in frame sync. The overlapping `WaitForVisibilityTasks` scope was 0.003 ms. | Which pre-physics task and which earlier or pipelined event released the two game-thread waits. |

An overlapping render frame spent **26.82 ms** in `OcclusionSubmittedFence Wait` (`125.953783-125.980606 s`). This CPU-side RHI submission fence completed **5.47 ms after** frame 8614's game-thread frame sync ended. Its completion could not directly release that wait. Overlapping Water, Nanite and RHI scopes are leads for checking the submission path.

Two of 160 frames above 25 ms met the strict query-chain screen in this run. The screen required at least 5 ms of overlap between the query and visibility waits, their ends within 1 ms, and at least 3 ms of frame sync overlapping the visibility wait. This count measures that signature in a traced run.

`ContextSwitch` was denied by Windows. WPR's CPU profile also failed with policy error `0xc5585011`. Full `RenderTrace` crashed the installed 5.8.3 viewer in `ProcessFinalizeTranslateJob`. Reopening with `-DisablePlugins=RenderTraceInsights` recovered the standard CPU and GPU tracks. A reduced RenderTrace preset opened with missing RHI context links. The timer CSVs establish timing and overlap. The dependency follow-up used the native analyzer's event API for task and queue identities.

### Dependency follow-up

The native UE 5.8.3 analyzer read task transitions, wait IDs, and queue events from the retained D5 trace. Timing Insights exports tied the IDs to exact CPU scopes. Evidence is under `dependency-review/` in the diagnostic root.

| Witness | Dependency established | Open link |
| --- | --- | --- |
| Frame 8614 pre-physics | Task `6774514` waited on Mass cleanup `6774753`, released when worker `6774537` finished its `MassProcessingQueue Async Runner Task` at 125.936331 s. `Oversubscription` spans 14.48 ms inside the runner. Three processor tasks had already completed by 125.922291 s. Smooth frame 8607's runner finished in 0.41 ms. | What prolonged the queue-change wait. The source loop calls `YieldThread()` and the capture has no Windows scheduling evidence. |
| Frame 8614 frame sync | The short render-thread fence completed at 125.943948 s. The long wait ended on older RHI fence task `6773722` at 125.975121 s via RHI event `6774466` and waiter `6775116`. The RHI thread also waited on translation task `6774587`, which took 21.59 ms and ran a 19.65 ms CPU indirect-draw scope inside Single Layer Water. Smooth frame 8607's sync ended on a render-thread fence. | The trace links the translation task to an RHI task wait. The older frame-sync fence has a distinct prerequisite chain, and the source of the long CPU interval is unresolved. |
| Frame 8817 query | The worker awaited D3D12 event `6935207`, released by the RHI interrupt thread at 128.453505 s. Visibility resumed after task event `6935469`. The game-thread frame wait ended at render fence `6934987`. Frame 8813's frame sync also used a render-thread fence with a shorter wait. | D5 lacks the native submission events needed to bind the query completion to its GPU payload. |

One packaged replay of the same payload and route added `RenderTrace`, restricted to `RHISubmission`, and `ThreadIdleScope`. Channel readback and the payload digest matched. The route passed gameplay, interaction and streaming with zero streaming failures and 14,368 frame samples. Traced Frame p95/p99 was **15.17/18.91 ms**. The largest Mass/translation hitch did not recur. See `dependency-handoff-trace-kazan-a/`.

Frame 10178 (41.79 ms versus 8.89 ms for frame 10177) reproduced the occlusion hitch. The `GPUOcclusion` worker wait began at 129.294777 s on event `7992149`. D3D12 submitted the query payload on the graphics queue at 129.295814 s and queued fence signal `214935` at 129.295863 s on the CPU submission thread. The payload began GPU work at 129.328318 s, reached the GPU fence at about 129.328390 s, and was retired by the interrupt thread at 129.328508 s. Task `7992149` completed on that same interrupt thread 0.013 ms later. The graphics queue recorded 25.14 ms of earlier work in the preceding 32.50 ms submission-to-execution interval. The query payload took about 0.072 ms from GPU start to the resolved fence. An extra query-buffer frame is a testable mitigation for this signature.

### Query-buffer comparison

Ran one untraced Kazan A/B/A on the same frozen Development payload, 1440p High and local noon. Each process read back the intended `r.NumBufferedOcclusionQueries`, `r.HZBOcclusion=0`, and `r.Visibility.TaskSchedule=1`. All three preserved gameplay, collision, interaction and the centre-cell unload/reload cycle with zero streaming failures. All three missed the 16.67 ms raw frame-time gate.

| Arm | Frame p95 / p99 (ms) | GPU p95 (ms) | Frames >25 ms / total | Other host CPU p50 / p95 |
| --- | ---: | ---: | ---: | ---: |
| A1 - 1 buffer | 19.24 / 24.18 | 10.81 | 98 / 11,757 | 16.8% / 39.3% |
| B - 2 buffers | 26.56 / 34.32 | 11.22 | 655 / 9,526 | 34.0% / 57.4% |
| A2 - 1 buffer | 24.44 / 32.24 | 10.79 | 447 / 10,432 | 27.9% / 43.5% |

The raw CSV route markers and frame times matched the product samples within 0.036 ms p95 across all arms. `Exclusive/RenderThread/EventWait/Visibility` exceeded 10 ms on 114 and 120 frames in A1 and A2. B omitted that counter, consistent with less recorded blocking in that scope. B also showed 73 pre-physics wait samples above 5 ms under higher other-host CPU load. The unequal load prevents attributing the frame-time differences to query buffering. Keep one buffer. Scratch receipts are under `buffered-query-benchmark-kazan-*/` with `dependency-review/buffer-study.json` for the joined view.

### Windows scheduling evidence

Windows Performance Toolkit was available locally with WPR, WPA, WPAExporter and GPUView. The installed WPR reproduced error `0xc5585011` under the standard account. A one-time elevated `CPU.light` smoke capture saved valid `CSwitch` and `ReadyThread` records with zero lost events. The elevated recorder is separate from the standard-account game process.

The paired `CPU.light` plus `GPU.light` replay passed gameplay and streaming and measured 22.89 ms traced Frame p95. Its 17.86 GB ETL lost 761,164 events. Use the retained Unreal trace for task and fence evidence from this run. The replacement removed the WPR GPU profile and kept Unreal's native GPU and D3D12 submission events.

The 32.505 ms submission-to-execution interval from D6 contains 25.139 ms of recorded graphics work and 7.366 ms across 224 gaps, each at most 0.277 ms. The 0.072 ms measurement runs from the query payload's GPU start to its resolved fence timestamp. In the new Unreal trace, frame 7754's query waited 61.96 ms. Its graphics payload reached platform submission about 29.38 ms into the wait, then spent 32.07 ms waiting to begin GPU execution. The mix of pre-submit and post-submit delay varies across the witnesses.

The CPU-only replacement ETL was 1.69 GB with zero lost buffers or events. The packaged replay passed gameplay and streaming, with 14,274 samples at **15.35/19.90 ms** traced Frame p95/p99. Frame samples aligned with Unreal timing within 0.016 ms p95. The UE events and kernel scheduling events matched on the 10 MHz performance-counter clock and the game PID and OS thread IDs. The `xperf -a cswitch -thread -range` export independently measured 20 us of execution for the first query worker, consistent with the 20.9 us measure from the raw switch intervals.

| Frame / scope | Wall time (ms) | Running (ms) | Ready (ms) | Blocked (ms) |
| --- | ---: | ---: | ---: | ---: |
| 6742 - query worker | 55.487 | 0.021 | 0.006 | 55.460 |
| 6742 - RHI task wait | 51.327 | 0.005 | 0.007 | 51.315 |
| 6674 - query worker | 54.596 | 0.027 | 0.007 | 54.563 |
| 6674 - RHI task wait | 50.431 | 0.013 | 0.005 | 50.413 |

In these hitches, the workers were blocked until the RHI interrupt thread completed the graphics query. For frame 6742, task `5310362` matched graphics fence `143863`. The payload took 52.98 ms from platform submission to GPU start. Frame 6674 matched task `5257752` and fence `142492`. Its 53.47 ms interval included 41.86 ms of earlier graphics work and 11.60 ms across gaps of at most 0.47 ms. Nearby game frames 6741 and 6673 took 9.26 ms and 9.97 ms, compared with 64.02 ms and 65.16 ms for the hitch frames.

The largest Mass runner in the lossless capture was only 1.03 ms, of which 0.96 ms was ready time. The largest occlusion submission-fence wait was 1.61 ms. These observations leave the earlier 14.48 ms Mass queue wait and long CPU translation scope unclassified. Diagnostics are in `windows-scheduling/` and `windows-scheduling-cpu/`. The packaged proof receipts are in `windows-scheduler-trace-kazan-a/` and `windows-cpu-trace-kazan-a/`.

### Untraced default replays

Two Kazan 1440p High D3D12 replays used the byte-exact retained payload, the same route and the same fixed local-noon clock. Each read constructor values `r.HZBOcclusion=0`, `r.Visibility.TaskSchedule=1`, and `r.NumBufferedOcclusionQueries=1`. The trace status read back no active channels. Gameplay, collision and the centre-cell unload/reload passed with zero streaming failures.

| Run | Frame p95 / p99 (ms) | GPU p95 (ms) | Frames >25 ms / total | Stopped-game CPU p50 | In-run other CPU p50 / p95 | 16.67 ms gate |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| A1 | 16.51 / 21.03 | 10.44 | 46 / 13,918 | 19.9% | 12.6% / 38.2% | PASS |
| A2 | 19.43 / 24.45 | 10.70 | 102 / 12,614 | 15.0% | 15.9% / 47.3% | REJECTED |

The sampled game GPU engine had 0% other utilization at p95 in both runs. The host had more background CPU activity during A2 despite lower stopped-game CPU load. The two results give one passing diagnostic and one failure under different in-run load. Quiet-host repeatability is unverified. Render p95 rose from 16.49 to 19.43 ms. Render-thread visibility wait samples over 10 ms fell from 103 to 49, so that counter alone does not account for the worse p95. The CSV route samples aligned with FrameTime within 0.021 ms p95. See `unchanged-defaults-benchmark-kazan-*/` and `gpu-backlog-review/unchanged-defaults.json` in the diagnostic root.

### Earlier work on the graphics queue

Matched the two D7 long query payloads to graphics-queue breadcrumb timings. For each, the roughly 53 ms submit-to-GPU-start window covered four complete graphics frames and two partial ones. The eight complete frame scopes lasted 10.55-11.95 ms each. Some work was submitted 48 ms before the query. Across the two windows, the largest recurring scene scope totals per window were Volumetric Cloud (9.88-10.79 ms), post-processing (7.21-8.20 ms), and deferred lighting (6.69-7.65 ms). These totals span multiple frames on the same queue.

The nearby smooth frame 6743 (11.12 ms Game Frame) also waited for an occlusion result. Its task `5311118` matched graphics fence `143881` and the query started on the GPU after 1.33 ms. Its full GPU frame was 11.29 ms. The clouds, post-processing and deferred lighting scopes took 1.77, 1.35 and 1.35 ms in that frame, compared with 1.74-2.22, 1.23-1.76 and 1.31-1.71 ms in the eight complete queued frames. This identifies a backlog of ordinary scene work in the two spikes. The trace leaves the trigger for that queue growth open. GPUView remains conditional on a specific interval the native traces cannot explain. See `gpu-backlog-review/gpu-frame-comparison.json`.

### Offscreen presentation

Both untraced default receipts show `render_offscreen=true`, `vsync=0`, and `max_fps=0`. The shared route argument builder passes `-RenderOffScreen`, and the performance gate checks it before sampling. Replaying the retained payload with only that flag removed passed the product correctness route and returned `performance_start_invalid` with zero performance samples. The gate requires the flag to avoid monitor-size clamping at 2560x1440. The current primary monitor is 1920x1080.

Installed UE 5.8.3 Slate selects a texture-backed target offscreen and a native RHI viewport for visible rendering. The D3D12 end-drawing path can wait on viewport frame events for the visible case. `FFrameEndSync` retains render/RHI synchronization in the engine frame loop. This difference supports the queue hypothesis and does not by itself attribute the measured hitches to offscreen mode. Epic discusses the synchronization difference in the context of a separate offscreen memory issue. [Epic support report](https://forums.unrealengine.com/t/ue-5-8-memory-leak-with-renderoffscreen-and-uncapped-frame-rate/2743934/7)

The first disposable probe requested 1600x900 in both modes. Offscreen used that size and the visible game restored 1920x1080. Discarded the timing comparison because the realized resolutions differed. A second probe used 1920x1080 in both modes, the same retained Development payload, Kazan's warmed player spawn, fixed local noon, High settings and no frame cap. Included all complete Game Frames within trace seconds 20-37. The clock was bound before second 13 in all runs.

| Presentation | Complete frames | Frame p95 / p99 | Graphics submission-to-start p95 | Native D3D12 Present events |
| --- | ---: | ---: | ---: | ---: |
| Offscreen A1 | 1,337 | 16.03 / 18.50 ms | 5.87 ms | 0 |
| Visible B | 1,191 | 20.48 / 25.43 ms | 6.24 ms | 1,192 |
| Offscreen A2 | 1,301 | 16.65 / 22.70 ms | 6.04 ms | 0 |

The visible run used native presentation and had the slowest frame tail in this comparison. No arm reproduced the earlier long graphics-queue delay. Host CPU load varied across runs, and this traced spawn probe did not exercise the streamed flight route. It establishes the presentation paths and provides no evidence that offscreen inflated the earlier tour measurements. See the scratch export `offscreen-evidence/native1080-summary.json`.

Use intact frame durations. Filtering wait durations out of the old frames would omit time the measured pipeline spent waiting. If the long delay recurs and presentation remains in question, run the full route in both modes at actual 2560x1440 with repeated controls, comparable host load and unchanged frame-budget semantics. An alternate visible qualifier requires a 1440p-capable display and an explicit route change that retains actual viewport and gameplay validation.

### Graphics queue growth

Reanalysed the retained Kazan D7 trace at 87.760-89.340 s. For each witness, matched the D3D12 platform submission to the query payload and its graphics fence. Counted complete game-frame and graphics-frame scopes separately in the 150 ms before each hitch. The counts are independent observations in the same interval.

| Game frame | Game frame time | Median preceding game / graphics frame | Query submit to GPU start | Longest graphics submission gap after query submit |
| --- | ---: | ---: | ---: | ---: |
| 6674 | 65.16 ms | 10.42 / 12.89 ms | 53.47 ms | 45.19 ms |
| 6711 | 36.41 ms | 9.26 / 11.19 ms | 27.53 ms | 24.51 ms |
| 6742 | 64.02 ms | 9.44 / 11.20 ms | 52.98 ms | 50.74 ms |
| 6743, recovery | 11.12 ms | See adjacent hitch | 1.33 ms | 2.75 ms |

In the two severe cases, the median graphics submission-to-start delay in 10 ms bins climbed from 24.70 and 22.00 ms in the bin ending 150 ms before query submission to 52.84 and 54.46 ms in the bin ending at submission. Earlier submitted graphics work continued starting during the 45.19 and 50.74 ms submission gaps. In frame 6711 the same sequence ended at graphics fence `143250`, whose interrupt completed task `5286697`. The matched lossless Windows trace classified 28.434 of the worker's 28.458 ms scope as blocked, 0.019 ms as running and 0.005 ms as ready.

The capture shows repeated queue growth across ordinary frames followed by a pause in submissions while the GPU catches up. It does not establish why the producer outran the graphics queue in this portion of the route or whether this sequence accounts for the release p95 miss. GPUView remains relevant if a recurring gap in recorded GPU work needs system-level owner attribution. Scratch evidence is under `queue-growth/` in the diagnostic root.

### Typical frame cost by route section

Two untraced Kazan 1440p High runs used the same authenticated payload, route, clock and constructor settings as D8. Both passed gameplay and streaming. Native counters matched the product frame stream within 0.021 ms p95. Used the logged leg transitions to compare sections and kept every frame in the full-route metrics.

| Control | Frames | Frame mean / p50 / p95 | Game / Render / GPU mean | Frames above 16.67 ms |
| --- | ---: | ---: | ---: | ---: |
| D8 passing reference | 13,918 | 12.15 / 11.72 / 16.51 ms | 5.45 / 12.15 / 9.22 ms | 4.68% |
| D11 A1 | 12,391 | 13.52 / 12.67 / 20.47 ms | 6.25 / 13.51 / 9.44 ms | 12.62% |
| D11 A2 | 12,967 | 12.81 / 12.31 / 17.21 ms | 6.13 / 12.81 / 9.22 ms | 6.43% |

The extra wall time tracks the render path. The first quarter of the return leg averaged 17.54 ms in A1 and 12.07 ms in A2, with GPU means of 9.40 and 8.90 ms. The first half of the outbound leg was slower in A2 than in A1. A1's 17.54 ms section had 0.79 ms of mean visibility wait, compared with 1.06 ms in the faster A2 section. The location and magnitude of the slowdown varied across captures.

In that matched return section, the largest average CPU-side increases were the game-thread event wait (6.02 to 8.67 ms), the deferred renderer's broad `RenderOther` scope (4.54 to 6.72 ms) and render-graph resource collection (1.25 to 1.88 ms). The resource collection scope includes an explicit task wait in UE 5.8.3. CPU scopes measure elapsed time and can overlap across threads. They cannot distinguish execution, waiting and descheduling without the corresponding scheduler evidence.

Other host CPU activity had route medians of 21.5% and 22.4%, with sampled maxima of 60.4% and 34.8%. The two host samples in the first return quarter were 55-60% in A1 and 14% in A2. This is a correlation at the monitor's sampling resolution. The monitors recorded at least 20.8 GiB available physical memory and a peak of 4.45 GiB of local GPU memory against an approximately 11 GiB DXGI budget. Per-process scheduling or residency events are required to attribute a specific wait. See `typical-frame-analysis/route-blocks.json` in the diagnostic root.

The separate packaged trace missed at 19.63 ms frame p95 and passed gameplay and streaming. Native timing aligned with 11,323 product frame samples to 0.024 ms p95. For the scope averages, used the 11,290 complete frames inside the route with a 0.25 s margin at each end. Median waits were present across ordinary frames: RHI task wait 8.33 ms, game-thread frame sync 7.54 ms, and visibility wait 2.31 ms. These scopes overlap and include normal synchronization. On the graphics queue the largest measured named pass averages were clouds 2.22 ms, shadows 1.93 ms, Nanite 1.75 ms, and post-processing 1.62 ms. Named Lumen scopes averaged 0.93 ms on that queue. The pass times describe the traced workload; an isolated setting change would be needed to measure a feature's marginal cost.

The sustained variance points to the CPU-side render path, with several block timings increasing together. The exact split between executing, waiting within the renderer, and Windows scheduling remains open in those intervals. Use a CPU-only scheduler capture on the same route if a matching slow section recurs. Focus on the renderer and render-graph task prerequisites. Scratch native scope export summaries are in `typical-frame-analysis/trace-blocks.json`.

### Lossless scheduling and both-city controls

The paired packaged Kazan run used `CPU.light`, Unreal task and GPU tracing, and the retained 1440p High route. It measured 15.26 ms frame p95 and 10.22 ms GPU p95, with correct collision and zero streaming failures. The CPU trace lost zero events or buffers. The frame stream aligned with Unreal within 0.016 ms p95 across 14,760 product samples. Eight identical 10 MHz clock offsets and the game PID and Windows thread IDs bind both traces.

The outbound route quarter with the largest share of ordinary slow frames and at least 40 fast and slow samples contained 1,006 frames from 8-14 ms and 68 frames from 18-25 ms. Over the respective full game-frame time windows, Unreal and Windows measured:

| Mean observed time | Fast cohort | Slow cohort |
| --- | ---: | ---: |
| Game-frame wall time | 11.39 ms | 20.28 ms |
| Render thread executing | 9.17 ms | 16.87 ms |
| Render thread ready for a CPU core | 0.034 ms | 0.139 ms |
| Render thread blocked | 2.19 ms | 3.26 ms |
| Inside deferred rendering, render thread executing | 6.89 ms | 12.61 ms |
| Inside render-graph resource collection, render thread executing | 1.07 ms | 2.10 ms |
| Game thread blocked during frame sync | 5.95 ms | 10.48 ms |

These are concurrent samples over game-frame wall intervals. Scope times can overlap and the longer intervals can cover different amounts of pipelined work. The trace establishes that the render thread was mainly executing and that it spent little time ready for a core. System CPU use by process during the interval is available in the scratch report. The separate high-background-load D11 stretch was absent in this trace, so process attribution there remains open. [Windows CPU time semantics](https://learn.microsoft.com/en-us/windows-hardware/test/wpt/cpu-analysis)

Equal one-second windows in the same quarter confirm the difference per complete renderer call. Window medians were 10.73 and 15.74 ms. The render thread spent 6.25 and 11.28 ms executing per deferred-render call, respectively. Exclusive active time was spread across many scopes. The largest individual increases were `Scene` (0.35 ms), Nanite raster-pass setup (0.24 ms), and the CPU side of Lumen screen-probe gather (0.21 ms). GPU time averaged 8.90 vs. 9.71 ms and local memory was unchanged at 3,575 MiB in these two windows. Draw-call counts were similar and the slower window had more GPU-scene instances. This local comparison identifies the affected blocks while leaving per-scene workload and per-operation CPU throughput as separate hypotheses.

An independent `xperf` export confirmed total running time for five ALIS threads to within 0.0006 ms across the 16.99 s section. The largest Mass runner in this route was 3.98 ms. The earlier long Mass witness did not recur at its original magnitude.

The untraced Manhattan control measured 10.72 ms mean frame time, 14.48 ms frame p95 and 9.51 ms GPU p95 across 15,964 samples. Product checks passed, with terrain, road and building collision, collision slide and zero streaming failures. The same payload and route had earlier untraced controls of 17.15 and 14.70 ms p95. Scratch comparison and scheduler evidence are under `typical-frame-windows-scheduling/`.

The final untraced Kazan control averaged 13.47 ms per frame and measured 17.72 ms frame p95 and 10.76 ms GPU p95. Gameplay, collision and streaming passed, and the 16.67 ms performance gate rejected. Sampled other-host CPU median was 21.5% in the untraced run and approximately 10% in the paired traced run. The 15.26 ms traced run is supporting diagnostic evidence. The repeated untraced misses leave Kazan performance qualification open.

### Stationary Kazan control

The packaged [native steady route](../../../Plugins/World/ProjectWorld/docs/world_partition.md#runtime-and-performance-acceptance) collected 600 untraced frames per run at the same Kazan centre spawn after streaming completed. All runs used 1440p High, a frozen local-noon clock and the same default renderer settings. The gate recorded 51 loaded and activated cells, zero activation transitions and zero streaming failures in each sample.

| Run | Frame mean / p95 | Render-thread mean | GPU mean |
| --- | ---: | ---: | ---: |
| A1 | 13.17 / 19.55 ms | 13.17 ms | 9.11 ms |
| B, four disposable CPU workers | 11.78 / 14.72 ms | 11.78 ms | 9.29 ms |
| A2 | 12.92 / 16.71 ms | 12.91 ms | 9.40 ms |

The B workload held the equivalent of 3.99 logical CPUs from before game launch to after capture. Background activity outside the fixture was uncontrolled and the existing host monitor returned three coarse CPU samples per run. The faster B result supplies no evidence that this background load induced the slowdown. The same stationary centre can pass or miss, so movement and streaming transitions are unnecessary for the variance to appear. The centre has a different workload from the slow section of the moving flight. These results leave the cause of the flight miss open and do not select a renderer change. Scratch evidence is in `kazan-fixed-scene/comparison.json`.

## Current architecture and source of truth

- The [route argument owner](../../../scripts/ue/world/test/performance/project_world_product_route_arguments.ps1) and [performance envelope](../../../Plugins/World/ProjectWorld/Source/ProjectWorld/Private/Presentation/ProjectWorldPerformanceEnvelope.cpp) define the gameplay path and timing configuration.
- The [runtime clock controls](../../../Plugins/World/ProjectTime/Source/ProjectTimeDemoUI/Private/ProjectTimeRuntimeProof.cpp) supply the frozen diagnostic UTC. The [native main-viewport proof](../../../Plugins/World/ProjectWorld/Source/ProjectWorld/Private/Presentation/ProjectWorldGroundedNightProof.cpp) and [fixed-view proof](../../../Plugins/World/ProjectWorld/Source/ProjectWorld/Private/Presentation/ProjectWorldFixedViewGate.cpp) own the two image paths.
- UE 5.8.3 owns the visibility task schedule. ProjectLight owns gameplay lighting and haze. ProjectMaterial and ProjectTexture own the surface recipes and realized signals. Any persistent change belongs to its proved owner.

## Problem and root cause

Packaged 1440p High runs miss the frame budget under some conditions. The query hitch has a confirmed graphics-queue dependency. The heavier game-thread hitch reached two distinct waits, a Mass queue runner and an older RHI fence. The reason for the extended CPU intervals and the net benefit of extra buffering under comparable load remain open. The Windows default comes from UE's `SceneVisibility.cpp` (`GHZBOcclusion=0`). Repository occlusion overrides are for iOS.

## Decision

Retain the current Windows defaults based on the measured comparisons.

## Implementation tasks

- [X] Run both-city A/B/A and sample host contention while the tours run.
- [X] Verify primitive occlusion and query-wait changes with separate Kazan traces. Preserve the two traces, timer exports, and native receipts together.
- [X] Compare matching day/evening aerial and day/night street views from the main viewport.
- [X] Align the full HZB trace with the frame samples and account for the readback wait.
- [X] Capture the current-default Kazan route and record matched slow-frame evidence for D5.
- [X] Reanalyse the retained D5 trace with native Task and GPU events. Record dependency IDs, wait releases and nearby smooth controls.
- [X] Capture the missing query submission link once. Record the remaining Mass scheduling and earlier RHI translation evidence gap.
- [X] Run the query-buffer comparison after establishing the late GPU handoff. Retain the default after the contended A/B/A.
- [X] Verify elevated WPR access and match a lossless Windows CPU recording to Unreal task/fence evidence.
- [X] Run two untraced constructor-default controls on the same retained Kazan payload.
- [X] Identify the earlier graphics workloads for both known long query waits and compare complete GPU frames with the nearby smooth witness.
- [X] Confirm the offscreen launch contract and compare native presentation and graphics queue timing in a matched-resolution spawn probe.
- [X] Trace graphics queue growth and recovery across three hitches on the retained packaged route. Verify the additional worker wait against Windows scheduling.
- [X] Compare mean, median and p95 by route section on two same-PC controls. Record CPU, GPU, RAM and VRAM readbacks.
- [X] Measure named CPU waits and GPU pass costs on one separate trace of the same route.
- [X] Verify the same-PC ordinary-frame scheduling breakdown with a lossless Windows trace and run untraced controls in both cities.
- [X] Compare three stationary Kazan captures at the same position and clock to check whether movement or cell activation is required for the timing variance.

## Review record

### 2026-11-29 - Initial investigation

- D1-D3 recorded. Collected the retained payload trace, five untraced route comparisons, and 15 authenticated visual references. Retained the scheduler and selected HZB for further comparison.

### 2026-11-30 - HZB experiment

- D4 recorded. Ran six untraced tours, two traced tours and eight matched player-view captures on the same retained payload. Verified the active path, the wait change and the limits of the measured overall improvement. The experiment retains the existing default.

### 2026-11-30 - Current-default diagnosis

- D5 reproduced the query wait and a larger pre-physics/render-sync hitch. Recorded the full-route HZB accounting, Windows trace limitation, and evidence required to select a fix.
- Review put the retained D5 trace first. Recorded the overlapping RHI submission fence and the installed viewer's task-path and GPU timing limits. Native dependency inspection remains open.

### 2026-11-30 - Dependency follow-up and buffered queries

- D6 identified the Mass task, the older RHI frame fence and the graphics-queue wait. The submission-only trace passed the diagnostic route and reproduced the query hitch. The isolated buffer candidate remained unqualified in the untraced comparison. The final frozen-source R5 gate remains open.

### 2026-11-30 - Windows scheduling

- D7 cleared the WPR privilege issue using one-time elevation. The combined recording lost events and the CPU-only replacement retained every event. Two query workers and both corresponding RHI task waits were blocked through graphics completion. Traces established no production setting or project code change.

### 2026-11-30 - Default replays and GPU workload comparison

- D8 recorded one passing and one failing default replay under different in-run CPU load. Unreal GPU breadcrumbs showed multiple ordinary graphics frames queued before each known query hitch. Kept the constructor defaults and the existing release gate.

### 2026-11-30 - Offscreen comparison

- D9 verified the 1440p gate's visible-launch refusal and ran the diagnostic at a common realized 1920x1080 resolution. The hypothesis that offscreen mode inflated the earlier flight results remains unproven. Preserve the full frame samples and existing release gate.

### 2026-11-30 - Graphics queue growth

- D10 measured the rise in graphics submission latency before the two severe hitches, verified a third instance against its graphics fence and lossless scheduler data, and measured queue recovery. The cause of the release p95 miss remains open.

### 2026-11-30 - Typical frame costs

- D11 reproduced the miss in two unchanged same-PC replays. Measured a render-path increase during ordinary frames and recorded named CPU and GPU scope costs. Process-level attribution and final R5 remain open.

### 2026-11-30 - Lossless scheduling and both-city controls

- D12 matched ordinary slow and fast frames to lossless Windows scheduling. Verified a passing untraced Manhattan control and an untraced Kazan performance rejection. The tested ordinary slow frames spent most render-thread time executing. The earlier high-load window and final R5 remain open.

### 2026-11-30 - Stationary Kazan control

- D13 observed pass and miss on the same stationary centre path. The CPU-loaded arm passed. Background contention and the source of moving-flight variance remain unresolved. Keep the original release gate.
