using UnrealBuildTool;

public class ProjectVFXEditor : ModuleRules
{
	public ProjectVFXEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[]
		{
			"Core", "CoreUObject", "Engine", "Json", "MeshDescription", "Niagara",
			"NiagaraEditor", "ProjectVFXSystem", "Projects", "StaticMeshDescription", "UnrealEd"
		});
	}
}
