// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "JsonRefSync/JsonRefSyncSubsystem.h"
#include "JsonRefSync/JsonAssetRefFixer.h"
#include "SyncEvents.h"
#include "DefinitionSourceReader.h"
#include "SyncHashUtils.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Interfaces/IPluginManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Editor.h"

DEFINE_LOG_CATEGORY_STATIC(LogJsonRefSync, Log, All);
static const FName SyncOriginJsonRefSync(TEXT("JsonRefSync"));

void UJsonRefSyncSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// Hook asset registry rename delegate
	IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	AssetRegistry.OnAssetRenamed().AddUObject(this, &UJsonRefSyncSubsystem::OnAssetRenamed);

	UE_LOG(LogJsonRefSync, Log, TEXT("JsonRefSyncSubsystem initialized - listening for asset renames"));
}

void UJsonRefSyncSubsystem::Deinitialize()
{
	// Clear pending timer
	if (DebounceTimerHandle.IsValid() && GEditor)
	{
		GEditor->GetTimerManager()->ClearTimer(DebounceTimerHandle);
	}

	// Unhook delegate
	if (FAssetRegistryModule* Module = FModuleManager::GetModulePtr<FAssetRegistryModule>("AssetRegistry"))
	{
		if (IAssetRegistry* AssetRegistry = Module->TryGet())
		{
			AssetRegistry->OnAssetRenamed().RemoveAll(this);
		}
	}

	UE_LOG(LogJsonRefSync, Log, TEXT("JsonRefSyncSubsystem deinitialized"));

	Super::Deinitialize();
}

void UJsonRefSyncSubsystem::OnAssetRenamed(const FAssetData& NewAssetData, const FString& OldObjectPath)
{
	// Get new path from asset data
	FString NewObjectPath = NewAssetData.GetObjectPathString();

	// Skip if paths are the same (shouldn't happen but safety check)
	if (OldObjectPath == NewObjectPath)
	{
		return;
	}

	UE_LOG(LogJsonRefSync, Verbose, TEXT("Asset renamed: %s -> %s"), *OldObjectPath, *NewObjectPath);

	// A reused path still has its original meaning in an unrepaired file.
	auto AppendRename = [&](TMap<FString, FString>& Renames)
	{
		for (auto& Pair : Renames)
		{
			if (Pair.Value == OldObjectPath) Pair.Value = NewObjectPath;
		}
		if (!Renames.Contains(OldObjectPath)) Renames.Add(OldObjectPath, NewObjectPath);
	};
	AppendRename(PendingRenames);
	for (auto& Failed : FailedFileRenames) AppendRename(Failed.Value);

	// Start/reset debounce timer
	StartDebounceTimer();
}

void UJsonRefSyncSubsystem::StartDebounceTimer()
{
	if (!GEditor)
	{
		return;
	}

	// Clear existing timer if any
	if (DebounceTimerHandle.IsValid())
	{
		GEditor->GetTimerManager()->ClearTimer(DebounceTimerHandle);
	}

	// Set new timer
	GEditor->GetTimerManager()->SetTimer(
		DebounceTimerHandle,
		FTimerDelegate::CreateUObject(this, &UJsonRefSyncSubsystem::ProcessPendingRenames),
		DebounceDelay,
		false // Don't loop
	);
}

void UJsonRefSyncSubsystem::ProcessPendingRenamesNow()
{
	// Clear timer if running
	if (DebounceTimerHandle.IsValid() && GEditor)
	{
		GEditor->GetTimerManager()->ClearTimer(DebounceTimerHandle);
	}

	ProcessPendingRenames();
}

