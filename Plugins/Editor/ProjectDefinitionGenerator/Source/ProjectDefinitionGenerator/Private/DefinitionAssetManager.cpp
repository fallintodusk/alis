// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "DefinitionAssetManager.h"
#include "ProjectDefinitionGenerator.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/Package.h"
#include "Engine/Engine.h"
#include "Misc/PackageName.h"
#include "Misc/CommandLine.h"
#include "UObject/SavePackage.h"

TMap<FString, FAssetData> FDefinitionAssetManager::BuildAssetLookupMap(const FDefinitionTypeInfo& TypeInfo)
{
	TMap<FString, FAssetData> AssetMap;

	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
	IAssetRegistry& AssetRegistry = AssetRegistryModule.Get();

	FARFilter Filter;
	Filter.ClassPaths.Add(TypeInfo.DefinitionClass->GetClassPathName());
	Filter.PackagePaths.Add(FName(*TypeInfo.GeneratedContentPath));
	Filter.bRecursivePaths = true;

	TArray<FAssetData> AssetDataList;
	AssetRegistry.GetAssets(Filter, AssetDataList);

	for (const FAssetData& AssetData : AssetDataList)
	{
		AssetMap.Add(AssetData.AssetName.ToString(), AssetData);
	}

	return AssetMap;
}

UObject* FDefinitionAssetManager::FindExistingAsset(
	const FDefinitionTypeInfo& TypeInfo,
	const FString& AssetId,
	const TMap<FString, FAssetData>* CachedMap)
{
	// Use cached map if provided (batch operation)
	if (CachedMap)
	{
		if (const FAssetData* Found = CachedMap->Find(AssetId))
		{
			return Found->GetAsset();
		}
		return nullptr;
	}

	const auto Assets = BuildAssetLookupMap(TypeInfo);
	const FAssetData* Found = Assets.Find(AssetId);
	return Found ? Found->GetAsset() : nullptr;
}

namespace
{
constexpr ERenameFlags MoveFlags = REN_DontCreateRedirectors | REN_DoNotDirty | REN_NonTransactional;

FString Filename(const FString& PackageName)
{
	return FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
}

bool RemovePublishedFile(UPackage* Package)
{
	if (!IFileManager::Get().Delete(*Filename(Package->GetName()), true)) return false;
	FAssetRegistryModule::PackageDeleted(Package);
	return true;
}

bool Save(UObject* Asset)
{
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Args.Error = GWarn;
	UPackage* Package = Asset->GetOutermost();
	return UPackage::Save(Package, Asset, *Filename(Package->GetName()), Args).Result == ESavePackageResult::Success;
}

void CopyValues(UObject* From, UObject* To)
{
	UEngine::FCopyPropertiesForUnrelatedObjectsParams Params;
	Params.bDoDelta = false;
	Params.bNotifyObjectReplacement = false;
	UEngine::CopyPropertiesForUnrelatedObjects(From, To, Params);
}

void DiscardNew(UObject* Asset, bool bSaved, FString& Error)
{
	UPackage* Package = Asset->GetOutermost();
	if (bSaved)
	{
		if (!RemovePublishedFile(Package))
		{
			Error += TEXT("; could not remove new package ") + Package->GetName();
			return;
		}
		FAssetRegistryModule::AssetDeleted(Asset);
	}
	Asset->ClearFlags(RF_Public | RF_Standalone);
	const FName Discarded = MakeUniqueObjectName(GetTransientPackage(), Asset->GetClass());
	Asset->Rename(*Discarded.ToString(), GetTransientPackage(), MoveFlags);
	Asset->MarkAsGarbage();
	Package->SetDirtyFlag(false);
}

bool Occupied(const FString& PackageName)
{
	UPackage* Package = FindPackage(nullptr, *PackageName);
	return FPackageName::DoesPackageExist(PackageName)
		|| (Package && (Package->IsDirty() || StaticFindObject(UObject::StaticClass(), Package, *FPackageName::GetShortName(PackageName))));
}
}

