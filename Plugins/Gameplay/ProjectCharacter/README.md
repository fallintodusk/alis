# ProjectCharacter

This [Gameplay plugin](../README.md) provides
[ADefinitionCharacter](Source/ProjectCharacter/Public/DefinitionCharacter.h),
the pawn used by Hero. [AProjectCharacter](Source/ProjectCharacter/Public/ProjectCharacter.h)
is a separate legacy pawn.

| Concern | Owner |
|---|---|
| Character selection and spawn | [SinglePlay](../ProjectSinglePlay/README.md#85-character-definition-selection) |
| Pawn and mesh assembly | [Character design](docs/design.md#definition-driven-character-system-skeletal-assembly-framework) |
| Camera and stance | [First-person eye](docs/design.md#first-person-eye) |
| Movement controls | [Traversal input](docs/design.md#mode-aware-traversal-input) |
| Ability system and vitals lifecycle | [Binding](docs/design.md#binding) |
| Visible body, head and shadows | [Animation overview](../../../docs/animation/README.md#first-person-hero) |

See the [plugin descriptor](ProjectCharacter.uplugin) for loading and the
[module rules](Source/ProjectCharacter/ProjectCharacter.Build.cs) for build dependencies.
