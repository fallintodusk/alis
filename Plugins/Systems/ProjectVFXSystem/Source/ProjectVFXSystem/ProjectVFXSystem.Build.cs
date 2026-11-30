using UnrealBuildTool;

public class ProjectVFXSystem : ModuleRules
{
	public ProjectVFXSystem(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.Add("Niagara");
	}
}
