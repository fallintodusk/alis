# ProjectSkeletalAssembly

Runtime assembly of modular skeletal representations.

ProjectSkeletalAssembly owns component assembly and runtime lifecycle.
[ProjectObject](../../Resources/ProjectObject/README.md#design-specific-resources)
owns concrete character definitions and private assets. Shared rigs and animations
come from their resource owners under the
[resource ownership rule](../../../docs/architecture/principles.md#resource-ownership).

| Concern | Owner |
|---|---|
| Current component architecture | [Architecture](docs/architecture.md) |
