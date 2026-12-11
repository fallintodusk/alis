// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "DefinitionGeneratorEditorSubsystem.h"
#include "DefinitionAssetManager.h"
#include "DefinitionGeneratorSubsystem.h"
#include "DefinitionSourceScope.h"
#include "SyncEvents.h"
#include "SyncHashUtils.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "DirectoryWatcherModule.h"
#include "Interfaces/IPluginManager.h"
#include "IDirectoryWatcher.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopedSlowTask.h"
#include "TimerManager.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Editor.h"

DEFINE_LOG_CATEGORY_STATIC(LogDefinitionGeneratorEditor, Log, All);

void UDefinitionGeneratorEditorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	UE_LOG(LogDefinitionGeneratorEditor, Log, TEXT("DefinitionGeneratorEditorSubsystem initialized"));

	// Register for post engine init to run startup validation
	FCoreDelegates::GetOnPostEngineInit().AddUObject(this, &UDefinitionGeneratorEditorSubsystem::OnPostEngineInit);

	SyncBatchHandle = FSyncEvents::OnSyncBatchApplied().AddUObject(this, &UDefinitionGeneratorEditorSubsystem::OnSyncBatchApplied);
}

void UDefinitionGeneratorEditorSubsystem::Deinitialize()
{
	// Unregister directory watchers
	FDirectoryWatcherModule& DirectoryWatcherModule = FModuleManager::LoadModuleChecked<FDirectoryWatcherModule>("DirectoryWatcher");
	IDirectoryWatcher* DirectoryWatcher = DirectoryWatcherModule.Get();
	if (DirectoryWatcher)
	{
		for (const auto& Pair : DirectoryWatcherHandles)
		{
			DirectoryWatcher->UnregisterDirectoryChangedCallback_Handle(Pair.Key, Pair.Value);
		}
	}
	DirectoryWatcherHandles.Empty();

	// Clear timer
	if (GEditor && DebounceTimerHandle.IsValid())
	{
		GEditor->GetTimerManager()->ClearTimer(DebounceTimerHandle);
	}

	if (SyncBatchHandle.IsValid())
	{
		FSyncEvents::OnSyncBatchApplied().Remove(SyncBatchHandle);
		SyncBatchHandle.Reset();
	}

	FCoreDelegates::GetOnPostEngineInit().RemoveAll(this);
	if (FAssetRegistryModule* Module = FModuleManager::GetModulePtr<FAssetRegistryModule>("AssetRegistry"))
	{
		if (IAssetRegistry* Registry = Module->TryGet()) Registry->OnFilesLoaded().RemoveAll(this);
	}

	Super::Deinitialize();
}

void UDefinitionGeneratorEditorSubsystem::OnPostEngineInit()
{
	// First discover and register all manifests
	if (UDefinitionGeneratorSubsystem* Generator = UDefinitionGeneratorSubsystem::Get())
	{
		Generator->DiscoverAndRegisterManifests();
	}

	// Setup directory watchers for all registered types
	SetupDirectoryWatchers();

	// Wait for AssetRegistry to complete scan before validation
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
	IAssetRegistry& AssetRegistry = AssetRegistryModule.Get();

	if (AssetRegistry.IsLoadingAssets())
	{
		AssetRegistry.OnFilesLoaded().AddUObject(this, &UDefinitionGeneratorEditorSubsystem::OnAssetRegistryFilesLoaded);
		UE_LOG(LogDefinitionGeneratorEditor, Log, TEXT("Deferring startup validation until AssetRegistry scan completes"));
	}
	else
	{
		RunStartupValidation();
	}
}

void UDefinitionGeneratorEditorSubsystem::OnAssetRegistryFilesLoaded()
{
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
	AssetRegistryModule.Get().OnFilesLoaded().RemoveAll(this);

	RunStartupValidation();
}

void UDefinitionGeneratorEditorSubsystem::RunStartupValidation()
{
	TArray<FDefinitionValidationResult> Results = ValidateAll();

	// Count out-of-date per type
	OutOfDateCounts.Empty();
	PendingRegenerationFiles.Reset();
	for (const FDefinitionValidationResult& Result : Results)
	{
		if (Result.bNeedsRegeneration)
		{
			if (!Result.JsonPath.IsEmpty()) PendingRegenerationFiles.Add(Result.JsonPath);
			int32& Count = OutOfDateCounts.FindOrAdd(Result.TypeName);
			Count++;
		}
	}

	int32 TotalOutOfDate = GetTotalOutOfDateCount();
	if (TotalOutOfDate > 0 && !bStartupNotificationShown)
	{
		ShowOutOfDateNotification();
		bStartupNotificationShown = true;
	}
}

