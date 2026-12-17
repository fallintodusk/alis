using UnrealBuildTool;

public class ProjectBuildingAssembly : ModuleRules
{
    public ProjectBuildingAssembly(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ProjectCore" });
        PrivateDependencyModuleNames.AddRange(new[] { "PCG", "PhysicsCore", "ProjectMessaging" });
    }
}
