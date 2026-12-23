using UnrealBuildTool;

public class ProjectCharacter : ModuleRules
{
	public ProjectCharacter(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"ProjectCore",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"GameplayAbilities",
			"GameplayTags",
			"ProjectGAS",
			"ProjectVitals",
			"AnimGraphRuntime",
			"AnimationCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"ProjectSkeletalCapabilities",
			"Json"
		});
	}
}