void UDefinitionGeneratorEditorSubsystem::SetupDirectoryWatchers()
{
	UDefinitionGeneratorSubsystem* Generator = UDefinitionGeneratorSubsystem::Get();
	if (!Generator)
	{
		return;
	}

	FDirectoryWatcherModule& DirectoryWatcherModule = FModuleManager::LoadModuleChecked<FDirectoryWatcherModule>("DirectoryWatcher");
	IDirectoryWatcher* DirectoryWatcher = DirectoryWatcherModule.Get();
	if (!DirectoryWatcher)
	{
		return;
	}

	TArray<FString> WatchDirs = Generator->GetSourceWatchRoots();
	TSet<FString> PluginRoots;
	for (const auto& Plugin : IPluginManager::Get().GetDiscoveredPlugins())
	{
		if (Plugin->GetLoadedFrom() != EPluginLoadedFrom::Project) continue;
		const FString Base = FPaths::ConvertRelativePathToFull(Plugin->GetBaseDir());
		PluginRoots.Add(Base);
		WatchDirs.AddUnique(Base);
		const FString Schemas = Base / TEXT("Data/Schemas");
		if (IFileManager::Get().DirectoryExists(*Schemas)) WatchDirs.AddUnique(Schemas);
	}
	for (auto It = DirectoryWatcherHandles.CreateIterator(); It; ++It)
	{
		if (!WatchDirs.Contains(It.Key()))
		{
			DirectoryWatcher->UnregisterDirectoryChangedCallback_Handle(It.Key(), It.Value());
			It.RemoveCurrent();
		}
	}
	for (const FString& SourceDir : WatchDirs)
	{
		if (SourceDir.IsEmpty() || DirectoryWatcherHandles.Contains(SourceDir))
		{
			continue;
		}

		FDelegateHandle Handle;
		DirectoryWatcher->RegisterDirectoryChangedCallback_Handle(
			SourceDir,
			IDirectoryWatcher::FDirectoryChanged::CreateUObject(this, &UDefinitionGeneratorEditorSubsystem::OnDirectoryChanged),
			Handle,
			PluginRoots.Contains(SourceDir) ? IDirectoryWatcher::WatchOptions::IgnoreChangesInSubtree : IDirectoryWatcher::WatchOptions::IncludeDirectoryChanges
		);

		if (Handle.IsValid())
		{
			DirectoryWatcherHandles.Add(SourceDir, Handle);
			UE_LOG(LogDefinitionGeneratorEditor, Log, TEXT("Watching directory: %s"), *SourceDir);
		}
	}
}

TArray<FDefinitionValidationResult> UDefinitionGeneratorEditorSubsystem::ValidateType(const FString& TypeName)
{
	TArray<FDefinitionValidationResult> Results;

	UDefinitionGeneratorSubsystem* Generator = UDefinitionGeneratorSubsystem::Get();
	if (!Generator)
	{
		UE_LOG(LogDefinitionGeneratorEditor, Warning, TEXT("ValidateType: DefinitionGeneratorSubsystem not available"));
		return Results;
	}

	FDefinitionSourceScope Scan(*Generator);
	if (!Generator->GetSourceScanError().IsEmpty())
	{
		FDefinitionValidationResult Issue;
		Issue.TypeName = TypeName;
		Issue.bNeedsRegeneration = true;
		Issue.Reason = Generator->GetSourceScanError();
		Results.Add(Issue);
		return Results;
	}

	for (const FString& Route : Generator->GetPublishingRoutes(TypeName)) Results.Append(ValidateRoute(Route));
	return Results;
}

