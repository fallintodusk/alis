// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "Modules/ModuleManager.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformFilemanager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Registry/RegisteredClassProviderRegistry.h"

DEFINE_LOG_CATEGORY_STATIC(LogProjectIntegrationTestsPersistent, Log, All);

class FProjectIntegrationTestsModule : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
        FRegisteredClassProviderRegistry::RegisterProviderModule(
            FPrimaryAssetType(TEXT("CapabilityComponent")),
            TEXT("ProjectIntegrationTests"));

        FString CaptureId;
        if (FParse::Value(FCommandLine::Get(), TEXT("-CharacterCaptureRunId="), CaptureId))
        {
            UE_LOG(LogProjectIntegrationTestsPersistent, Display, TEXT("Character capture ready %s"), *CaptureId);
        }

        FString Session;
        FGuid SessionId;
        if (!FParse::Value(FCommandLine::Get(), TEXT("-ProjectTestSession="), Session) ||
            !FGuid::ParseExact(Session, EGuidFormats::Digits, SessionId))
        {
            return;
        }

        // Other editors and commandlets never consume this session's commands.
        const FString Prefix = FPaths::ConvertRelativePathToFull(
            FPaths::ProjectDir() / TEXT("scripts/ue/artifacts/persistent") / Session);
        CommandPath = Prefix + TEXT(".command");
        ReadyPath = Prefix + TEXT(".ready");
        const FString Pid = FString::Printf(TEXT("%u"), FPlatformProcess::GetCurrentProcessId());
        if (!FFileHelper::SaveStringToFile(Pid, *ReadyPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        {
            UE_LOG(LogProjectIntegrationTestsPersistent, Error, TEXT("Cannot publish test session readiness"));
            return;
        }
        Watcher = FTSTicker::GetCoreTicker().AddTicker(
            FTickerDelegate::CreateRaw(this, &FProjectIntegrationTestsModule::PollCommandFile), 0.1f);
    }

    virtual void ShutdownModule() override
    {
        if (Watcher.IsValid())
        {
            FTSTicker::GetCoreTicker().RemoveTicker(Watcher);
            FPlatformFileManager::Get().GetPlatformFile().DeleteFile(*ReadyPath);
        }
    }

private:
    FString ReadyPath;
    FString CommandPath;
    FTSTicker::FDelegateHandle Watcher;

    bool PollCommandFile(float)
    {
        IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
        if (!GEngine || !Files.FileExists(*CommandPath))
        {
            return true;
        }

        // Writers publish by rename. Claim once before executing even if deletion is delayed.
        FString Contents;
        if (!FFileHelper::LoadFileToString(Contents, *CommandPath) || !Files.DeleteFile(*CommandPath))
        {
            return true;
        }

        TArray<FString> Lines;
        Contents.ParseIntoArrayLines(Lines);
        FGuid Request;
        if (Lines.Num() < 2 || !FGuid::ParseExact(Lines[0], EGuidFormats::Digits, Request))
        {
            UE_LOG(LogProjectIntegrationTestsPersistent, Error, TEXT("Invalid test session request"));
            return true;
        }
        UE_LOG(LogProjectIntegrationTestsPersistent, Display, TEXT("Request %s"), *Lines[0]);
        for (int32 Index = 1; Index < Lines.Num(); ++Index)
        {
            GEngine->Exec(nullptr, *Lines[Index]);
        }
        return true;
    }
};

IMPLEMENT_MODULE(FProjectIntegrationTestsModule, ProjectIntegrationTests)
