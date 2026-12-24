# World pipeline

Solid arrows carry data or requests. Dashed arrows identify what each
verification tool examines.

```mermaid
flowchart TD
    Provider[Geographic providers] -->|source snapshots| Intake[Source Ingestion]
    Intake -->|accepted receipts| Compiler[Canonical Compilation]
    Compiler -->|canonical bundles and selected refinements| Data[ProjectWorldData]
    Host[World generation host] -->|refinement selection and recovery| Compiler
    Host -->|realization request| World[ProjectWorld]
    Data -->|accepted canonical inputs| World
    World -->|generated packages and manifests| Data
    World -->|saved output identities| Host
    Data -->|saved map| Editor[Realized editor world]
    Data -->|cooked map| Game[Packaged territory]
    Experience[ProjectExperienceData] -->|configured map reference| Loading[ProjectLoading]
    Loading -->|map travel| Game
    Checks[End-to-End Validation] -.->|stage receipts| Intake
    Checks -.->|canonical evidence| Compiler
    Checks -.->|realization evidence| Host
    Checks -.->|packaged acceptance| Game
    Visual[Visual Verification] -.->|editor captures| Editor
```

The [ProjectWorld view](../../../../Plugins/World/ProjectWorld/docs/architecture/diagrams/main.md)
shows Unreal layer producers and runtime bindings. The
[refinement views](../../../../tools/World/CanonicalCompilation/refinement/docs/architecture/diagrams/README.md)
show how the compiler constructs and selects candidates.