TArray<FDefinitionValidationResult> UDefinitionGeneratorEditorSubsystem::ValidateRoute(const FString& TypeName)
{
	TArray<FDefinitionValidationResult> Results;
	auto* Generator = UDefinitionGeneratorSubsystem::Get();
	FDefinitionTypeInfo TypeInfo;
	if (!Generator->GetDefinitionTypeInfo(TypeName, TypeInfo))
	{
		UE_LOG(LogDefinitionGeneratorEditor, Warning, TEXT("ValidateType: Unknown type '%s'"), *TypeName);
		return Results;
	}

	const FString SourceDir = Generator->GetSourceDirectoryForType(TypeName);
	UE_LOG(LogDefinitionGeneratorEditor, Log, TEXT("[%s] Validating - SourceDir: %s"), *TypeName, *SourceDir);
	UE_LOG(LogDefinitionGeneratorEditor, Log, TEXT("[%s] SourceDir exists: %s"), *TypeName, IFileManager::Get().DirectoryExists(*SourceDir) ? TEXT("YES") : TEXT("NO"));

	const TArray<FString> JsonFiles = Generator->SourcesForType(TypeName);

	// Registry tags allow validation without loading a definition.
	const auto Assets = FDefinitionAssetManager::BuildAssetLookupMap(TypeInfo);

	for (const FString& JsonFile : JsonFiles)
	{
		FDefinitionValidationResult Result;
		Result.TypeName = TypeInfo.SemanticType;
		Result.JsonPath = JsonFile;

		Result.AssetId = Generator->SourceId(JsonFile);

		const FAssetData* FoundAssetData = Assets.Find(Result.AssetId);

		if (FoundAssetData)
		{
			// Read hash and version from asset registry tags (race-free)
			FString StoredHash;
			int32 StoredVersion = 0;

			FAssetTagValueRef HashTag = FoundAssetData->TagsAndValues.FindTag(*TypeInfo.HashPropertyName);
			if (HashTag.IsSet())
			{
				StoredHash = HashTag.GetValue();
			}

			FAssetTagValueRef VersionTag = FoundAssetData->TagsAndValues.FindTag(*TypeInfo.VersionPropertyName);
			if (VersionTag.IsSet())
			{
				FString VersionStr = VersionTag.GetValue();
				StoredVersion = FCString::Atoi(*VersionStr);
			}

			// Compare hash
			const FString& CurrentHash = Generator->SourceHash(JsonFile);
			if (!CurrentHash.IsEmpty())
			{
				const FString RecordedPath = FoundAssetData->GetTagValueRef<FString>(FName(*TypeInfo.SourcePathPropertyName));
				if (!FPaths::IsSamePath(SourceDir / RecordedPath, JsonFile))
				{
					Result.bNeedsRegeneration = true;
					Result.Reason = TEXT("Source path changed");
				}
				else if (StoredHash != CurrentHash)
				{
					Result.bNeedsRegeneration = true;
					Result.Reason = TEXT("JSON content changed");
					UE_LOG(LogDefinitionGeneratorEditor, Warning,
						TEXT("[%s] Hash mismatch for %s: stored='%s' computed='%s'"),
						*TypeName, *Result.AssetId, *StoredHash, *CurrentHash);
				}
				else if (StoredVersion != TypeInfo.GeneratorVersion)
				{
					Result.bNeedsRegeneration = true;
					Result.Reason = FString::Printf(TEXT("Generator version changed (%d vs %d)"),
						StoredVersion, TypeInfo.GeneratorVersion);
				}
			}
			else
			{
				Result.bNeedsRegeneration = true;
				Result.Reason = TEXT("Could not compute hash");
			}
		}
		else
		{
			Result.bNeedsRegeneration = true;
			Result.Reason = TEXT("No generated asset exists");
			UE_LOG(LogDefinitionGeneratorEditor, Warning,
				TEXT("[%s] No existing asset found for %s (expected in %s)"),
				*TypeName, *Result.AssetId, *TypeInfo.GeneratedContentPath);
		}

		Results.Add(Result);
	}

	// Log summary
	int32 OutOfDate = 0;
	for (const FDefinitionValidationResult& Result : Results)
	{
		if (Result.bNeedsRegeneration)
		{
			OutOfDate++;
		}
	}

	UE_LOG(LogDefinitionGeneratorEditor, Log, TEXT("[%s] Validation: %d total, %d out of date"), *TypeName, Results.Num(), OutOfDate);

	return Results;
}

