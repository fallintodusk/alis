// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "AssetRegistry/AssetData.h"
#include "UObject/SoftObjectPath.h"
#include "DefinitionTypeInfo.h"
#include "DefinitionGeneratorSubsystem.generated.h"

class UObjectDefinition;
class UProjectAbilitySet;

// NOTE: FOnDefinitionRegenerated delegate is in ProjectEditorCore/DefinitionEvents.h
// This module broadcasts to FDefinitionEvents::OnDefinitionRegenerated()
// Subscribers (e.g., ProjectPlacementEditor) subscribe there - no direct dependency

/**
 * Result of generating a single definition asset.
 */
USTRUCT(BlueprintType)
struct FDefinitionGenerationResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	FString TypeName;

	UPROPERTY(BlueprintReadOnly)
	FString AssetId;

	UPROPERTY(BlueprintReadOnly)
	FString SourcePath;

	UPROPERTY(BlueprintReadOnly)
	bool bSuccess = false;

	UPROPERTY(BlueprintReadOnly)
	FString ErrorMessage;

	UPROPERTY(BlueprintReadOnly)
	bool bSkipped = false;
};

/**
 * Universal definition generator subsystem.
 *
 * Data-driven architecture: plugins provide only:
 * - Runtime definition class (e.g., UObjectDefinition)
 * - Source JSON data files
 * - JSON Schema with x-alis-generator extension: Data/Schemas/<type>.schema.json
 *
 * This subsystem auto-discovers schemas and handles all generation:
 * - JSON parsing via reflection + field mappings from x-alis-generator block
 * - Hash-based incremental generation
 * - Path hierarchy preservation (Content mirrors Data structure)
 * - Orphan cleanup
 * - Asset save/load with redirectors
 *
 * Schemas are discovered automatically from enabled plugins.
 * No C++ registration code needed in resource plugins.
 */
UCLASS()
class PROJECTDEFINITIONGENERATOR_API UDefinitionGeneratorSubsystem : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	/** Get the singleton instance */
	static UDefinitionGeneratorSubsystem* Get();

	//~ Begin USubsystem Interface
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~ End USubsystem Interface

#if WITH_DEV_AUTOMATION_TESTS
	// Disposable native automation fixtures. Production publishers declare routes in their descriptor.
	void RegisterDefinitionType(const FString& TypeName, const FDefinitionTypeInfo& Info);
	void UnregisterDefinitionType(const FString& TypeName);
