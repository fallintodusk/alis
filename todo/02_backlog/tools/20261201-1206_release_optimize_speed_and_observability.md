# Improve release preparation speed and observability

**Status** REVIEW REQUIRED  
**Scope** Local `make release` and its release preflight  
**Stable documentation owner** [Package scripts](../../../scripts/ue/package/README.md)

## Contents

- [Goal and authority](#goal)
- [Evidence and ownership](#verified-evidence)
- [Recommended design and invariants](#decision)
- [Implementation and verification](#implementation-tasks)
- [Documentation, rollout, and review](#documentation-plan)

## Goal

Reduce the wall time to a reviewable release and shorten feedback from focused checks. During long runs, the operator can tell which stage is active, where child progress is written, how long completed stages took, and which stage failed.

## Authority register

### Operator decisions

| ID | Decision | Effect | Reason | Date/source |
|---|---|---|---|---|
| D1 | Optimize the speed of the release script. | The plan needs a measurable improvement on an existing route. | Not stated | 2026-12-01, release discussion |
| D2 | Extend logging for observability, with proper stages. | Provide visible progress at release handoffs and actionable failure evidence. | The terminal appeared idle after packaging. | 2026-12-01, release discussion |
| D3 | Keep the design simple and reuse duplicated code. | Prefer existing owners and consolidate duplicated launch or reporting behavior where it serves both callers. | Not stated | 2026-12-01, release discussion |
| D4 | Run quick tests in parallel. | Provide bounded overlap for independent focused checks. | Not stated | 2026-12-01, release discussion |
| D5 | Enable release signing by default. | Preserve the Make default and the existing checkpoint for fresh candidates. | Not stated | 2026-12-01, release discussion |
| D6 | Pick the last commit automatically. | A fresh release defaults to the current checkout's `HEAD`. The existing explicit commit assertion remains available. | Not stated | 2026-12-01, release discussion |

### Operator gates

The plan has no open blocking questions. Implementation requires approval of this todo.

### Working assumptions

- **A1 [ACTIVE]** Native Windows on one workstation is the target for the first implementation.
- **A2 [ACTIVE]** Improvement requires a comparable before/after elapsed-time measurement and a demonstrated reduction in repeated work. A percentage target needs a measured baseline for the changed stages.
- **A3 [ACTIVE]** One local diagnostic summary per attempt and links to the existing child logs provide sufficient operator visibility.

## Non-goals

Keep the existing release approval, signing, mirror, and publication sequence. Keep cross-commit candidate reuse, distributed orchestration, simultaneous city benchmarks, and continuous log forwarding outside this scope.

## Verified evidence

| Fact | Evidence |
|---|---|
| On 2026-12-01, the three Kazan Development processes spent 605 s in game and the three Manhattan processes spent 602 s in game. The two UAT `BuildCookRun` totals were 151.57 s and 147.09 s. The player machine gate produced an accepted composite at 11:37:40 Moscow time. These measurements cover an attempt that failed later during public-world preparation. | [Kazan run logs](../../../Saved/Validation/WorldRealization/playable-tour/f7c41402e4114aaf958256a48ab2e34d/development/) and [Manhattan run logs](../../../Saved/Validation/WorldRealization/manhattan-showcase/f2d269cc400a4a9ea11aa0fcefe27b18/) provide process open/close times. [Development UAT log](../../../Saved/Logs/package_release_20261201_110040.log), [Shipping UAT log](../../../Saved/Logs/package_release_20261201_112734.log), and [accepted composite](../../../Saved/Validation/WorldRealization/playable-tour/f7c41402e4114aaf958256a48ab2e34d/composite.json) provide stage and receipt evidence. These are local logs and may expire. |
| The public projection calls committed-input initialization for three overlapping groups. The workspace constructor initializes its seed paths, then preparation initializes the discovered inputs and finally `Content` and `Plugins`. Each initialization enumerates paths, runs LFS checkout, and verifies matching LFS hashes. Definition assets have an additional independent manifest hash check. | [Input coordinator](../../../scripts/ue/package/prepare_release_inputs.ps1), [workspace owner](../../../scripts/ue/package/isolated_source_workspace.ps1), and [definition asset contract](../../../scripts/ue/package/release_definition_assets.ps1). The asset release contract, its definition manifests, and the sampled vegetation producer descriptor are tracked, ordinary JSON according to `git ls-files` and `git check-attr filter`. |
| The focused release preflight starts each selected command with `-Wait`. It already owns command selection, separate stdout/stderr logs, exit codes, and its result summary. | [Preflight runner](../../../scripts/ue/package/run_release_preflight.ps1). Its `-PlanOnly -Owner Projection,ReleaseAssembly` route returned the expected owner plan and ran no World gates. |
| Kazan and Manhattan duplicate hidden process launch and bounded wait. Their Development processes write route progress to child files. The ordinary release and detached rehearsal have different output paths because the rehearsal captures child stdout/stderr itself. | [Kazan runner](../../../scripts/ue/world/test/performance/run_kazan_playable_tour.ps1), [Manhattan runner](../../../scripts/ue/world/test/performance/run_manhattan_showcase_prototype.ps1), [product-route arguments](../../../scripts/ue/world/test/performance/project_world_product_route_arguments.ps1), and [committed-source rehearsal](../../../scripts/ue/package/check_committed_release.ps1). |
| The main release already reuses a current player receipt on a same-source retry. A previous Python 3.11 failure surfaced after the isolated Editor build, at Kazan materialization. The checkout already has local Python-host fix edits awaiting their own commit. | [Candidate status and reuse](../../../scripts/ue/package/release.ps1), [public projection](../../../scripts/ue/package/public_world_projection.ps1), and [World Python resolver](../../../tools/World/ExecutionEnvironment/resolve_python_host.ps1). The Python-host edits touch the package README, projection script, and projection test. |

**Inference.** Overlapping LFS passes are a concrete source of duplicate work. Child tests that use disjoint scratch roots can overlap. Wall-clock savings for either change and the share attributable to LFS, hashing, isolated Editor builds, or installed public verification remain unmeasured.

## Current architecture and source of truth

- [Make and local release](../../../Makefile) route to [the coordinator](../../../scripts/ue/package/release.ps1), which owns candidate selection, input preparation, workspace assembly, the unsigned checkpoint, and local signing/verification. [The package contract](../../../scripts/ue/package/README.md#release-transaction) owns operator entry points and release identity.
- [Input preparation](../../../scripts/ue/package/prepare_release_inputs.ps1) owns the detached projection checkout, public composition, clean public install/build and checks, and final input promotion. [The workspace helper](../../../scripts/ue/package/isolated_source_workspace.ps1) owns checkout identity, materialization, verification, and cleanup.
- [World packaged acceptance](../../../scripts/ue/world/README.md#packaged-kazan-playable-tour-acceptance) owns the benchmark recipe, runtime evidence, and child launch settings. [World test layers](../../../docs/testing/world_pipeline_layers.md) own the proof level. [Release preflight](../../../scripts/ue/package/run_release_preflight.ps1) owns selection and execution of focused checks.

## Problem and root cause

Release preparation repeats asset checkout and verification because the coordinator hands overlapping path sets to the workspace helper at three different points. Focused checks run serially even where they use independent fixtures. During longer operations, the parent often waits without a stage transition or live log location. The project already records game progress in child logs, but its release output cannot correlate those logs and stage durations across the run or retain a useful summary of a failed attempt.

## Decision

Use the existing owners for stage diagnostics, committed assets, and focused checks. Admit the pinned World host immediately after HEAD and the clean checkout are verified, before candidate validation. Batch overlapping committed-input work in the same disposable checkout. Allow concurrency only for explicitly approved preflight jobs with disjoint scratch paths and other resources.

### Premise / KISS gate

The release driver already owns the attempt, the workspace helper owns the asset inventory, and the city runners already own the child logs. Add one local attempt summary, reuse one console reporting pattern and the shared Kazan/Manhattan launch mechanics, and use the preflight runner's existing child-process model for eligible tests. Remove two overlapping materialization passes from the normal projection route, duplicate city process-wait code, and idle waits between eligible preflight jobs. This needs one bounded in-process scheduler for existing child processes, with no additional service, protocol, or release cache. Give up continuous log mirroring. The printed child path supports live inspection when needed.

### Alternatives considered

| Option | Cost and evidence |
|---|---|
| Stage logging alone | Adds only instrumentation and provides timing evidence. It leaves the verified duplicate asset work and serial independent checks in place. |
| Parallelize the player and public projection branches | Could reduce wall time on isolated hosts. A single workstation would need explicit CPU, GPU, and storage isolation to protect the benchmarks. Separate workers would also add scheduling and artifact handoff. This attempt provides no evidence to justify that complexity. |
| Cache or resume intermediate projection results | Could reduce repeat work across failed attempts. It adds a durable identity and invalidation model to a rollback-owned disposable projection. Same-source retries already reuse the accepted player candidate. The duplicated work can be addressed inside a single projection first. |

## Required invariants

1. Apply D5 and D6. Fresh preparation stops at the unsigned review checkpoint. An existing accepted player candidate is reused only after the current identity and receipt checks pass. Recovery, explicit input routes, version selection, and signing scopes retain their current meanings.
2. Verify each declared required path is tracked and present, including individually declared files beneath `Content` or `Plugins`. Verify every required committed LFS object by identity before Unreal reads the checkout, and retain definition-manifest verification. Preserve the existing local-object and bounded-fetch behavior, clean worktree checks, rollback, and final promotion boundary. Deduplicate materialization and repeated reads, with no weaker validation.
3. Keep all six rendered performance runs sequential on the same host. Preserve route order, arguments, measurements, timeout cleanup, receipts, and gameplay/Shipping acceptance. Launch no new CPU/GPU-heavy release work during their measurement windows.
4. Preserve each script's machine-readable stdout, exit semantics, and caller contract. Record progress through the appropriate diagnostic stream. Keep logs under ignored, attempt-owned scratch and out of packages, signatures, and public reports. Preserve the primary error and identify its stage if logging or cleanup also fails. Report only scoped diagnostic information and omit credentials and full environments.
5. In preflight, execute each selected fixture once, with separate stdout/stderr and the existing result semantics. Serialize tests with shared paths, ports, environment, or engine work. Keep failure exit behavior, collect failing logs, and finish or stop only owned in-flight children on an early failure.

## Implementation tasks

1. [ ] Establish the baseline with the matrix below. [The isolated packaged-stage patch](../../../tmp/world/packaged_progress/f383e4464ad54a2caf991bba21db826a/packaged-stage-progress.patch) is optional local evidence for the city-launch seam. The checked-in fixtures are the reproducible starting point. Review the current Python-host fix before editing its files so the release work can build on it.
2. [ ] Add timed stage transitions at the existing release boundaries. Print the stage, city and run count where applicable, and a followable child log path before waiting. Record start and terminal outcome with elapsed time, release version, source commit, and available error/log references in one attempt summary under `tmp/release/logs/`. Keep its location outside projection rollback and retained release folders. Use the release driver and rehearsal's existing log routes so child output remains visible or findable after detached cleanup. A bounded error excerpt is appropriate when the owner would otherwise delete the only log.
3. [ ] Resolve the pinned World host immediately after the main checkout passes source admission. Public materialization uses the same World resolver against its detached source. Keep explicit-input operations scoped to their prerequisites.
4. [ ] In input preparation, read committed path declarations and assemble one inventory for local materialization and verification. Retain the seed, definition and producer requirements as individual presence checks. Let the workspace owner collapse overlapping materialization scopes and reuse each proven byte hash within that verification pass. Keep the definition manifest comparison and distinct missing-file, pointer, corrupt-object, and fetch failures. Keep general worktree callers on their established interface.
5. [ ] Extend the existing preflight driver to launch a bounded group of independent fixture processes with unique logs. Confirm eligibility from each test's resources. Keep Unreal/World work and fixtures with shared mutable state in the serial path. Aggregate results in planned order and preserve the existing failure outcome.
6. [ ] Run the verification matrix. Update stable operator guidance, inspect the final diff, and reconcile changed behavior, evidence, and scope before review.

## Test-first and verification plan

| Case and proof type | Red / baseline | Green / required result |
|---|---|---|
| Named progress and retained failure detail - permanent regression | Fixture exercises the normal release call with stub build/game work and a known failed child. The current output lacks the expected stage and elapsed fields and the retained stage failure summary. | Capture the same success and failure routes. Stage start precedes the child wait, both city wrappers report run numbers and paths, and elapsed durations and terminal results are present. Verify child exit/timeout cleanup and exactly one machine-readable result where required. Verify two attempts use separate diagnostics and a failed projection leaves its error readable after rollback. |
| Pinned host admission before player validation - permanent regression | Use the existing incompatible-Python fixture and an unavailable-host control with an input sentinel and a candidate build that would run. Existing projection-time admission happens after both expensive boundaries. | The compatible-host branch reaches both materializations. The unavailable-host branch leaves protected inputs untouched, skips the candidate build, and identifies the failed prerequisite. |
| Overlapping LFS groups - permanent regression plus timing acceptance | In the existing isolated-workspace fixture, use a local LFS remote, overlapping roots, and one explicitly required child file. Capture repeated initialization and hash counts. Run missing-required-file, pointer, and corrupt-byte controls. | Matching fixture uses one materialization/verification pass in the warm case and one byte-hash per unique LFS file within that pass. Preserve the checked fetch/retry path, proof outcomes, installed paths, and failure cleanup. Each bad control must still refuse. Compare matched before/after elapsed times and bytes hashed on a representative local LFS set. |
| Preflight process scheduling - permanent regression plus timing acceptance | Use two controlled independent fixtures and a serial control. Existing children do not overlap. Include a child failure and a shared-resource control. | Independent children overlap within the worker limit, serial controls do not, and exit status, ordering, logs, and cleanup remain correct. Compare elapsed times with the same test selection on the same host. |
| Full release entry and checkpoint - acceptance evidence | Retain the prior 3.0.0 records as a partial baseline. Record the absence of a comparable end-to-end time for that aborted attempt. | At an authorized release gate, one frozen Windows candidate reaches the normal unsigned review checkpoint through `make release X.Y.Z`. Record total and stage elapsed times, cache state, candidate reuse, and verified output. Use comparable conditions for any speedup claim. |

Run the existing [projection test](../../../scripts/ue/package/tests/test_public_world_projection.ps1), [isolated workspace test](../../../scripts/ue/package/tests/test_isolated_source_workspace.ps1), [release entry-point test](../../../scripts/ue/package/tests/test_release_entrypoint.ps1), [committed rehearsal test](../../../scripts/ue/package/tests/test_release_from_commit.ps1), [preflight Pester test](../../../scripts/ue/package/tests/test_release_preflight.Tests.ps1), and the [benchmark envelope](../../../scripts/ue/world/test/performance_envelope.Tests.ps1) and [Manhattan existing-package](../../../scripts/ue/world/test/manhattan_existing_package.Tests.ps1) suites. Also exercise the [uncooked wrapper fixture](../../../scripts/ue/world/test/uncooked_playable_tour.Tests.ps1) if the shared launch path changes. Run PowerShell parsing and `git diff --check`. Use the fixture routes for iteration and the normal release route for final acceptance.

## Documentation plan

- Update [release preflight and failure triage](../../../scripts/ue/package/README.md#preparation-preflight-and-failure-triage) with the attempt log location, what the timing evidence means, and how to inspect a failed stage. The [release guide](../../../docs/build/packaging_guide.md) should link to that guidance where needed.
- Update [packaged World acceptance](../../../scripts/ue/world/README.md#packaged-kazan-playable-tour-acceptance) for child log discovery and measurement isolation. The existing routers cover both owners.

## Rollout and rollback

Keep timing diagnostics outside release outputs and land the optimization in reversible local changes after review. If the combined asset operation fails verification, restore the previous checkout flow and retain the failing attempt's timing evidence. Keep the approved release and signing checkpoints in place throughout.

## Completion criteria

The fixture matrix proves equivalent validation and rollback, clean machine-readable outputs, and independent test overlap. Same-host comparisons show less repeated I/O and a reproducible wall-time improvement on the affected operation. The authorized release route confirms the existing checkpoint and exposes the new timings and stage diagnostics. The final review distinguishes measured improvements from stages with no comparable baseline.

## Review record

### 2026-12-01 - Initial investigation

- D1 through D6 recorded. Stage ownership, exact fixture routes, existing dirty Python-host files, and retained runtime evidence inspected.
- `git status`, `git log`, `git ls-files`, and `git check-attr` confirmed repository and path evidence. Retained game and packaging logs supplied the timing observations. `run_release_preflight.ps1 -PlanOnly -Owner Projection,ReleaseAssembly` parsed successfully and selected ten commands without running gates.

### 2026-12-01 - Reviewer refinements

- The 80% figure refers to the measured gameplay and UAT subset. It does not characterize the full release or the remaining optimization potential.
- The previous game launchers used a single blocking wait. The shared wait now reports elapsed time every 30 seconds. Stage events are appended as they occur.
- Early source admission, the two-fixture preflight allowlist, and the real Make review checkpoint are covered by focused fixtures. Production release timing remains a separate acceptance measurement.
- The same two assembly fixtures completed in 64.62 s serially and 63.57 s in parallel on one workstation, with the source fingerprint held fixed. One comparison does not establish a reproducible speedup. The isolated LFS fixture verified overlapping scopes, missing explicit files, corrupt payload rejection, and the fetch fallback.

### 2026-12-01 - Journal closure and rollback evidence

- The release and committed-source check now record terminal outcomes and total elapsed time. Recovery and signing have timed terminal events, and narrative milestones use `INFO`.
- Failed public World and installed verification attempts retain bounded diagnostic excerpts through cleanup. The World fixture verifies that the private map is restored and the retained excerpts redact a synthetic credential.
- The release entry-point, detached-check, public projection, and disposable-key signing fixtures passed. The focused World suites passed 35 cases. Full-release timing remains for the next normal release.
