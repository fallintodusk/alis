#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Data/ObjectDefinition.h"
#include "DefinitionActorSyncSubsystem.h"
#include "Editor.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDefinitionActorReplacementFailureTest,
	"ProjectIntegrationTests.Definitions.Sync.FailedReplacementPreservesActor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDefinitionActorReplacementFailureTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEditor->GetEditorWorldContext().World();
	auto* Sync = GEditor->GetEditorSubsystem<UDefinitionActorSyncSubsystem>();
	if (!TestNotNull(TEXT("Editor world"), World) || !TestNotNull(TEXT("Placement synchronization"), Sync))
	{
		return false;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transient;
	AActor* Original = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!TestNotNull(TEXT("Original actor"), Original))
	{
		return false;
	}
	const TWeakObjectPtr<AActor> SavedActor(Original);
	ULevel* Level = Original->GetLevel();
	const FString Label = Original->GetActorLabel();
	AddExpectedError(TEXT("ObjectSpawn: ObjectDefinition"), EAutomationExpectedErrorFlags::Contains, 1);
	AddExpectedError(TEXT("SpawnActor failed: ObjectDefinition"), EAutomationExpectedErrorFlags::Contains, 1);
	TestNull(TEXT("Factory refuses an incomplete definition"),
		Sync->TestOnly_ReplaceActorFromDefinition(Original, NewObject<UObjectDefinition>()));
	if (TestTrue(TEXT("Factory refusal preserves original instance"), SavedActor.IsValid()))
	{
		TestTrue(TEXT("Original remains in its level"), Level->Actors.Contains(Original));
		TestEqual(TEXT("Original retains label"), Original->GetActorLabel(), Label);
		World->EditorDestroyActor(Original, false);
	}
	return true;
}

#endif
