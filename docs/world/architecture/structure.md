# World composition

ALIS turns geographic evidence into playable territories. The domain spans
standalone tools, data owners, Unreal components and the workflows that verify
their combined output. The [main view](diagrams/main.md) shows the handoffs.

## Ownership

| Owner | Responsibility | Outside its scope |
|---|---|---|
| [Source Ingestion](../../../tools/World/SourceIngestion/README.md) | Provider admission, provenance and normalized snapshots | Canonical feature identities and Unreal assets |
| [Canonical Compilation](../../../tools/World/CanonicalCompilation/README.md) | Metric terrain and typed geographic features per cell | Unreal actors and material choices |
| [ProjectWorldData](../../../Plugins/World/ProjectWorldData/README.md) | Territory profiles, accepted canonical bundles, protected authored content, generated packages and manifests | Reusable generator logic |
| [ProjectWorldTestData](../../../Plugins/World/ProjectWorldTestData/README.md) | Synthetic profiles, inputs, authored fixtures and transient test outputs | Shipping content and durable generated authority |
| [ProjectWorld](../../../Plugins/World/ProjectWorld/docs/architecture/structure.md) | Reusable Unreal realization, serialization, manifest validation and streaming | Source acquisition and place-specific content |
| [World generation host](../../../scripts/ue/world/README.md) | Coordinated application, publication and recovery | Geographic inference |
| [ProjectExperienceData](../../../Plugins/Resources/ProjectExperienceData/README.md) | Experience definitions and configured map references | Runtime request resolution |
| [ProjectLoading](../../../Plugins/Systems/ProjectLoading/docs/asset_manager_registration.md) | Resolving experience requests and coordinating map travel | Defining territory content |
| [End-to-End Validation](../../../tools/World/EndToEndValidation/README.md) | Profile-scoped checks across stages through packaged acceptance | Implementing the stages it checks |
| [Visual Verification](../../../tools/World/VisualVerification/README.md) | Terrain plausibility, placement checks and editor captures | Packaged acceptance |

## Shared constraints

- Reusable generation tools require explicit territory or fixture inputs.
  The [territory envelope](../../../Plugins/World/ProjectWorld/docs/territory_contract.md#territory-envelope-v1-operator-decision-2026-08-10)
  defines how a run selects its data owner.
- [Canonical World authority](../../architecture/principles.md#canonical-world-authority)
  keeps geography reproducible when Unreal assets are regenerated. The
  [canonical schemas](../../../tools/World/CanonicalCompilation/contracts/README.md)
  define the records used at this boundary.
- The [territory contract](../../../Plugins/World/ProjectWorld/docs/territory_contract.md#purpose)
  separates generated geography from authored locations and game-specific art.
  Authored content stays protected during regeneration and cannot silently
  become an input to geographic compilation.
- Acceptance applies to the output a check actually examines. For example,
  selecting a canonical revision alone cannot certify saved Unreal packages.
  Use the [verification guide](../../testing/world_pipeline_layers.md#fresh-agent-route)
  to choose between full replay and checks against accepted canonical data.
