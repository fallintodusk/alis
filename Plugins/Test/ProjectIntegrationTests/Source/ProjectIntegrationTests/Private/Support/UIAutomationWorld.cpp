// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "Support/UIAutomationWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Editor.h"
#include "Engine/World.h"
#include "GameMapsSettings.h"
#include "Misc/AutomationTest.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "Tests/ProjectEditorPlaySession.h"

bool ProjectUIAutomation::RunInPlayWorld(FAutomationTestBase& Test, TFunction<bool(UWorld*)> Run)
{
    if (UWorld* ExistingWorld = AutomationCommon::GetAnyGameWorld())
    {
        return Run(ExistingWorld);
    }

    if (!Test.TestNotNull(TEXT("An editor is required to start a UI play session"), GEditor))
    {
        return false;
    }

    FRequestPlaySessionParams Params;
    auto* Settings = NewObject<ULevelEditorPlaySettings>();
    Settings->SetPlayNetMode(PIE_Standalone);
    Settings->SetPlayNumberOfClients(1);
    Settings->SetRunUnderOneProcess(true);
    Settings->bLaunchSeparateServer = false;
    Params.EditorPlaySettings = Settings;
    Params.GlobalMapOverride = UGameMapsSettings::GetGameDefaultMap();
    Params.bAllowOnlineSubsystem = false;
    FAutomationTestFramework::Get().EnqueueLatentCommand(ProjectEditorAutomation::StartPIE(Params));

    auto RunAfterStartup = [&Test, Run = MoveTemp(Run)]()
    {
        UWorld* World = GEditor->PlayWorld;
        if (!Test.HasAnyErrors() && Test.TestNotNull(TEXT("PIE must provide a UI world"), World))
        {
            if (!Run(World) && !Test.HasAnyErrors())
            {
                Test.AddError(TEXT("UI test setup failed in PIE"));
            }
        }

        // Test bodies may have queued Slate paint and input checks. End our session after them.
        if (World)
        {
            auto EndSession = [OwnedWorld = TWeakObjectPtr<UWorld>(World)]()
            {
                if (OwnedWorld.IsValid() && GEditor->PlayWorld == OwnedWorld.Get())
                {
                    GEditor->EndPlayMap();
                }
                return true;
            };
            ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(MoveTemp(EndSession)));
        }
        return true;
    };
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(MoveTemp(RunAfterStartup)));
    return true;
}

#endif
