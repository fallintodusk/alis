// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Data/ObjectDefinition.h"
#include "DefinitionActorSyncSubsystem.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Template/Interactable/InteractableActor.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDefinitionIdleEditorReapplyTest,
	"ProjectIntegrationTests.Definitions.Sync.IdleEditorReapply",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDefinitionIdleEditorReapplyTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper Fixture;
	if (!TestTrue(TEXT("Create an idle editor world"), Fixture.CreateTestWorld(EWorldType::EditorPreview)))
	{
		return false;
	}
	AInteractableActor* Actor = Fixture.GetTestWorld()->SpawnActor<AInteractableActor>();
	auto* Sync = GEditor->GetEditorSubsystem<UDefinitionActorSyncSubsystem>();
	if (!TestNotNull(TEXT("Definition host"), Actor) || !TestNotNull(TEXT("Editor sync"), Sync))
	{
		return false;
	}
	UObjectDefinition* Definition = NewObject<UObjectDefinition>();
	Definition->ObjectId = TEXT("IdleEditorReapply");
	Definition->DefinitionContentHash = TEXT("Updated");

	TGuardValue<bool> OutsideEditorScript(GAllowActorScriptExecutionInEditor, false);
	TestTrue(TEXT("Countdown dispatch reaches the host in an idle world"),
		Sync->TestOnly_ApplyDefinitionToActor(Actor, Definition));
	TestEqual(TEXT("Host accepted the new content"),
		Actor->GetHostedAppliedContentHash_Implementation(), Definition->DefinitionContentHash);
	return true;
}
#endif
