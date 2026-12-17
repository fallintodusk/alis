// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

using UnrealBuildTool;
using System.IO;

public class ProjectEditorCore : ModuleRules
{
	public ProjectEditorCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.Add("Json");

		ExternalDependencies.Add(EnginePythonLocation.DataFile.FullName);
		var Python = EnginePythonLocation.GetHostInterpreter();
		if (Python != null)
		{
			string RelativePath = Path.GetRelativePath(Path.GetFullPath(Target.RelativeEnginePath), Python.FullName);
			PrivateDefinitions.Add($"PROJECT_ENGINE_PYTHON=\"{RelativePath.Replace('\\', '/')}\"");
		}

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine"
		});
	}
}
