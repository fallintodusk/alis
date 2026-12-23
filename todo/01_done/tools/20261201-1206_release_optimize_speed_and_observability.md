# Batch release inputs and expose preparation progress

**Done for batching, orchestration and diagnostics.** The
[ALIS 3.0.0 release](../build/00_release_3.0.0.md) used the
updated preparation workflow. The release was confirmed complete on 2026-12-07.
Measuring repeatable time savings and reduced file reads remains in the
release backlog. Advisory gameplay benchmarks do not settle either question.

## What changed

- [Input preparation](../../../scripts/ue/package/prepare_release_inputs.ps1)
  batches overlapping asset requests. The [workspace helper](../../../scripts/ue/package/isolated_source_workspace.ps1)
  checks each required path before combining Git LFS checkout scopes. It
  retains payload verification and the fetch retry.
- [Focused preflight](../../../scripts/ue/package/run_release_preflight.ps1)
  runs two independent assembly tests together. Other checks stay sequential.
- The [release coordinator](../../../scripts/ue/package/release.ps1) checks
  the pinned World Python host before expensive work and defaults to the
  current commit. [Make](../../../Makefile) keeps signing enabled by default.
  Fresh preparation pauses for review before signing.
- [Release diagnostics](../../../scripts/ue/package/README.md#preparation-preflight-and-failure-triage)
  show stage durations, live game log paths and progress every 30 seconds
  during game waits. Failed attempts retain the stage and diagnostic excerpts.

## 3.0.0 timing evidence

The local release journal for source `b9198565c8` recorded the following times
on 2026-12-01. The preparation attempt ended at `review_pending`.

| Stage | Elapsed |
|---|---:|
| Public release inputs | 2,215.8 s |
| Player candidate validation | 865.8 s |
| Workspace assembly | 55.6 s |
| Manifest verification | 2.0 s |
| **Total to review, including overhead** | **3,147.5 s** |

The public input time includes 178.5 s for asset checkout and verification.
Both cities ran Development correctness and Shipping gameplay checks. The
run skipped Development performance benchmarking and the repeat developer
install. A separate attempt on 2026-12-02 took 124.6 s to resume, verify
and sign the release.

The [two assembly tests](../../../scripts/ue/package/run_release_preflight.ps1#L108-L112)
took 64.62 s serially and 63.57 s in parallel in one comparison.
The earlier full preparation attempt failed before review, so
there is no comparable end-to-end baseline. The timings document the work
completed without establishing a reproducible speedup.
