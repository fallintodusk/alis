# Skeletal Assembly Architecture

[ProjectSkeletalAssembly](../README.md) coordinates skeletal components on
one actor. Simple objects can use capabilities without an assembly.

## Plugin Placement

This Systems plugin owns readiness, managed activation and debug capture.
[ProjectObject](../../../Resources/ProjectObject/docs/layer_contract.md#skeletal-assembly-extensions)
owns mesh creation, attachment and render policy. Gameplay supplies
[adapters](../../../Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#adapters)
and [pawn behavior](../../../Gameplay/ProjectCharacter/docs/design.md).
Keep skeleton names, animation graphs, GAS and vitals outside the coordinator.

## One Registry Model

Object and skeletal capabilities share
[FCapabilityRegistry](../../../Gameplay/ProjectObjectCapabilities/Source/ProjectObjectCapabilities/Public/CapabilityRegistry.h).
Provider modules register their module identity for the `CapabilityComponent`
primary asset type at startup. The registry uses those providers to discover
classes. Consumers resolve IDs without maintaining a list of modules.

## Assembly Component

[USkeletalAssemblyComponent](../Source/ProjectSkeletalAssembly/Private/SkeletalAssemblyComponent.cpp)
is a peer of the capabilities it coordinates. It exposes
[the lifecycle](../../../Foundation/ProjectCore/Source/ProjectCore/Public/Interfaces/IAssemblyCapability.h)
and [view configuration](../../../Foundation/ProjectCore/Source/ProjectCore/Public/Interfaces/IAssemblyViewConfigSource.h)
through ProjectCore.

1. `RequestAssembly` moves the coordinator from `Idle` to `Assembling`.
2. `CompleteAssembly` publishes `Ready` and then activates registered
   managed capabilities. A Ready callback can run before their activation.
3. `RequestTeardown` enters `TearingDown`, deactivates managed components
   and returns to `Idle` synchronously. EndPlay also cleans up an active assembly.

Actor-scoped consumers can start before or after `Ready`. Check current state
as well as listening for changes. Readiness alone says nothing about local
possession, an active camera or the first evaluated pose. See the
[Hero runtime flow](../../../../docs/animation/README.md#first-person-hero).

## Naming Standard

Use singular PascalCase names for new mesh roles and capability IDs, such as
`WorldBody` and `LocalFirstPerson`. Omit asset prefixes and underscores.
Definitions use `ObjectDefinition` primary asset IDs. Follow the
[object schema](../../../Resources/ProjectObject/Data/Schemas/object.schema.json)
for serialized fields and the [Hero example](../../../Resources/ProjectObject/Content/Human/Hero/Hero.json)
for section keys.

## Verification

[CharacterDebugCapture](../Source/ProjectSkeletalAssembly/Public/CharacterDebugCaptureComponent.h)
provides the overlay and capture data. Use the
[parity guide](../../../../docs/testing/character_parity.md#runtime-fields-to-compare)
to compare the assembled roles, active capabilities and view with the
selected definition. Check the [rendered view](../../../../docs/testing/character_parity.md#first-person-captures)
separately.
