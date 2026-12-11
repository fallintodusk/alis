// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "ProjectDefinitionGenerator.h"
#include "ToolMenus.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "UObject/Package.h"
#include "UObject/ObjectSaveContext.h"

DEFINE_LOG_CATEGORY(LogProjectDefinitionGenerator);

// Forward declare menu functions
namespace DefinitionGeneratorMenu
{
	void RegisterMenus(void* Owner);
	void UnregisterMenus();
}

void FProjectDefinitionGeneratorModule::StartupModule()
{
	UE_LOG(LogProjectDefinitionGenerator, Log, TEXT("ProjectDefinitionGenerator module started"));

	PackageSavedHandle = UPackage::PackageSavedWithContextEvent.AddLambda(
		[this](const FString& File, UPackage*, FObjectPostSaveContext Context)
		{
			if (!Context.IsCooking() && !Context.IsFromAutoSave()) SavedPackageFiles.Add(File);
		});

	// Register menus after ToolMenus is ready
	UToolMenus::RegisterStartupCallback(
		FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FProjectDefinitionGeneratorModule::RegisterMenus)
	);
}

void FProjectDefinitionGeneratorModule::RefreshSavedPackageDependencies(IAssetRegistry& Registry)
{
	// Saved tags can be visible before the directory watcher has gathered the package imports.
	TArray<FString> Files = SavedPackageFiles.Array();
	SavedPackageFiles.Reset();
	Files.RemoveAll([](const FString& File) { return !FPaths::FileExists(File); });
	if (!Files.IsEmpty()) Registry.ScanModifiedAssetFiles(Files);
}

void FProjectDefinitionGeneratorModule::RegisterMenus()
{
	DefinitionGeneratorMenu::RegisterMenus(this);
}

void FProjectDefinitionGeneratorModule::ShutdownModule()
{
	UE_LOG(LogProjectDefinitionGenerator, Log, TEXT("ProjectDefinitionGenerator module shutdown"));

	if (UObjectInitialized())
	{
		UPackage::PackageSavedWithContextEvent.Remove(PackageSavedHandle);
		DefinitionGeneratorMenu::UnregisterMenus();
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
	}
}

IMPLEMENT_MODULE(FProjectDefinitionGeneratorModule, ProjectDefinitionGenerator)
