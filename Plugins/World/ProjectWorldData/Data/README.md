# Territory Data

| Input | Purpose |
|---|---|
| [Profiles](Profiles/README.md) | Configure ingestion, compilation, Unreal realization, budgets and validation |
| `Controls/` | Supply compiler overlays and geodetic control points |
| `Authored/`, `Presentation/`, `Runtime/` | Define overlays, appearance and runtime settings |
| `ActorPlacement/` | Select authored levels by territory |

**Accepted outputs**

- [Canonical](Canonical/README.md) stores promoted world definitions.
  Local compiler candidates remain under ignored `tmp/`.
- The [active manifest set](Manifests/active_set.json) selects the accepted
  Unreal package inventories by scope.

See [material and resource ownership](../README.md#ownership) before adding
presentation settings.
