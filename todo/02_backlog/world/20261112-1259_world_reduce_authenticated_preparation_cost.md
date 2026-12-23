# Measure repeated terrain preparation and saved-view costs

**Status: BACKLOG.** Resume when a real terrain edit or repeat camera view
slows iteration. Neither case blocks Terrain acceptance.

## What December covered

The [December 15 validation work](../../01_done/world/20261215-1521_world_reduce_validation_time.md)
reduced two-city base verification from 123.19 to 24.40 s and verification
including both selected refinements from 134.90 to 38.93 s.
The [December 17 work](../../01_done/world/20261217-1628_world_parallel_validation.md)
also improved parallel checks and schema reuse. See the [archive measurements](../../../docs/testing/world_iteration_benchmarks.md#initial-bottlenecks)
and [validation benchmarks](../../../docs/testing/world_iteration_benchmarks.md#validation-workers-and-schemas).
Neither benchmark measures the two workflows below end to end.

## Remaining checks

1. **Repeat an unchanged terrain edit.** [Candidate preparation](../../../tools/World/CanonicalCompilation/refinement/app/surface_publication.py#L118-L127)
   loads every cell manifest and feature file before it [checks for an existing result](../../../tools/World/CanonicalCompilation/refinement/app/surface_publication.py#L203-L216).
   Compare a fresh dry terrain edit with an identical request on the same base.
   Time input verification, feature decoding, [output checks](../../../tools/World/CanonicalCompilation/refinement/app/contracts.py#L113-L125),
   geometry and copying separately. If decoding dominates, test whether the
   request can be verified earlier for this edit type. Keep feature ownership,
   source and dependency checks intact.
2. **Inspect the same saved candidate again.** The [existing capture route](../../../scripts/ue/world/accept_canonical_refinement.ps1#L174-L205)
   can collect planned views before restoration. Use it for known camera angles.
   Measure the extra cost of requesting another angle after restoration.
   [Publishing the candidate again](../../../tools/World/CanonicalCompilation/refinement/app/activation.py#L200-L210)
   can [extract both archives and reconstruct the result](../../../tools/World/CanonicalCompilation/refinement/app/authority.py#L278-L309).
   Separate that time from the saved-state audit, capture and restoration.
   Only investigate read-only reuse if this replay dominates and the exact
   saved World and terrain inputs can still be verified together.

## Completion

- Record total elapsed time, input identities and changed versus unchanged
  outputs for the affected case. Close without code changes if the existing
  route suffices or the suspected cost is no longer significant.
- For a measured bottleneck, change only its owner. Prove equivalent outputs
  and affected cells against fresh preparation. Test stale or corrupt inputs,
  unchanged accepted state on refusal and exact recovery. Preserve
  [first publication checks](../../../tools/World/CanonicalCompilation/terrain_refinement.md#qualified-selection-publication)
  and [selected-candidate verification](../../../tools/World/EndToEndValidation/README.md#selected-refinement-target-acceptance).
  A saved view cannot certify a new publication.

<details>
<summary>November measurements for comparison</summary>

These historical timings predate the December changes. Scratch evidence
locations below are optional diagnostics.

- **Dry terrain.** Four nodes and nine quads changed. 636 existing outputs
  stayed identical. Preparation took 55.10 s, including 45.49 s for 631
  reads and validations, 0.744 s for geometry and 0.987 s to copy
  694,507,646 bytes. Cold and unchanged runs took 54.22 and 55.04 s.
  Selection and materialization took 213.10 and 102.78 s.
  See `tmp/world/terrain_case_d34/` and the [preparation contract](../../../tools/World/CanonicalCompilation/terrain_refinement.md#combined-feature-preparation).
- **Ground, bank and pier.** Preparation took 255.22 s and deterministic
  verification took 416.20 s. The bank alone took 1.74 s for 35 quads and
  456 triangles. The full operation also rebuilt Ground across 210 cells.
  Input admission took 789.90 s while Check ran concurrently. Under
  `tmp/world/terrain_execute_d44/`, see `joint-input/publication-report.json`,
  `authority-report.json` and `selected-inputs-cost.json`.
- **Repeated selection.** Run `refinement-20261114T035531Z` included public
  and adapter checks, transition preparation and a deliberate failure replay.
  Adapter, transition, base native work and selected Apply began at 04:11,
  04:25, 04:42 and 05:27 UTC respectively. Native Apply took 546.31 s.
  These stages perform different checks. See `tmp/world/end_to_end_validation/`
  and `Saved/Validation/WorldPipeline/`.
- **Repeat views.** One in-progress publication had used 301.28 s user CPU,
  8.72 s kernel CPU, 2,689,838,383 bytes read and 1,394,805,311 bytes written.
  A separate saved presentation run began around 08:46 UTC, reached the
  selected audit at 09:04 and finished cold capture at 09:05. Neither
  observation isolates reconstruction time. Under `tmp/world/terrain_execute_d44/`,
  see `viewport-diagnostic-r6/publish-process-observation.json`,
  `presentation-comparison-r7/` and `presentation-r7-inputs/`.

</details>
