# Measure release preparation time and repeated file reads

**Backlog.** Determine whether batching and parallel checks measurably
shorten preparation while preserving the same verified release inputs.
Parallel execution of two assembly tests was 1.05 s faster in one comparison.
The 3.0.0 journal recorded 3,147.5 s to review, with no comparable earlier
full run.

- [ ] Compare the prior and current preparation paths on the same Windows
  host with identical source payloads, required paths and validation.
  Record script revisions, cache state and reuse. Alternate run order
  across repeated pairs. Report individual times, median and spread.
- [ ] Use the [isolated workspace fixture](../../../scripts/ue/package/tests/test_isolated_source_workspace.ps1#L175-L221)
  and a representative local Git LFS set. Include overlapping roots and
  an explicitly required child. Count materialization passes, file reads,
  hashes per file and bytes hashed. Verify one warm pass and one payload
  hash per unique file within it. Report fetch retries separately. Missing
  required files, unresolved pointers and corrupt bytes must still fail
  without promotion. Verify cleanup and recovery from a local remote.
- [ ] Time the [same two assembly tests](../../../scripts/ue/package/run_release_preflight.ps1#L108-L112)
  sequentially and together. Check both ran and returned equivalent results.
  Keep this comparison separate from the file measurements.
- [ ] At the next planned release, capture [stage times and total time to review](../../../scripts/ue/package/README.md#preparation-preflight-and-failure-triage).
  Compare full runs only with equivalent work, including gameplay benchmarks
  and repeat installs. Exclude resume and signing from time to review.

Close when the affected operation shows reproducible elapsed-time savings
and reduced repeated I/O with equivalent validation. If results are within
run-to-run variation, record that and identify the remaining cost. Limit
speedup claims to measured stages until matched full releases exist.
