using UnrealBuildTool;

public class ProjectBuildingAssemblyEditor : ModuleRules
{
    public ProjectBuildingAssemblyEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.Add("ProjectBuildingAssembly");
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "Json", "PhysicsCore", "ProjectCore", "ProjectMeshEditor", "UnrealEd", "Projects"
        });
    }
}
