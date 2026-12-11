// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

using UnrealBuildTool;

public class ProjectWorldEditor : ModuleRules
{
	public ProjectWorldEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"ProjectWorld"
		});

		PrivateDependencyModuleNames.AddRange(new[]
		{
			"AssetRegistry",
			"EngineSettings",
			"GeoReferencing",
			"GeometryAlgorithms",
			"GeometryCore",
			"Json",
			"ImageCore",
			"MeshDescription",
			"NavigationSystem",
			"ProceduralMeshComponent",
			"ProjectCoreEditor",
			"ProjectCore",
			"ProjectLight",
			"ProjectTime",
			"ProjectTimeDemoUI",
			"Slate",
			"SlateCore",
			"RenderCore",
			"Projects",
			"RHI",
			"StaticMeshDescription",
			"UMG",
			"UnrealEd"
		});
	}
}
