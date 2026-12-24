// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

using UnrealBuildTool;

public class ProjectSkeletalCapabilities : ModuleRules
{
	public ProjectSkeletalCapabilities(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicIncludePaths.Add(System.IO.Path.Combine(ModuleDirectory, "Public/LocalBody"));

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"ProjectCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"ProjectObjectCapabilities",
			"AnimGraphRuntime",
			"AnimationWarpingRuntime",
			"AnimationCore",
			"Json",
			"JsonUtilities"
		});
	}
}