TArray<FDefinitionValidationResult> UDefinitionGeneratorEditorSubsystem::ValidateAll()
{
	TArray<FDefinitionValidationResult> AllResults;

	UDefinitionGeneratorSubsystem* Generator = UDefinitionGeneratorSubsystem::Get();
	if (!Generator)
	{
		return AllResults;
	}

	FDefinitionSourceScope Scan(*Generator);
	if (!Generator->GetSourceScanError().IsEmpty()) return ValidateType(FString());
	TArray<FString> TypeNames = Generator->GetRegisteredTypeNames();
	for (const FString& TypeName : TypeNames)
	{
		AllResults.Append(ValidateType(TypeName));
	}

	return AllResults;
}

int32 UDefinitionGeneratorEditorSubsystem::RegenerateChanged(const FString& TypeName)
{
	UDefinitionGeneratorSubsystem* Generator = UDefinitionGeneratorSubsystem::Get();
	if (!Generator)
	{
		return 0;
	}

	FDefinitionSourceScope Scan(*Generator);
	// Generator broadcasts OnDefinitionRegenerated for each regenerated asset
	// DefinitionActorSyncSubsystem (ProjectPlacementEditor) handles actor updates
	TArray<FDefinitionGenerationResult> Results = Generator->GenerateAllForType(TypeName, false);

	int32 Regenerated = 0;
	for (const FDefinitionGenerationResult& Result : Results)
	{
		if (Result.bSuccess && !Result.bSkipped)
		{
			Regenerated++;
		}
	}

	if (!Results.ContainsByPredicate([](const auto& Row) { return !Row.bSuccess; }))
	{
		CleanupOrphans(TypeName);
		if (Generator->GetSourceScanError().IsEmpty()) OutOfDateCounts.Remove(TypeName);
	}
	UE_LOG(LogDefinitionGeneratorEditor, Log, TEXT("[%s] Regenerated %d items"), *TypeName, Regenerated);
	return Regenerated;
}

int32 UDefinitionGeneratorEditorSubsystem::RegenerateAll(const FString& TypeName)
{
	UDefinitionGeneratorSubsystem* Generator = UDefinitionGeneratorSubsystem::Get();
	if (!Generator)
	{
		return 0;
	}

	FDefinitionSourceScope Scan(*Generator);
	// Generator broadcasts OnDefinitionRegenerated for each regenerated asset
	// DefinitionActorSyncSubsystem (ProjectPlacementEditor) handles actor updates
	TArray<FDefinitionGenerationResult> Results = Generator->GenerateAllForType(TypeName, true);

	int32 Regenerated = 0;
	for (const FDefinitionGenerationResult& Result : Results)
	{
		if (Result.bSuccess)
		{
			Regenerated++;
		}
	}

	if (!Results.ContainsByPredicate([](const auto& Row) { return !Row.bSuccess; }))
	{
		CleanupOrphans(TypeName);
		if (Generator->GetSourceScanError().IsEmpty()) OutOfDateCounts.Remove(TypeName);
	}
	UE_LOG(LogDefinitionGeneratorEditor, Log, TEXT("[%s] Force regenerated %d items"), *TypeName, Regenerated);
	return Regenerated;
}

int32 UDefinitionGeneratorEditorSubsystem::CleanupOrphans(const FString& TypeName)
{
	UDefinitionGeneratorSubsystem* Generator = UDefinitionGeneratorSubsystem::Get();
	if (!Generator)
	{
		return 0;
	}
	return Generator->CleanupOrphanedAssets(TypeName);
}

void UDefinitionGeneratorEditorSubsystem::OpenSourceFolder(const FString& TypeName)
{
	UDefinitionGeneratorSubsystem* Generator = UDefinitionGeneratorSubsystem::Get();
	if (!Generator)
	{
		return;
	}

	TSet<FString> Directories;
	for (const FString& Route : Generator->GetPublishingRoutes(TypeName))
	{
		Directories.Add(Generator->GetSourceDirectoryForType(Route));
	}
	for (const FString& SourceDir : Directories)
	{
		if (!SourceDir.IsEmpty()) FPlatformProcess::ExploreFolder(*SourceDir);
	}
}

int32 UDefinitionGeneratorEditorSubsystem::GetOutOfDateCount(const FString& TypeName) const
{
	const int32* Count = OutOfDateCounts.Find(TypeName);
	return Count ? *Count : 0;
}

int32 UDefinitionGeneratorEditorSubsystem::GetTotalOutOfDateCount() const
{
	int32 Total = 0;
	for (const auto& Pair : OutOfDateCounts)
	{
		Total += Pair.Value;
	}
	return Total;
}