#endif

	/**
	 * Get registered type info.
	 */
	UFUNCTION(BlueprintPure, Category = "DefinitionGenerator")
	bool GetDefinitionTypeInfo(const FString& TypeName, FDefinitionTypeInfo& OutInfo) const;

	/**
	 * Get all registered type names.
	 */
	UFUNCTION(BlueprintPure, Category = "DefinitionGenerator")
	TArray<FString> GetRegisteredTypeNames() const;

	/**
	 * Generate all assets for a specific type.
	 * @param TypeName The registered type name
	 * @param bForceRegenerate If true, regenerate all even if hash matches
	 * @return Array of generation results
	 */
	UFUNCTION(BlueprintCallable, Category = "DefinitionGenerator")
	TArray<FDefinitionGenerationResult> GenerateAllForType(const FString& TypeName, bool bForceRegenerate = false);

	/**
	 * Generate all assets for all registered types.
	 */
	UFUNCTION(BlueprintCallable, Category = "DefinitionGenerator")
	TArray<FDefinitionGenerationResult> GenerateAll(bool bForceRegenerate = false);

	/**
	 * Generate a single asset from JSON file.
	 */
	UFUNCTION(BlueprintCallable, Category = "DefinitionGenerator")
	FDefinitionGenerationResult GenerateFromJson(const FString& TypeName, const FString& JsonFilePath, bool bForceRegenerate = false);

	/**
	 * Delete orphaned generated assets for a type.
	 */
	UFUNCTION(BlueprintCallable, Category = "DefinitionGenerator")
	int32 CleanupOrphanedAssets(const FString& TypeName);

	/**
	 * Find existing asset by ID for a type.
	 * @param TypeName The registered type name
	 * @param AssetId The asset ID to find
	 * @return The existing asset or nullptr if not found
	 */
	UFUNCTION(BlueprintCallable, Category = "DefinitionGenerator")
	UObject* FindExistingAssetForType(const FString& TypeName, const FString& AssetId);

	/**
	 * Compute MD5 hash of file contents (normalized line endings).
	 */
	UFUNCTION(BlueprintPure, Category = "DefinitionGenerator")
	static FString ComputeFileHash(const FString& FilePath);

	/**
	 * Discover and register all definition types from plugin schemas.
	 * Scans enabled plugins for Data/Schemas/*.schema.json files with x-alis-generator block.
	 * Interactive startup requests this scan. Explicit generation owns its own source batch.
	 */
	UFUNCTION(BlueprintCallable, Category = "DefinitionGenerator")
	void DiscoverAndRegisterManifests();

	/**
	 * Get the source directory path for a registered type.
	 * @param TypeName The registered type name
	 * @return Full disk path to the source JSON directory
	 */
	UFUNCTION(BlueprintPure, Category = "DefinitionGenerator")
	FString GetSourceDirectoryForType(const FString& TypeName) const;

	TArray<FString> GetPublishingRoutes(const FString& Type) const;
	FString PublishingRouteForAsset(const UObject& Asset) const;
	FString SourceType(const FString& Path) const;
	TArray<FString> SourcesForType(const FString& Type) const;
	const TArray<FString>& GetSourceWatchRoots() const { return SourceWatchRoots; }
	const FString& SourceId(const FString& Path) const { return SourceIds.FindChecked(Path); }
	const FString& SourceHash(const FString& Path) const { return SourceHashes.FindChecked(Path); }
	const FString& GetSourceScanError() const { return SourceScanError; }

private:
	friend class FDefinitionSourceScope;
	void ReadSourceScan();
	bool InputsCurrent(const FString& Source, FString& Error) const;
	TMap<FString, FString> ContractHashes;
	TArray<FDefinitionGenerationResult> GenerateForRoute(const FString& Route, bool bForce);
	int32 CleanupRoute(const FString& Route);
	bool RegenerateSelected(UObject* Asset, FString& Message);
	int32 SourceScanDepth = 0;
	FString SourceScanError;
	TArray<FString> SourceWatchRoots;
	TMap<FString, FString> SourceTypes;
	TMap<FString, FString> SourcePackages;
	TMap<FString, FString> SourceHashes;
	TMap<FString, FString> SourceIds;
	TSet<FString> ManualTypes;
	/** Registered definition types */
	TMap<FString, FDefinitionTypeInfo> RegisteredTypes;

	FDefinitionGenerationResult GenerateSource(const FString& TypeName, const FString& JsonFilePath,
		bool bForceRegenerate, const TMap<FString, FAssetData>* RouteAssets);

	/** Get source JSON directory for type */
	FString GetSourceDirectory(const FDefinitionTypeInfo& TypeInfo) const;

	/** Recursively remove empty subdirectories under a content path */
	static void CleanupEmptyDirectories(const FString& ContentPath);

	/** Compute content hash from normalized JSON text (UTF-8 safe) */
	FString ComputeContentHash(const FString& NormalizedJsonText) const;

	/** Compute structure hash from object definition (mesh IDs + capability types) */
	FString ComputeStructureHash(const UObjectDefinition* Def) const;

	/**
	 * Generate AbilitySet from item section GrantedAbilities/GrantedEffects.
	 * Uses deterministic hash for deduplication (same abilities = same asset).
	 * Creates in /ProjectGAS/Content/AbilitySets/AS_<hash>.uasset
	 * Sets EquipAbilitySet path on item section.
	 */
	bool PrepareAbilitySet(UObjectDefinition* ObjDef, UProjectAbilitySet*& NewSet, FString& PackagePath, FString& Error);

	/** Compute hash from abilities/effects for AbilitySet deduplication */
	FString ComputeAbilitySetHash(const TArray<FSoftClassPath>& Abilities, const TArray<FSoftObjectPath>& Effects) const;
};
