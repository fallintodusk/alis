using UnrealBuildTool;
using System.IO;
using System.Linq;

public class ProjectIntegrationTests : ModuleRules
{
	public ProjectIntegrationTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		DefaultBuildSettings = BuildSettingsVersion.V5;

		PublicDependencyModuleNames.AddRange(new[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameplayTags",
			"Json",
			"UMG",
			"Slate",
			"SlateCore",
			"CommonUI"
		});

		PrivateDependencyModuleNames.AddRange(new[]
		{
			"PoseSearch",
			"BlendStack",
			"GameplayAbilities",   // UAbilitySystemComponent for ASC-backed vitals tests
			"ProjectGAS",          // AttributeSet classes used by vitals ASC fixture tests
			"ProjectUI",            // Widgets, ProjectUIThemeManager.h
			"ProjectInventory",     // Container session subsystem and inventory runtime tests
			"ProjectInventoryUI",   // Inventory panel definitions and ViewModel
			"ProjectVitalsUI",      // Vitals ViewModel and widget contracts
			"ProjectMenuMain",      // Screens/ProjectMenuScreen.h, ViewModels
			"ProjectDialogue",      // UProjectDialogueComponent integration coverage
			"ProjectDialogueUI",    // DialogueViewModel for auto_visibility tests
			"ProjectMind",          // FMindServiceImpl integration coverage
			"ProjectMindUI",        // MindThoughtViewModel integration tests
			"ProjectVitals",        // Vitals component logic contracts
			"ProjectCoreEditor",
			"ProjectCore",          // Types/ProjectLoadRequest.h
			"ProjectInteraction",   // UInteractionComponent focus/selection integration tests
			"ProjectObject",        // ObjectDefinition and spawn utility integration tests
			"ProjectCharacter",     // DefinitionCharacter type checks in character runtime tests
			"ProjectSinglePlay",    // Generic traversal policy and spawn lifecycle tests
			"ProjectSkeletalCapabilities", // LocalBody copy-pose source contract
			"ProjectObjectCapabilities", // Lockable capability test coverage
			"ProjectMotionSystem",  // Spring motion capability mesh-target selection coverage
			"ProjectWorld",         // ObjectDefinition host helper integration tests
			"ProjectWorldEditor",   // Accepted canonical fixture admission in the site-feed test
			"ProjectBuildingAssembly",
			"PCG",
			"ProjectMessaging",
			"ProjectVFXSystem",
			"ProjectTime",
			"EngineSettings",
			"ImageCore",
			"Niagara",
			"ProjectDefinitionGenerator", // JSON parser spawnClass normalization tests
			"ProjectPlacementEditor", // DefinitionActorSyncSubsystem passive-load integration tests
			"OrchestratorCore",     // Boot orchestration, updatable feature loading
			"ProjectLoading",       // UProjectLoadingSubsystem
			"UnrealEd",
			"InputCore",
			"EditorSubsystem",
			"AutomationController",
			"AutomationDriver",     // Phase 5 / separate correctness track - smoke test only for now
			"Projects"
		});

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new[] { "GeometryCore", "PhysicsCore", "AnimationCore", "AnimGraphRuntime", "PBIK", "AnimationWarpingRuntime", "MeshUtilitiesEngine" });
		}

		bool bHasProjectBoot = false;
		if (Target.ProjectFile != null)
		{
			string projectDir = Path.GetDirectoryName(Target.ProjectFile.FullName);
			string pluginsDir = Path.Combine(projectDir, "Plugins");
			if (Directory.Exists(pluginsDir))
			{
				bHasProjectBoot = Directory.GetFiles(pluginsDir, "ProjectBoot.uplugin", SearchOption.AllDirectories).Any();
			}
		}

		if (bHasProjectBoot)
		{
			PrivateDependencyModuleNames.Add("ProjectBoot");
			PrivateDefinitions.Add("WITH_PROJECTBOOT=1");
		}
		else
		{
			PrivateDefinitions.Add("WITH_PROJECTBOOT=0");
		}
	}
}