void UDefinitionGeneratorEditorSubsystem::OnDirectoryChanged(const TArray<FFileChangeData>& FileChanges)
{
	for (const FFileChangeData& Change : FileChanges)
	{
		// Source and schema edits invalidate the same batch.
		if (Change.Filename.EndsWith(TEXT(".json")) || Change.Filename.EndsWith(TEXT(".uplugin")))
		{
			const FString NormalizedFilename = FSyncHashUtils::NormalizeFilePath(Change.Filename);
			DirtyFiles.Add(NormalizedFilename);
			UE_LOG(LogDefinitionGeneratorEditor, Verbose, TEXT("JSON file changed: %s"), *NormalizedFilename);
		}
	}

	// Debounce: wait 0.5s before processing
	if (DirtyFiles.Num() > 0 && GEditor)
	{
		GEditor->GetTimerManager()->ClearTimer(DebounceTimerHandle);
		GEditor->GetTimerManager()->SetTimer(
			DebounceTimerHandle,
			FTimerDelegate::CreateUObject(this, &UDefinitionGeneratorEditorSubsystem::ProcessDirtyFiles),
			0.5f,
			false
		);
	}
}

void UDefinitionGeneratorEditorSubsystem::ProcessDirtyFiles()
{
	if (DirtyFiles.Num() == 0)
	{
		return;
	}

	if (IgnoredFiles.Num() > 0)
	{
		for (auto It = DirtyFiles.CreateIterator(); It; ++It)
		{
			const FSyncIgnoredFile* IgnoreEntry = IgnoredFiles.Find(*It);
			if (!IgnoreEntry)
			{
				continue;
			}

			const FString CurrentHash = UDefinitionGeneratorSubsystem::ComputeFileHash(*It);
			if (!CurrentHash.IsEmpty() && CurrentHash == IgnoreEntry->ContentHash)
			{
				UE_LOG(LogDefinitionGeneratorEditor, Log, TEXT("Ignoring sync change (%s): %s"),
					*IgnoreEntry->Origin.ToString(), **It);
				IgnoredFiles.Remove(*It);
				It.RemoveCurrent();
			}
			else
			{
				UE_LOG(LogDefinitionGeneratorEditor, Log, TEXT("Sync hash mismatch (%s). Processing file: %s"),
					*IgnoreEntry->Origin.ToString(), **It);
				IgnoredFiles.Remove(*It);
			}
		}
	}

	if (DirtyFiles.Num() == 0)
	{
		return;
	}

	UE_LOG(LogDefinitionGeneratorEditor, Log, TEXT("Watcher detected %d file changes, running full validation"), DirtyFiles.Num());

	// Snapshot previous pending set (normalized) before recomputing
	TSet<FString> PreviousPendingFiles;
	for (const FString& File : PendingRegenerationFiles)
	{
		PreviousPendingFiles.Add(FSyncHashUtils::NormalizeFilePath(File));
	}

	DirtyFiles.Empty();

	TArray<FDefinitionValidationResult> Results = ValidateAll();
	SetupDirectoryWatchers();
	if (const auto* Generator = UDefinitionGeneratorSubsystem::Get(); Generator && !Generator->GetSourceScanError().IsEmpty())
	{
		FNotificationInfo Notice(FText::FromString(Generator->GetSourceScanError()));
		FSlateNotificationManager::Get().AddNotification(Notice);
		return;
	}

	TArray<FString> NewPendingFiles;
	TMap<FString, int32> NewOutOfDateCounts;

	for (const FDefinitionValidationResult& Result : Results)
	{
		if (Result.bNeedsRegeneration)
		{
			NewPendingFiles.Add(Result.JsonPath);
			int32& Count = NewOutOfDateCounts.FindOrAdd(Result.TypeName);
			Count++;
		}
	}

	// Schema-only changes can put an unchanged source into the pending set.
	bool bHasNewOutOfDateFiles = false;
	for (const FString& File : NewPendingFiles)
	{
		const FString NormalizedFile = FSyncHashUtils::NormalizeFilePath(File);
		if (!PreviousPendingFiles.Contains(NormalizedFile))
		{
			bHasNewOutOfDateFiles = true;
			break;
		}
	}

	if (bHasNewOutOfDateFiles)
	{
		bDismissedUntilChange = false;
	}

	PendingRegenerationFiles = MoveTemp(NewPendingFiles);
	OutOfDateCounts = MoveTemp(NewOutOfDateCounts);

	int32 TotalOutOfDate = PendingRegenerationFiles.Num();
	if (TotalOutOfDate > 0)
	{
		// Build a user-friendly message with file names
		FString FileList;
		for (int32 i = 0; i < FMath::Min(TotalOutOfDate, 3); ++i)
		{
			if (!FileList.IsEmpty())
			{
				FileList += TEXT(", ");
			}
			FileList += FPaths::GetBaseFilename(PendingRegenerationFiles[i]);
		}
		if (TotalOutOfDate > 3)
		{
			FileList += FString::Printf(TEXT(" (+%d more)"), TotalOutOfDate - 3);
		}

		// Show notification only if user hasn't dismissed
		if (!bDismissedUntilChange)
		{
			ShowChangedFilesNotification(TotalOutOfDate, FileList);
		}
		// else: user dismissed -- stay quiet until genuinely new files appear
	}
}

