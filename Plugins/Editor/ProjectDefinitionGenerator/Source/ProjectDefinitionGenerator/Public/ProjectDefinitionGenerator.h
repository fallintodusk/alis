// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class IAssetRegistry;

DECLARE_LOG_CATEGORY_EXTERN(LogProjectDefinitionGenerator, Log, All);

class FProjectDefinitionGeneratorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	void RefreshSavedPackageDependencies(IAssetRegistry& Registry);

private:
	TSet<FString> SavedPackageFiles;
	FDelegateHandle PackageSavedHandle;
	void RegisterMenus();
};
