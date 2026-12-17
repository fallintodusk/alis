#include "ProjectLoadingSubsystem.h"
#include "ProjectLoadingCompletionProbe.h"
#include "ProjectServiceLocator.h"
#include "ProjectLoadPhaseExecutor.h"
#include "Async/TaskGraphInterfaces.h"
#include "Engine/GameInstance.h"
#include "HAL/Event.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
class FQueuedWarmup final : public FProjectLoadPhaseExecutor
{
public:
	ELoadPhase GetPhase() const override { return ELoadPhase::Warmup; }
	FText GetPhaseName() const override { return FText::FromString(TEXT("Warmup")); }
	bool RequiresGameThread() const override
	{
		AwaitingGameThread->Trigger();
		return true;
	}
	FProjectPhaseResult Execute(FProjectPhaseContext&) override
	{
		++Executions;
		return FProjectPhaseResult::Success();
	}
	FEventRef AwaitingGameThread;
	int32 Executions = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectLoadingCancellationDrainTest,
	"ProjectLoading.Subsystem.Cancellation.DrainsWorker",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectLoadingCancellationDrainTest::RunTest(const FString&)
{
	auto* Loading = NewObject<UProjectLoadingSubsystem>(NewObject<UGameInstance>());
	Loading->InitializeComponents();
	const TSharedRef<FQueuedWarmup> Warmup = MakeShared<FQueuedWarmup>();
	Loading->PhaseExecutors.Add(Warmup);
	FLoadRequest Request;
	Request.MapAssetId = FPrimaryAssetId(TEXT("Map"), TEXT("CancellationTest"));
	const TSharedPtr<ILoadingHandle> First = Loading->StartLoad(Request);
	if (!TestTrue(TEXT("First request accepted"), First.IsValid()))
	{
		return false;
	}

	const FGraphEventRef FirstTask = Loading->PipelineTask;
	TestTrue(TEXT("Worker reached the game-thread handoff"), Warmup->AwaitingGameThread->Wait(10000));
	AddExpectedError(TEXT("LoadEventBroadcaster: Failed for"), EAutomationExpectedErrorFlags::Contains, 1);
	TestTrue(TEXT("Forced cancellation accepted"), First->Cancel(true));
	TestTrue(TEXT("Handle is cancelled immediately"), First->IsCancelled());
	TestFalse(TEXT("Shared executors cannot be reused until completion"), Loading->StartLoad(Request).IsValid());
	FTaskGraphInterface::Get().WaitUntilTaskCompletes(FirstTask, ENamedThreads::GameThread);
	TestTrue(TEXT("Queued completion preserves cancellation"), First->IsCancelled());
	TestEqual(TEXT("Cancelled warmup never ran"), Warmup->Executions, 0);

	Request.ExperienceName = TEXT("CompletedExperience");
	auto* Probe = NewObject<UProjectLoadingCompletionProbe>(Loading);
	Probe->NextRequest = Request;
	Probe->NextRequest.ExperienceName = TEXT("NextExperience");
	Loading->OnProgress.AddDynamic(Probe, &UProjectLoadingCompletionProbe::OnProgress);
	Loading->OnCompleted.AddDynamic(Probe, &UProjectLoadingCompletionProbe::OnCompleted);
	const TSharedPtr<ILoadingHandle> Second = Loading->StartLoad(Request);
	if (!TestTrue(TEXT("Next request accepted after drain"), Second.IsValid()))
	{
		return false;
	}
	const FGraphEventRef SecondTask = Loading->PipelineTask;
	Probe->ObservedHandle = Second;
	FTaskGraphInterface::Get().WaitUntilTaskCompletes(SecondTask, ENamedThreads::GameThread);
	Loading->OnProgress.RemoveDynamic(Probe, &UProjectLoadingCompletionProbe::OnProgress);
	Loading->OnCompleted.RemoveDynamic(Probe, &UProjectLoadingCompletionProbe::OnCompleted);
	TestTrue(TEXT("Next request completed independently"), Second->IsCompleted());
	TestEqual(TEXT("Next warmup ran once"), Warmup->Executions, 1);
	TestTrue(TEXT("Final progress reached the listener"), Probe->bSawFinalProgress);
	TestFalse(TEXT("Final progress cannot admit another load"), Probe->bAdmittedDuringProgress);
	TestEqual(TEXT("Completion identifies the original request"), Probe->CompletedExperience, Request.ExperienceName);
	TestFalse(TEXT("Completion cannot admit another load"), Probe->bAdmittedDuringCompletion);
	TestEqual(TEXT("Last loaded experience identifies the completed request"), Loading->GetLastLoadedExperienceName(), Request.ExperienceName);

	if (const FGraphEventRef UnexpectedTask = Loading->PipelineTask)
	{
		FTaskGraphInterface::Get().WaitUntilTaskCompletes(UnexpectedTask, ENamedThreads::GameThread);
	}
	Warmup->AwaitingGameThread->Reset();
	const TSharedPtr<ILoadingHandle> Last = Loading->StartLoad(Probe->NextRequest);
	if (!TestTrue(TEXT("Admission reopens after completion dispatch"), Last.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("Shutdown starts with a game-thread handoff pending"), Warmup->AwaitingGameThread->Wait(10000));
	const FGraphEventRef LastTask = Loading->PipelineTask;
	const int32 ExecutionsBeforeShutdown = Warmup->Executions;
	const auto PreviousService = FProjectServiceLocator::Resolve<ILoadingService>();
	AddExpectedError(TEXT("LoadEventBroadcaster: Failed for"), EAutomationExpectedErrorFlags::Contains, 1);
	Loading->Deinitialize();
	FProjectServiceLocator::Register<ILoadingService>(PreviousService);
	TestTrue(TEXT("Shutdown cancels the active handle"), Last->IsCancelled());
	TestTrue(TEXT("Shutdown drains pending work before returning"), LastTask->IsComplete());
	TestEqual(TEXT("Cancelled shutdown warmup never ran"), Warmup->Executions, ExecutionsBeforeShutdown);
	TestFalse(TEXT("Shutdown rejects subsequent requests"), Loading->StartLoad(Request).IsValid());
	return true;
}
#endif
