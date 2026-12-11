using UnrealBuildTool;

public class ProjectWorld : ModuleRules
{
	public ProjectWorld(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"ProjectCore"
		});

		PrivateDependencyModuleNames.AddRange(new[]
		{
			"ImageCore",
			"InputCore",
			"Json",
			"NavigationSystem",
			"ProjectMessaging",
			"RenderCore",
			"RHI",
			"ProjectTime",
			"ProjectLight",
			"GeoReferencing"
		});
	}
}
