// License terms: see repository root LICENSE.
#include "Tests/ProjectEditorPlaySession.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "Misc/AutomationTest.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationTestSettings.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	class FStartProjectPlaySession final : public FWaitForMapToLoadCommand
	{
	public:
		FStartProjectPlaySession(const FRequestPlaySessionParams& InRequest, TFunction<void()> InTick)
			: Request(InRequest), Settings(InRequest.EditorPlaySettings.Get()), OnStartupTick(MoveTemp(InTick))
		{}

		~FStartProjectPlaySession() override
		{
			FEditorDelegates::PostPIEStarted.Remove(StartHandle);
			FEditorDelegates::EndPIE.Remove(EndHandle);
		}

		bool Update() override
		{
			if (!EndHandle.IsValid())
			{
				if (!GEditor || GEditor->IsPlaySessionInProgress() || !Settings.IsValid())
				{
					return Fail(TEXT("PIE automation requires an idle editor and valid play settings."));
				}
				StartHandle = FEditorDelegates::PostPIEStarted.AddLambda([this](bool) { bStarted = true; });
				EndHandle = FEditorDelegates::EndPIE.AddLambda([this](bool) { bEnded = true; });
				GEditor->RequestPlaySession(Request);
				GEditor->StartQueuedPlaySessionRequest();
			}
			if (OnStartupTick)
			{
				OnStartupTick();
			}
			if (bEnded || !GEditor)
			{
				return Fail(TEXT("PIE ended before match readiness."));
			}
			if (bStarted && GEditor->PlayWorld && FWaitForMapToLoadCommand::Update())
			{
				return true;
			}
			if (GetCurrentRunTime() > FMath::Max(1.0f, GetDefault<UAutomationTestSettings>()->PIEStartTimeoutSeconds))
			{
				return Fail(TEXT("Timed out waiting for the requested PIE session to start its match."));
			}
			return false;
		}

	private:
		static bool Fail(const TCHAR* Message)
		{
			if (FAutomationTestBase* Test = FAutomationTestFramework::Get().GetCurrentTest())
			{
				Test->AddError(Message);
			}
			else
			{
				UE_LOG(LogAutomationTestFramework, Error, TEXT("%s"), Message);
			}
			return true;
		}

		FRequestPlaySessionParams Request;
		TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
		TFunction<void()> OnStartupTick;
		FDelegateHandle StartHandle;
		FDelegateHandle EndHandle;
		bool bStarted = false;
		bool bEnded = false;
	};
}

TSharedRef<IAutomationLatentCommand> ProjectEditorAutomation::StartPIE(
	const FRequestPlaySessionParams& Request, TFunction<void()> OnStartupTick)
{
	return MakeShared<FStartProjectPlaySession>(Request, MoveTemp(OnStartupTick));
}
#endif
