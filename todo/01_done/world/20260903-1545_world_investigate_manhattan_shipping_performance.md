# Investigate Manhattan Shipping Performance

**Status: DONE.** Investigation closed on 2026-12-21.

## Outcome

Manhattan passed the Shipping gameplay checks for 3.0.0 (source `b9198565c8`).
The release manifest records `performance_review.status` as `not_run`.
An earlier Development replay (`9d76995268`) measured 14.48 ms frame p95
against the 16.67 ms budget. Shipping frame time remains unverified.

The investigation found no repeatable case or confirmed cause for the
reported Shipping slowdown. No performance fix was established.

## When to reopen

Reopen only for a repeatable Manhattan slowdown in Shipping. Follow
[release performance triage](../../../scripts/ue/package/README.md#triage-a-packaged-performance-miss)
and preserve these comparison controls.

- Reproduce in a package built from the same source state as the Development
  control.
- Use the same route, resolution, warmup, camera, and frame sample envelope.
- Capture CPU/GPU frame percentiles, streaming state, executable identity, and
  package identity.
- Compare configuration/cook differences only after the product symptom is
  measured.

Do not relax the fixed performance budget or tune Manhattan from subjective
evidence alone.
