// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

using UnrealBuildTool;

public class ProjectDefinitionGenerator : ModuleRules
{
	public ProjectDefinitionGenerator(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"Json",
			"JsonUtilities",
			"AssetRegistry",
			"UnrealEd",
			"ProjectEditorCore", // FDefinitionEvents delegate
			"GameplayTags"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"AssetTools",
			"Projects",
			"AssetDefinition",
			"EditorSubsystem",
			"DirectoryWatcher",
			"Slate",
			"SlateCore",
			"ToolMenus",
			"InputCore",
			"ProjectCore",
			"ProjectObject",
			"ProjectObjectCapabilities",
			"ProjectGAS",          // UProjectAbilitySet generation
			"GameplayAbilities"    // TSubclassOf<UGameplayAbility>
			// NOTE: ProjectPlacementEditor subscribes to OnDefinitionRegenerated (not the other way)
		});
	}
}
