// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

using UnrealBuildTool;

public class ProjectSoundSystem : ModuleRules
{
	public ProjectSoundSystem(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameplayTags",
			"ProjectCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"MetasoundEngine",
			"MetasoundFrontend",
			"MetasoundGraphCore",
		});
		PrivateDefinitions.Add("METASOUND_PLUGIN=ProjectSoundSystem");
		PrivateDefinitions.Add("METASOUND_MODULE=ProjectSoundSystem");
	}
}
