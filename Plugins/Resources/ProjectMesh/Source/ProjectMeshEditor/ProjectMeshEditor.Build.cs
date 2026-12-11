using UnrealBuildTool;
using System;
using System.IO;
using System.Security.Cryptography;
using System.Text;

public class ProjectMeshEditor : ModuleRules
{
    public ProjectMeshEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        using var fingerprint = IncrementalHash.CreateHash(HashAlgorithmName.SHA256);
        foreach (string input in new[] { "Private/ProjectMeshRecipe.cpp", "Private/ProjectMeshBuilder.cpp",
            "Private/ProjectMeshManufacturing.h", "../../Data/Schemas/mesh-module.schema.json" })
        {
            ExternalDependencies.Add(input);
            string source = File.ReadAllText(Path.Combine(ModuleDirectory, input)).ReplaceLineEndings("\n");
            fingerprint.AppendData(Encoding.UTF8.GetBytes(input + "\0" + source + "\0"));
        }
        PrivateDefinitions.Add("PROJECT_MESH_COMPILER_SHA256=\"" + Convert.ToHexString(fingerprint.GetHashAndReset()) + "\"");
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.AddRange(new[] {
            "GeometryCore", "MeshDescription", "StaticMeshDescription", "Projects", "ProjectCore",
            "Json", "UnrealEd", "PhysicsCore"
        });
    }
}
