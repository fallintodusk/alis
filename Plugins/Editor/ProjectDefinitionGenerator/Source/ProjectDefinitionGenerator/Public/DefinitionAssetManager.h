// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/AssetData.h"
#include "DefinitionTypeInfo.h"

/**
 * Asset manager for definition assets.
 * Handles find, create, save operations.
 *
 * SOLID: Single responsibility - only asset CRUD operations.
 * Extracted from UDefinitionGeneratorSubsystem for maintainability.
 */
class PROJECTDEFINITIONGENERATOR_API FDefinitionAssetManager
{
public:
	/**
	 * Build asset lookup map for batch operations.
	 * @param TypeInfo Type configuration
	 * @return Map of AssetName -> FAssetData
	 */
	static TMap<FString, FAssetData> BuildAssetLookupMap(const FDefinitionTypeInfo& TypeInfo);

	/**
	 * Find existing asset by ID.
	 * @param TypeInfo Type configuration
	 * @param AssetId Asset ID to find
	 * @param CachedMap Optional cached lookup map for batch operations
	 * @return Existing asset or nullptr
	 */
	static UObject* FindExistingAsset(
		const FDefinitionTypeInfo& TypeInfo,
		const FString& AssetId,
		const TMap<FString, FAssetData>* CachedMap = nullptr);

	/** Verify saved external package references before removing any accepted package path. */
	static bool CanRetire(TConstArrayView<UObject*> Assets, FString& Error);

	/** Publish validated values into the accepted object. Returns null on refusal. */
	static UObject* Publish(UObject* Candidate, UObject* Existing, const FString& PackageName,
		UObject* NewDependency, const FString& DependencyPackage, TFunctionRef<bool()> InputsCurrent, FString& Error);
};