void UDefinitionGeneratorEditorSubsystem::OnSyncBatchApplied(FName Origin, const TArray<FSyncBatchFile>& ChangedFiles)
{
	if (ChangedFiles.Num() == 0)
	{
		return;
	}

	UE_LOG(LogDefinitionGeneratorEditor, Log, TEXT("Received sync batch (%s): %d file(s)"),
		*Origin.ToString(), ChangedFiles.Num());

	for (const FSyncBatchFile& FileEntry : ChangedFiles)
	{
		FSyncIgnoredFile IgnoreEntry;
		IgnoreEntry.Origin = Origin;
		IgnoreEntry.ContentHash = FileEntry.ContentHash;
		IgnoredFiles.Add(FSyncHashUtils::NormalizeFilePath(FileEntry.FilePath), MoveTemp(IgnoreEntry));

		UE_LOG(LogDefinitionGeneratorEditor, Verbose, TEXT("Will ignore sync change (%s): %s"),
			*Origin.ToString(), *FileEntry.FilePath);
	}
}

void UDefinitionGeneratorEditorSubsystem::ShowOutOfDateNotification()
{
	if (bDismissedUntilChange)
	{
		return;
	}

	if (TSharedPtr<SNotificationItem> Existing = ActiveNotification.Pin())
	{
		Existing->SetCompletionState(SNotificationItem::CS_None);
		Existing->ExpireAndFadeout();
	}

	int32 TotalCount = GetTotalOutOfDateCount();
	FString TypeBreakdown;
	for (const auto& Pair : OutOfDateCounts)
	{
		if (!TypeBreakdown.IsEmpty())
		{
			TypeBreakdown += TEXT(", ");
		}
		TypeBreakdown += FString::Printf(TEXT("%s: %d"), *Pair.Key, Pair.Value);
	}

	FNotificationInfo Info(FText::Format(
		NSLOCTEXT("DefinitionGenerator", "OutOfDateNotification", "Definitions out of date: {0} ({1})"),
		FText::AsNumber(TotalCount),
		FText::FromString(TypeBreakdown)
	));

	// No ExpireDuration: with bFireAndForget=false the auto-fade timer
	// disables button hit-testing before the user can click Dismiss.
	Info.bFireAndForget = false;
	Info.bUseSuccessFailIcons = false;
	Info.FadeOutDuration = 1.0f;

	Info.ButtonDetails.Add(FNotificationButtonInfo(
		NSLOCTEXT("DefinitionGenerator", "RegenerateButton", "Regenerate All"),
		NSLOCTEXT("DefinitionGenerator", "RegenerateTooltip", "Regenerate all out-of-date definitions"),
		FSimpleDelegate::CreateUObject(this, &UDefinitionGeneratorEditorSubsystem::OnRegenerateChangedFilesClicked)
	));

	Info.ButtonDetails.Add(FNotificationButtonInfo(
		NSLOCTEXT("DefinitionGenerator", "DismissButton", "Dismiss"),
		NSLOCTEXT("DefinitionGenerator", "DismissTooltip", "Dismiss this notification"),
		FSimpleDelegate::CreateUObject(this, &UDefinitionGeneratorEditorSubsystem::OnDismissClicked)
	));

	TSharedPtr<SNotificationItem> Notification = FSlateNotificationManager::Get().AddNotification(Info);
	if (Notification.IsValid())
	{
		Notification->SetCompletionState(SNotificationItem::CS_Pending);
		ActiveNotification = Notification;
	}
}