void UJsonRefSyncSubsystem::ProcessPendingRenames()
{
	if (PendingRenames.IsEmpty() && FailedFileRenames.IsEmpty())
	{
		return;
	}

	UE_LOG(LogJsonRefSync, Log, TEXT("=== Processing %d pending asset rename(s) ==="), PendingRenames.Num());

	// Log each rename mapping
	for (const auto& Pair : PendingRenames)
	{
		UE_LOG(LogJsonRefSync, Log, TEXT("  %s -> %s"), *Pair.Key, *Pair.Value);
	}

	TArray<FString> Roots, Files;
	if (!ReadAuthoringSources(Roots, Files)) return;

	// Fix references
	TMap<FString, FString> ChangedFileHashes;
	int32 FixedCount = 0;
	TMap<FString, TMap<FString, FString>> StillFailed;
	for (const FString& File : Files)
	{
		const auto* Prior = FailedFileRenames.Find(File);
		const auto& Renames = Prior ? *Prior : PendingRenames;
		if (Renames.IsEmpty()) continue;
		FString WrittenHash;
		const int32 Count = FJsonAssetRefFixer::FixReferencesInFile(File, Renames, WrittenHash);
		if (Count == INDEX_NONE)
		{
			StillFailed.Add(File, Renames);
		}
		else if (Count > 0)
		{
			FixedCount += Count;
			ChangedFileHashes.Add(File, MoveTemp(WrittenHash));
		}
	}
	FailedFileRenames = MoveTemp(StillFailed);
	PendingRenames.Reset();

	if (ChangedFileHashes.Num() > 0)
	{
		TArray<FSyncBatchFile> BatchFiles;
		BatchFiles.Reserve(ChangedFileHashes.Num());

		for (const auto& Pair : ChangedFileHashes)
		{
			FSyncBatchFile Entry;
			Entry.FilePath = FSyncHashUtils::NormalizeFilePath(Pair.Key);
			Entry.ContentHash = Pair.Value;
			BatchFiles.Add(MoveTemp(Entry));
		}

		UE_LOG(LogJsonRefSync, Log, TEXT("Sync batch applied (%s): %d file(s) updated"),
			*SyncOriginJsonRefSync.ToString(), BatchFiles.Num());
		for (const FSyncBatchFile& Entry : BatchFiles)
		{
			UE_LOG(LogJsonRefSync, Verbose, TEXT("  Sync updated: %s"), *Entry.FilePath);
		}

		FSyncEvents::OnSyncBatchApplied().Broadcast(SyncOriginJsonRefSync, BatchFiles);
	}

	// Show notification if any refs were fixed
	if (FixedCount > 0)
	{
		FNotificationInfo Info(FText::Format(
			NSLOCTEXT("JsonRefSync", "RefsFixedNotification", "Updated {0} JSON asset reference(s)"),
			FText::AsNumber(FixedCount)
		));
		Info.ExpireDuration = 5.0f;
		FSlateNotificationManager::Get().AddNotification(Info);

		UE_LOG(LogJsonRefSync, Log, TEXT("=== Fixed %d JSON asset reference(s) ==="), FixedCount);
	}
	else if (FailedFileRenames.IsEmpty())
	{
		UE_LOG(LogJsonRefSync, Log, TEXT("=== No JSON references needed updating ==="));
	}
}

TArray<FString> UJsonRefSyncSubsystem::GetJsonRootDirectories() const
{
	TArray<FString> Roots, Files;
	ReadAuthoringSources(Roots, Files);
	return Roots;
}

bool UJsonRefSyncSubsystem::ReadAuthoringSources(TArray<FString>& Roots, TArray<FString>& Files) const
{
	FString Options = TEXT("--authoring-owners");
	for (const TSharedRef<IPlugin>& Plugin : IPluginManager::Get().GetEnabledPlugins())
	{
		if (Plugin->GetLoadedFrom() == EPluginLoadedFrom::Project)
			Options += FString::Printf(TEXT(" \"%s\""), *Plugin->GetName());
	}
	TSharedPtr<FJsonObject> Batch;
	FString Error;
	if (!FDefinitionSourceReader::Read(Options, Batch, Error)
		|| !Batch->TryGetStringArrayField(TEXT("watchRoots"), Roots)
		|| !Batch->TryGetStringArrayField(TEXT("authoringFiles"), Files))
	{
		Roots.Reset();
		Files.Reset();
		UE_LOG(LogJsonRefSync, Warning, TEXT("Cannot discover authoring sources: %s"),
			Error.IsEmpty() ? TEXT("invalid reader response") : *Error);
		return false;
	}
	return true;
}
