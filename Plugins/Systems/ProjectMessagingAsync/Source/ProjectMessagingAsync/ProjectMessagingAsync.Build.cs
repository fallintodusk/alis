using UnrealBuildTool;

public class ProjectMessagingAsync : ModuleRules
{
    public ProjectMessagingAsync(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "GameplayTags", "ProjectMessaging", "AsyncMessageSystem"
        });
    }
}