bool FDefinitionAssetManager::CanRetire(TConstArrayView<UObject*> Assets, FString& Error)
{
	auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	if (FParse::Param(FCommandLine::Get(), TEXT("NoDependsGathering"))
		&& !FParse::Param(FCommandLine::Get(), TEXT("ForceDependsGathering")))
	{
		Error = TEXT("Cannot retire packages with Asset Registry dependency gathering disabled");
		return false;
	}
	Registry.SearchAllAssets(true);
	FModuleManager::GetModuleChecked<FProjectDefinitionGeneratorModule>("ProjectDefinitionGenerator").RefreshSavedPackageDependencies(Registry);
	if (Registry.IsGathering())
	{
		Error = TEXT("Cannot retire packages while the Asset Registry is gathering");
		return false;
	}
	for (UObject* Asset : Assets)
	{
		const FName Package = Asset->GetOutermost()->GetFName();
		TArray<FName> Referencers;
		if (!Registry.GetReferencers(Package, Referencers))
		{
			Error = TEXT("No Asset Registry dependency information for ") + Package.ToString();
			return false;
		}
		Referencers.Remove(Package);
		if (!Referencers.IsEmpty())
		{
			Referencers.Sort(FNameLexicalLess());
			Error = FString::Printf(TEXT("Migrate saved references before retiring %s: %s"), *Package.ToString(),
				*FString::JoinBy(Referencers, TEXT(", "), [](FName Name) { return Name.ToString(); }));
			return false;
		}
	}
	return true;
}

UObject* FDefinitionAssetManager::Publish(UObject* Candidate, UObject* Existing, const FString& PackageName,
	UObject* NewDependency, const FString& DependencyPackage, TFunctionRef<bool()> InputsCurrent, FString& Error)
{
	UPackage* Previous = Existing ? Existing->GetOutermost() : nullptr;
	const bool bMoving = Previous && Previous->GetName() != PackageName;
	if ((!Existing || bMoving) && Occupied(PackageName))
	{
		Error = TEXT("Destination already occupied: ") + PackageName;
		return nullptr;
	}
	if ((Previous && Previous->IsDirty()) || (NewDependency && Occupied(DependencyPackage)))
	{
		Error = TEXT("Unpublished changes or an occupied dependency for ") + PackageName;
		return nullptr;
	}

	if (bMoving && !CanRetire(MakeArrayView(&Existing, 1), Error)) return nullptr;
	if (!InputsCurrent()) return nullptr;

	// AbilitySets are immutable by content ID. Only a newly created dependency can be rolled back.
	UObject* Dependency = nullptr;
	if (NewDependency)
	{
		Dependency = NewObject<UObject>(CreatePackage(*DependencyPackage), NewDependency->GetClass(),
			FName(*FPackageName::GetShortName(DependencyPackage)), RF_Public | RF_Standalone, NewDependency);
		if (!Save(Dependency))
		{
			Error = TEXT("Failed to save dependency ") + DependencyPackage;
			DiscardNew(Dependency, false, Error);
			return nullptr;
		}
	}

	UPackage* Target = CreatePackage(*PackageName);
	const FString OldPath = Existing ? Existing->GetPathName() : FString();
	UObject* Snapshot = Existing ? DuplicateObject(Existing, GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), Existing->GetClass())) : nullptr;
	if (Snapshot) Snapshot->ClearFlags(RF_Public | RF_Standalone);
	UObject* Asset = Existing;
	const bool bMoved = bMoving && Asset->Rename(nullptr, Target, MoveFlags);
	bool bSaved = false;
	if (bMoving && !bMoved)
	{
		Error = TEXT("Cannot relocate ") + OldPath;
	}
	else
	{
		if (Asset) CopyValues(Candidate, Asset);
		else Asset = NewObject<UObject>(Target, Candidate->GetClass(), Candidate->GetFName(), RF_Public | RF_Standalone | RF_Transactional, Candidate);
		bSaved = Save(Asset);
		if (!bSaved) Error = TEXT("Failed to save definition ") + PackageName;
		else if (bMoving && !RemovePublishedFile(Previous))
			Error = TEXT("Cannot retire old package ") + Previous->GetName();
	}
	if (!Error.IsEmpty())
	{
		if (Existing)
		{
			if (bMoved && !Asset->Rename(nullptr, Previous, MoveFlags)) Error += TEXT("; could not restore ") + OldPath;
			CopyValues(Snapshot, Existing);
			Previous->SetDirtyFlag(false);
			if (bMoving && bSaved && !RemovePublishedFile(Target))
				Error += TEXT("; could not remove new package ") + PackageName;
			if (bMoved) Target->SetDirtyFlag(false);
		}
		else if (Asset) DiscardNew(Asset, bSaved, Error);
		if (Dependency) DiscardNew(Dependency, true, Error);
		return nullptr;
	}

	if (Dependency) FAssetRegistryModule::AssetCreated(Dependency);
	if (bMoved) FAssetRegistryModule::AssetRenamed(Asset, OldPath);
	else if (!Existing) FAssetRegistryModule::AssetCreated(Asset);
	return Asset;
}
