#if WITH_DEV_AUTOMATION_TESTS

#include "JsonRefSync/JsonRefSyncSubsystem.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Editor.h"
#include "Engine/Texture2D.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "SyncEvents.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPublisherReferenceRepairTest, "Project.AssetSync.Renames.DescriptorPublisher",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPublisherReferenceRepairTest::RunTest(const FString& Parameters)
{
	auto* Sync = GEditor->GetEditorSubsystem<UJsonRefSyncSubsystem>();
	const FString Name = TEXT("RepairTest") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectPluginsDir() / TEXT("Test") / Name);
	const FString Desc = Dir / (Name + TEXT(".uplugin"));
	const FString File = Dir / TEXT("Data/Design.json");
	const FString Schema = Dir / TEXT("Data/Schemas/protected.schema.json");
	auto& Disk = IFileManager::Get();
	auto& Plugins = IPluginManager::Get();
	if (!Sync || Disk.DirectoryExists(*Dir) || !Disk.MakeDirectory(*(Dir / TEXT("Data/Schemas")), true)) return false;
	ON_SCOPE_EXIT { Disk.DeleteDirectory(*Dir, false, true); };
	const FString Descriptor = FString::Printf(TEXT("{\"FileVersion\":3,\"CanContainContent\":false,\"ExplicitlyLoaded\":true,")
		TEXT("\"ProjectDefinitionSources\":{\"Audio\":{\"SourceSubDir\":\"\",\"GeneratedContentPath\":\"/%s/Presets\"}}}"), *Name);
	if (!FFileHelper::SaveStringToFile(Descriptor, *Desc) || !Plugins.AddToPluginsList(Desc)) return false;
	FText Reason;
	ON_SCOPE_EXIT { Plugins.RemoveFromPluginsList(Desc, &Reason); };
	if (!Plugins.MountExplicitlyLoadedPlugin(Name)) return false;
	ON_SCOPE_EXIT { Plugins.UnmountExplicitlyLoadedPlugin(Name, &Reason); };

	UPackage* Package = CreatePackage(*(TEXT("/Game/") + Name));
	UTexture2D* Target = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone);
	ON_SCOPE_EXIT
	{
		FAssetRegistryModule::AssetDeleted(Target);
		Target->ClearFlags(RF_Public | RF_Standalone);
		Target->MarkAsGarbage();
		Package->SetDirtyFlag(false);
	};
	const FString OldPath = TEXT("/Game/") + Name + TEXT("Old.") + Name + TEXT("Old");
	const FString MidPath = TEXT("/Game/") + Name + TEXT("Mid.") + Name + TEXT("Mid");
	const FString Source = FString::Printf(TEXT("{\"$schema\":\"Schemas/protected.schema.json\",\"asset\":\"%s\"}"), *OldPath);
	const FString Protected = FString::Printf(TEXT("{\"description\":\"%s\"}"), *OldPath);
	if (!FFileHelper::SaveStringToFile(Source, *File) || !FFileHelper::SaveStringToFile(Protected, *Schema)) return false;
	int32 Reports = 0;
	auto& Batch = FSyncEvents::OnSyncBatchApplied();
	const auto Handle = Batch.AddLambda([&](FName, const TArray<FSyncBatchFile>& Files)
	{
		for (const auto& Entry : Files)
			if (FPaths::IsSamePath(Entry.FilePath, File) && !Entry.ContentHash.IsEmpty()) ++Reports;
	});
	ON_SCOPE_EXIT { Batch.Remove(Handle); };

	const FString MidName = Name + TEXT("Mid");
	UTexture2D* Middle = NewObject<UTexture2D>(CreatePackage(*(TEXT("/Game/") + MidName)), *MidName, RF_Public | RF_Standalone);
	ON_SCOPE_EXIT
	{
		FAssetRegistryModule::AssetDeleted(Middle);
		Middle->ClearFlags(RF_Public | RF_Standalone);
		Middle->MarkAsGarbage();
	};
	FAssetRegistryModule::AssetRenamed(Middle, OldPath);
	FAssetRegistryModule::AssetRenamed(Target, MidPath);
	if (!FFileHelper::SaveStringToFile(Descriptor.Replace(TEXT("\"SourceSubDir\":\"\""), TEXT("\"SourceSubDir\":\"Missing\"")), *Desc)) return false;
	Sync->ProcessPendingRenamesNow();
	FString Actual;
	TestTrue(TEXT("Incomplete discovery preserves the source"), FFileHelper::LoadFileToString(Actual, *File) && Actual == Source);
	TestEqual(TEXT("Refusal emits no edit"), Reports, 0);
	if (!FFileHelper::SaveStringToFile(Descriptor, *Desc)) return false;
	const FString Broken = TEXT("{\"asset\":\"") + OldPath;
	if (!FFileHelper::SaveStringToFile(Broken, *File)) return false;
	Sync->ProcessPendingRenamesNow();
	TestEqual(TEXT("An unreadable edit remains pending"), Reports, 0);
	if (!FFileHelper::SaveStringToFile(Source, *File)) return false;
	Sync->ProcessPendingRenamesNow();
	TestTrue(TEXT("Retried rename reaches the final asset"), FFileHelper::LoadFileToString(Actual, *File)
		&& Actual.Contains(Target->GetPathName()) && !Actual.Contains(OldPath));
	TestTrue(TEXT("Schema in the same root is preserved"), FFileHelper::LoadFileToString(Actual, *Schema) && Actual == Protected);
	Sync->ProcessPendingRenamesNow();
	TestEqual(TEXT("One changed source notification"), Reports, 1);

	// Swap two occupied asset paths through a temporary name while one file is malformed.
	const FString OldName = Name + TEXT("Old");
	UTexture2D* Other = NewObject<UTexture2D>(CreatePackage(*(TEXT("/Game/") + OldName)), *OldName, RF_Public | RF_Standalone);
	ON_SCOPE_EXIT
	{
		FAssetRegistryModule::AssetDeleted(Other);
		Other->ClearFlags(RF_Public | RF_Standalone);
		Other->MarkAsGarbage();
	};
	const FString Failed = Dir / TEXT("Data/Second.json");
	if (!FFileHelper::SaveStringToFile(Broken, *Failed)) return false;
	FAssetRegistryModule::AssetRenamed(Middle, Target->GetPathName());
	FAssetRegistryModule::AssetRenamed(Target, OldPath);
	FAssetRegistryModule::AssetRenamed(Other, MidPath);
	Sync->ProcessPendingRenamesNow();
	FString Swapped;
	TestTrue(TEXT("Available file follows its asset across the swap"), FFileHelper::LoadFileToString(Swapped, *File)
		&& Swapped.Contains(OldPath));
	if (!FFileHelper::SaveStringToFile(Source, *Failed)) return false;
	Sync->ProcessPendingRenamesNow();
	TestTrue(TEXT("Retry repairs the other side of the swap"), FFileHelper::LoadFileToString(Actual, *Failed)
		&& Actual.Contains(Target->GetPathName()));
	TestTrue(TEXT("Retry preserves the previously repaired file"), FFileHelper::LoadFileToString(Actual, *File) && Actual == Swapped);
	return TestEqual(TEXT("Previously repaired file is published once for the swap"), Reports, 2);
}

#endif
