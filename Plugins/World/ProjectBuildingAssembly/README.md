# ProjectBuildingAssembly

ProjectBuildingAssembly owns optional modular building
assembly from reusable kits and data-driven blueprints.

BuildingAssembly owns fitting and realization. Under the
[resource ownership rule](../../../docs/architecture/principles.md#resource-ownership),
concrete object definitions and their private assets belong to
[ProjectObject](../../Resources/ProjectObject/README.md#design-specific-resources).
Shared geometry comes from ProjectMesh. World and WorldData own the geographic
site and placement. The table below describes the current editor prototype.

| Goal | Owner |
|---|---|
| Inspect the accepted boundary and prototype entry conditions | [Documentation](docs/README.md) |
| Build or extend the editor prototype | [Source](Source/README.md) |
| Inspect original kit contracts | [Data](Data/README.md) |
| Run fast layout and isolated native checks | [Tests](Tests/README.md) |