void UDefinitionGeneratorEditorSubsystem::OnDismissClicked()
{
	bDismissedUntilChange = true;

	if (TSharedPtr<SNotificationItem> Notification = ActiveNotification.Pin())
	{
		Notification->SetCompletionState(SNotificationItem::CS_None);
		Notification->ExpireAndFadeout();
	}
	ActiveNotification.Reset();
}

void UDefinitionGeneratorEditorSubsystem::ShowChangedFilesNotification(int32 FileCount, const FString& FileList)
{
	if (TSharedPtr<SNotificationItem> Existing = ActiveNotification.Pin())
	{
		Existing->SetCompletionState(SNotificationItem::CS_None);
		Existing->ExpireAndFadeout();
	}

	FNotificationInfo Info(FText::Format(
		NSLOCTEXT("DefinitionGenerator", "ChangedFilesNotification", "{0} definition(s) changed: {1}"),
		FText::AsNumber(FileCount),
		FText::FromString(FileList)
	));

	// No ExpireDuration: auto-fade disables button hit-testing (see ShowOutOfDateNotification)
	Info.bFireAndForget = false;
	Info.bUseSuccessFailIcons = false;
	Info.FadeOutDuration = 1.0f;

	Info.ButtonDetails.Add(FNotificationButtonInfo(
		NSLOCTEXT("DefinitionGenerator", "RegenerateChangedButton", "Regenerate"),
		NSLOCTEXT("DefinitionGenerator", "RegenerateChangedTooltip", "Regenerate only the changed definitions"),
		FSimpleDelegate::CreateUObject(this, &UDefinitionGeneratorEditorSubsystem::OnRegenerateChangedFilesClicked)
	));

	Info.ButtonDetails.Add(FNotificationButtonInfo(
		NSLOCTEXT("DefinitionGenerator", "DismissChangedButton", "Dismiss"),
		NSLOCTEXT("DefinitionGenerator", "DismissChangedTooltip", "Dismiss this notification"),
		FSimpleDelegate::CreateUObject(this, &UDefinitionGeneratorEditorSubsystem::OnDismissClicked)
	));

	TSharedPtr<SNotificationItem> Notification = FSlateNotificationManager::Get().AddNotification(Info);
	if (Notification.IsValid())
	{
		Notification->SetCompletionState(SNotificationItem::CS_Pending);
		ActiveNotification = Notification;
	}
}

void UDefinitionGeneratorEditorSubsystem::OnRegenerateChangedFilesClicked()
{
	auto* Generator = UDefinitionGeneratorSubsystem::Get();
	if (!Generator) return;
	FDefinitionSourceScope Scan(*Generator);
	FString Failure = Generator->GetSourceScanError();
	int32 Regenerated = 0;
	if (Failure.IsEmpty())
	{
		TArray<FString> FailedFiles;
		for (const FString& File : PendingRegenerationFiles)
		{
			const auto Result = Generator->GenerateFromJson(Generator->SourceType(File), File, false);
			if (!Result.bSuccess)
			{
				FailedFiles.Add(File);
				if (Failure.IsEmpty()) Failure = Result.ErrorMessage;
				continue;
			}
			if (!Result.bSkipped) ++Regenerated;
			if (int32* Count = OutOfDateCounts.Find(Result.TypeName))
			{
				if (--*Count <= 0) OutOfDateCounts.Remove(Result.TypeName);
			}
		}
		PendingRegenerationFiles = MoveTemp(FailedFiles);
	}
	if (!Failure.IsEmpty())
	{
		ShowChangedFilesNotification(PendingRegenerationFiles.Num(), Failure);
		return;
	}
	if (TSharedPtr<SNotificationItem> Notification = ActiveNotification.Pin())
	{
		Notification->SetCompletionState(SNotificationItem::CS_Success);
		Notification->ExpireAndFadeout();
	}
	ActiveNotification.Reset();
	FNotificationInfo Info(FText::Format(
		NSLOCTEXT("DefinitionGenerator", "RegeneratedChangedNotification", "Regenerated {0} definition(s)"),
		FText::AsNumber(Regenerated)));
	Info.ExpireDuration = 3.0f;
	FSlateNotificationManager::Get().AddNotification(Info);
}
