// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "DefinitionGeneratorSubsystem.h"
#include "DefinitionAssetManager.h"
#include "DefinitionSourceScope.h"
#include "DefinitionValidator.h"
#include "DefinitionEvents.h"
#include "ProjectPaths.h"
#include "SyncHashUtils.h"
#include "Data/ObjectDefinition.h"
#include "Abilities/ProjectAbilitySet.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayEffect.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "GameplayTagsManager.h"
#include "GameplayTagContainer.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Containers/StringConv.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "ObjectTools.h"

DEFINE_LOG_CATEGORY_STATIC(LogDefinitionGenerator, Log, All);

UDefinitionGeneratorSubsystem* UDefinitionGeneratorSubsystem::Get()
{
	return GEngine->GetEngineSubsystem<UDefinitionGeneratorSubsystem>();
}

void UDefinitionGeneratorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	ProjectDefinitionCommands::RegenerateFromSource().BindUObject(this, &UDefinitionGeneratorSubsystem::RegenerateSelected);
	UE_LOG(LogDefinitionGenerator, Log, TEXT("DefinitionGeneratorSubsystem initialized"));
}

void UDefinitionGeneratorSubsystem::Deinitialize()
{
	ProjectDefinitionCommands::RegenerateFromSource().Unbind();
	RegisteredTypes.Empty();
	Super::Deinitialize();
}

#if WITH_DEV_AUTOMATION_TESTS
void UDefinitionGeneratorSubsystem::RegisterDefinitionType(const FString& TypeName, const FDefinitionTypeInfo& Info)
{
	if (!Info.IsValid())
	{
		UE_LOG(LogDefinitionGenerator, Error, TEXT("Invalid DefinitionTypeInfo for type '%s'"), *TypeName);
		return;
	}

	ManualTypes.Add(TypeName);
	RegisteredTypes.Add(TypeName, Info).SemanticType = TypeName;
	UE_LOG(LogDefinitionGenerator, Log, TEXT("Registered definition type '%s' (class: %s, plugin: %s)"),
		*TypeName, *Info.DefinitionClass->GetName(), *Info.PluginName);
}

void UDefinitionGeneratorSubsystem::UnregisterDefinitionType(const FString& TypeName)
{
	ManualTypes.Remove(TypeName);
	if (RegisteredTypes.Remove(TypeName) > 0)
	{
		UE_LOG(LogDefinitionGenerator, Log, TEXT("Unregistered definition type '%s'"), *TypeName);
	}
}

#endif

bool UDefinitionGeneratorSubsystem::GetDefinitionTypeInfo(const FString& TypeName, FDefinitionTypeInfo& OutInfo) const
{
	if (const FDefinitionTypeInfo* Found = RegisteredTypes.Find(TypeName))
	{
		OutInfo = *Found;
		return true;
	}
	return false;
}

TArray<FString> UDefinitionGeneratorSubsystem::GetRegisteredTypeNames() const
{
	TArray<FString> Names;
	for (const auto& Pair : RegisteredTypes) Names.AddUnique(Pair.Value.SemanticType);
	Names.Sort();
	return Names;
}

FString UDefinitionGeneratorSubsystem::GetSourceDirectory(const FDefinitionTypeInfo& TypeInfo) const
{
	FString BaseDir = FProjectPaths::GetPluginDataDir(TypeInfo.PluginName);
	if (!TypeInfo.SourceSubDir.IsEmpty())
	{
		BaseDir = BaseDir / TypeInfo.SourceSubDir;
	}
	// Normalize path to collapse ../ sequences (e.g., "Data/../../Content" -> "Content")
	FPaths::CollapseRelativeDirectories(BaseDir);
	return BaseDir;
}

TArray<FDefinitionGenerationResult> UDefinitionGeneratorSubsystem::GenerateAllForType(const FString& TypeName, bool bForceRegenerate)
{
	FDefinitionSourceScope Scan(*this);
	TArray<FDefinitionGenerationResult> Results;
	if (!SourceScanError.IsEmpty())
	{
		FDefinitionGenerationResult Failure;
		Failure.TypeName = TypeName;
		Failure.ErrorMessage = SourceScanError;
		Results.Add(Failure);
		return Results;
	}

	for (const FString& Route : GetPublishingRoutes(TypeName))
	{
		Results.Append(GenerateForRoute(Route, bForceRegenerate));
	}
	return Results;
}

TArray<FDefinitionGenerationResult> UDefinitionGeneratorSubsystem::GenerateForRoute(const FString& TypeName, bool bForceRegenerate)
{
	TArray<FDefinitionGenerationResult> Results;
	const FDefinitionTypeInfo* TypeInfo = RegisteredTypes.Find(TypeName);
	if (!TypeInfo)
	{
		UE_LOG(LogDefinitionGenerator, Error, TEXT("Unknown definition type: %s"), *TypeName);
		return Results;
	}

	const TArray<FString> JsonFiles = SourcesForType(TypeName);

	// Cache lookups for this publishing route.
	const auto Assets = FDefinitionAssetManager::BuildAssetLookupMap(*TypeInfo);

	for (const FString& FullPath : JsonFiles)
	{
		FDefinitionGenerationResult Result = GenerateSource(TypeName, FullPath, bForceRegenerate, &Assets);
		Results.Add(Result);
	}

	// Check trailing skips once per batch. A write already verifies the contracts at publication.
	if (!Results.IsEmpty() && Results.Last().bSkipped)
	{
		auto& Last = Results.Last();
		if (!InputsCurrent(FString(), Last.ErrorMessage)) Last.bSuccess = Last.bSkipped = false;
	}

	// Log summary
	int32 SuccessCount = 0, SkippedCount = 0, FailedCount = 0;
	for (const FDefinitionGenerationResult& Result : Results)
	{
		if (Result.bSkipped) SkippedCount++;
		else if (Result.bSuccess) SuccessCount++;
		else FailedCount++;
	}

	UE_LOG(LogDefinitionGenerator, Log, TEXT("[%s] Generation complete: %d succeeded, %d skipped, %d failed"),
		*TypeName, SuccessCount, SkippedCount, FailedCount);

	return Results;
}

TArray<FDefinitionGenerationResult> UDefinitionGeneratorSubsystem::GenerateAll(bool bForceRegenerate)
{
	FDefinitionSourceScope Scan(*this);
	TArray<FDefinitionGenerationResult> AllResults;
	if (!SourceScanError.IsEmpty()) return GenerateAllForType(FString(), bForceRegenerate);
	for (const FString& Type : GetRegisteredTypeNames())
	{
		AllResults.Append(GenerateAllForType(Type, bForceRegenerate));
	}
	return AllResults;
}

FDefinitionGenerationResult UDefinitionGeneratorSubsystem::GenerateFromJson(const FString& TypeName, const FString& JsonFilePath, bool bForceRegenerate)
{
	FDefinitionSourceScope Scan(*this);
	return GenerateSource(TypeName, JsonFilePath, bForceRegenerate, nullptr);
}

FDefinitionGenerationResult UDefinitionGeneratorSubsystem::GenerateSource(const FString& TypeName,
	const FString& JsonFilePath, bool bForceRegenerate, const TMap<FString, FAssetData>* RouteAssets)
{
	FDefinitionGenerationResult Result;
	Result.TypeName = TypeName;
	Result.SourcePath = JsonFilePath;
	const FString Route = SourceType(JsonFilePath);
	const FDefinitionTypeInfo* TypeInfo = RegisteredTypes.Find(Route);
	if (!SourceScanError.IsEmpty() || !TypeInfo || (Route != TypeName && TypeInfo->SemanticType != TypeName))
	{
		Result.ErrorMessage = SourceScanError.IsEmpty()
			? FString::Printf(TEXT("Source does not declare the registered %s schema in its authoring root: %s"), *TypeName, *JsonFilePath)
			: SourceScanError;
		UE_LOG(LogDefinitionGenerator, Warning, TEXT("%s"), *Result.ErrorMessage);
		return Result;
	}

	Result.TypeName = TypeInfo->SemanticType;

	// Read JSON file
	FString JsonString;
	if (!FFileHelper::LoadFileToString(JsonString, *JsonFilePath))
	{
		Result.ErrorMessage = FString::Printf(TEXT("Failed to read file: %s"), *JsonFilePath);
		UE_LOG(LogDefinitionGenerator, Error, TEXT("%s"), *Result.ErrorMessage);
		return Result;
	}

	// Compute hash for incremental generation
	const FString FileHash = FSyncHashUtils::ComputeNormalizedHashFromString(JsonString);
	if (FileHash != SourceHashes.FindRef(FSyncHashUtils::NormalizeFilePath(JsonFilePath)))
	{
		Result.ErrorMessage = FString::Printf(TEXT("Source changed during validation: %s"), *JsonFilePath);
		return Result;
	}

	// Parse JSON
	TSharedPtr<FJsonObject> JsonObject;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);
	if (!FJsonSerializer::Deserialize(Reader, JsonObject) || !JsonObject.IsValid())
	{
		Result.ErrorMessage = FString::Printf(TEXT("Failed to parse JSON: %s"), *JsonFilePath);
		UE_LOG(LogDefinitionGenerator, Error, TEXT("%s"), *Result.ErrorMessage);
		return Result;
	}

	for (const FString& Field : TypeInfo->RequiredJsonFields)
	{
		const TSharedPtr<FJsonValue> Value = JsonObject->TryGetField(Field);
		if (!Value || Value->IsNull())
		{
			Result.ErrorMessage = FString::Printf(TEXT("Missing required JSON field '%s' in %s"), *Field, *JsonFilePath);
			UE_LOG(LogDefinitionGenerator, Error, TEXT("%s"), *Result.ErrorMessage);
			return Result;
		}
	}

	const FString Source = FSyncHashUtils::NormalizeFilePath(JsonFilePath);
	Result.AssetId = SourceId(Source);
	const FString ExpectedPath = SourcePackages.FindChecked(Source);
	FString RelativePath = Source;
	const FString SourceRoot = FSyncHashUtils::NormalizeFilePath(GetSourceDirectory(*TypeInfo)) / TEXT("");
	if (!RelativePath.RemoveFromStart(SourceRoot) || !ExpectedPath.StartsWith(TypeInfo->GeneratedContentPath / TEXT("")))
	{
		Result.ErrorMessage = TEXT("Source or destination outside its publishing route: ") + Source;
		return Result;
	}

	// Check for existing asset
	UObject* ExistingAsset = FDefinitionAssetManager::FindExistingAsset(
		*TypeInfo, Result.AssetId, RouteAssets);
	if (!ExistingAsset && FPackageName::DoesPackageExist(ExpectedPath))
	{
		const FString ObjectPath = ExpectedPath + TEXT(".") + Result.AssetId;
		ExistingAsset = LoadObject<UObject>(nullptr, *ObjectPath);
		if (!ExistingAsset || !ExistingAsset->IsA(TypeInfo->DefinitionClass))
		{
			Result.ErrorMessage = FString::Printf(TEXT("Cannot read the existing definition at %s"), *ObjectPath);
			return Result;
		}
	}
	if (ExistingAsset && !ExistingAsset->GetOutermost()->IsFullyLoaded())
	{
		ExistingAsset->GetOutermost()->FullyLoad();
		if (!ExistingAsset->GetOutermost()->IsFullyLoaded())
		{
			Result.ErrorMessage = FString::Printf(TEXT("Cannot fully load the existing definition at %s"), *ExistingAsset->GetPathName());
			return Result;
		}
	}

	if (ExistingAsset)
	{
		if (ExistingAsset->GetOutermost()->IsDirty())
		{
			Result.ErrorMessage = TEXT("Definition has unsaved edits: ") + ExistingAsset->GetPathName();
			return Result;
		}
		const FBoolProperty* Generated = FindFProperty<FBoolProperty>(ExistingAsset->GetClass(), *TypeInfo->GeneratedFlagPropertyName);
		if (!Generated || !Generated->GetPropertyValue_InContainer(ExistingAsset))
		{
			Result.ErrorMessage = TEXT("Destination belongs to an independently authored asset: ") + ExistingAsset->GetPathName();
			return Result;
		}
	}
	const bool bNeedsRelocation = ExistingAsset && ExistingAsset->GetOutermost()->GetName() != ExpectedPath;

	// Check if regeneration needed via reflection
	if (ExistingAsset && !bForceRegenerate && !bNeedsRelocation)
	{
		FString ExistingHash;
		int32 ExistingVersion = 0;
		FString ExistingSourcePath;

		// Get hash via reflection
		if (FStrProperty* HashProp = CastField<FStrProperty>(TypeInfo->DefinitionClass->FindPropertyByName(*TypeInfo->HashPropertyName)))
		{
			ExistingHash = HashProp->GetPropertyValue_InContainer(ExistingAsset);
		}
		// Get version via reflection
		if (FIntProperty* VersionProp = CastField<FIntProperty>(TypeInfo->DefinitionClass->FindPropertyByName(*TypeInfo->VersionPropertyName)))
		{
			ExistingVersion = VersionProp->GetPropertyValue_InContainer(ExistingAsset);
		}
		// Get source path via reflection. A filename-only rename keeps the same asset ID and
		// content hash; without this check the asset would be skipped and cleanup would
		// delete it as an orphan because its recorded source path no longer exists.
		if (FStrProperty* SourcePathProp = CastField<FStrProperty>(TypeInfo->DefinitionClass->FindPropertyByName(*TypeInfo->SourcePathPropertyName)))
		{
			ExistingSourcePath = SourcePathProp->GetPropertyValue_InContainer(ExistingAsset);
		}

		if (ExistingHash == FileHash && ExistingVersion == TypeInfo->GeneratorVersion && ExistingSourcePath == RelativePath)
		{
			Result.bSuccess = (RouteAssets || InputsCurrent(FString(), Result.ErrorMessage))
				&& FDefinitionValidator::ValidateAndNotify(*TypeInfo, ExistingAsset, Result.AssetId, TypeName, Result.ErrorMessage);
			Result.bSkipped = Result.bSuccess;
			return Result;
		}

		// Log why regeneration is needed
		if (ExistingHash != FileHash)
		{
			UE_LOG(LogDefinitionGenerator, Log, TEXT("[%s] Hash mismatch for %s: stored='%s' computed='%s'"),
				*TypeName, *Result.AssetId, *ExistingHash, *FileHash);
		}
		else if (ExistingVersion < TypeInfo->GeneratorVersion)
		{
			UE_LOG(LogDefinitionGenerator, Log, TEXT("[%s] Version mismatch for %s: stored=%d current=%d"),
				*TypeName, *Result.AssetId, ExistingVersion, TypeInfo->GeneratorVersion);
		}
		else if (ExistingSourcePath != RelativePath)
		{
			UE_LOG(LogDefinitionGenerator, Log, TEXT("[%s] Source path changed for %s: stored='%s' current='%s'"),
				*TypeName, *Result.AssetId, *ExistingSourcePath, *RelativePath);
		}
	}

	UObject* Asset = FDefinitionValidator::ImportCandidate(*TypeInfo, JsonObject, ExistingAsset, FName(*Result.AssetId), Result.ErrorMessage);
	if (!Asset)
	{
		UE_LOG(LogDefinitionGenerator, Error, TEXT("[%s] %s: %s"), *TypeName, *Result.AssetId, *Result.ErrorMessage);
		return Result;
	}
	if (!FDefinitionValidator::ValidateAndNotify(*TypeInfo, Asset, Result.AssetId, TypeName, Result.ErrorMessage))
	{
		UE_LOG(LogDefinitionGenerator, Error, TEXT("%s"), *Result.ErrorMessage);
		return Result;
	}

	UProjectAbilitySet* NewAbilitySet = nullptr;
	FString AbilityPackage;

	// Compute definition version hashes (for actor update detection)
	if (UObjectDefinition* ObjDef = Cast<UObjectDefinition>(Asset))
	{
		// Normalize line endings for cross-platform consistency
		FString NormalizedJson = JsonString;
		NormalizedJson.ReplaceInline(TEXT("\r\n"), TEXT("\n"));
		NormalizedJson.ReplaceInline(TEXT("\r"), TEXT("\n"));

		// Content hash: raw JSON bytes (KISS - formatting changes trigger reapply, which is cheap)
		ObjDef->DefinitionContentHash = ComputeContentHash(NormalizedJson);

		// Structure hash: detailed structural signature (mesh IDs + capability types + targets)
		ObjDef->DefinitionStructureHash = ComputeStructureHash(ObjDef);

		// Generate AbilitySet from inline GrantedAbilities/GrantedEffects (if present)
		if (!PrepareAbilitySet(ObjDef, NewAbilitySet, AbilityPackage, Result.ErrorMessage)) return Result;

		UE_LOG(LogDefinitionGenerator, Verbose, TEXT("[%s] Computed hashes - Structure: %s, Content: %s"),
			*Result.AssetId, *ObjDef->DefinitionStructureHash, *ObjDef->DefinitionContentHash);
	}

	// Set generation metadata via reflection
	if (FBoolProperty* GeneratedProp = CastField<FBoolProperty>(TypeInfo->DefinitionClass->FindPropertyByName(*TypeInfo->GeneratedFlagPropertyName)))
	{
		GeneratedProp->SetPropertyValue_InContainer(Asset, true);
	}
	if (FIntProperty* VersionProp = CastField<FIntProperty>(TypeInfo->DefinitionClass->FindPropertyByName(*TypeInfo->VersionPropertyName)))
	{
		VersionProp->SetPropertyValue_InContainer(Asset, TypeInfo->GeneratorVersion);
	}
	if (FStrProperty* SourcePathProp = CastField<FStrProperty>(TypeInfo->DefinitionClass->FindPropertyByName(*TypeInfo->SourcePathPropertyName)))
	{
		// Store full relative path (e.g., "Consumable/Food/apple.json") for orphan cleanup
		SourcePathProp->SetPropertyValue_InContainer(Asset, RelativePath);
	}
	if (FStrProperty* HashProp = CastField<FStrProperty>(TypeInfo->DefinitionClass->FindPropertyByName(*TypeInfo->HashPropertyName)))
	{
		HashProp->SetPropertyValue_InContainer(Asset, FileHash);
	}

	// The package writer owns publication and preserves the accepted object on refusal.
	Asset = FDefinitionAssetManager::Publish(Asset, ExistingAsset, ExpectedPath, NewAbilitySet, AbilityPackage,
		[&] { return InputsCurrent(JsonFilePath, Result.ErrorMessage); }, Result.ErrorMessage);
	if (!Asset)
	{
		UE_LOG(LogDefinitionGenerator, Error, TEXT("%s"), *Result.ErrorMessage);
		return Result;
	}

	Result.bSuccess = true;
	UE_LOG(LogDefinitionGenerator, Log, TEXT("[%s] Generated: %s"), *TypeName, *Result.AssetId);

	// Broadcast to subscribers via ProjectEditorCore (decoupled)
	// DefinitionActorSyncSubsystem (ProjectPlacementEditor) listens for actor updates
	FDefinitionEvents::OnDefinitionRegenerated().Broadcast(Result.TypeName, Asset);

	return Result;
}

int32 UDefinitionGeneratorSubsystem::CleanupOrphanedAssets(const FString& TypeName)
{
	FDefinitionSourceScope Scan(*this);
	// A batch may have run editor callbacks since its first census.
	if (SourceScanDepth > 1 && SourceScanError.IsEmpty()) ReadSourceScan();
	if (!SourceScanError.IsEmpty()) return 0;
	int32 Deleted = 0;
	for (const FString& Route : GetPublishingRoutes(TypeName))
	{
		Deleted += CleanupRoute(Route);
		if (!SourceScanError.IsEmpty()) break;
	}
	return Deleted;
}

int32 UDefinitionGeneratorSubsystem::CleanupRoute(const FString& TypeName)
{
	const FDefinitionTypeInfo* TypeInfo = RegisteredTypes.Find(TypeName);
	if (!TypeInfo)
	{
		return 0;
	}

	const FString SourceDir = GetSourceDirectory(*TypeInfo);

	const FString Root = FPaths::ConvertRelativePathToFull(SourceDir) / TEXT("");
	TSet<FName> CurrentIds;
	for (const FString& Path : SourcesForType(TypeName))
	{
		CurrentIds.Add(FName(*SourceIds.FindChecked(Path)));
	}

	const auto Assets = FDefinitionAssetManager::BuildAssetLookupMap(*TypeInfo);
	TArray<UObject*> Orphans;
	for (const auto& Pair : Assets)
	{
		const FAssetData& Data = Pair.Value;
		const FString Recorded = Data.GetTagValueRef<FString>(FName(*TypeInfo->SourcePathPropertyName));
		if (Recorded.IsEmpty() || !Data.GetTagValueRef<bool>(FName(*TypeInfo->GeneratedFlagPropertyName))
			|| CurrentIds.Contains(Data.AssetName) || IFileManager::Get().FileExists(*(Root / Recorded))) continue;
		UObject* Asset = Data.GetAsset();
		if (!Asset || Asset->GetOutermost()->IsDirty())
		{
			SourceScanError = TEXT("Cannot retire an unreadable or edited asset: ") + Data.GetObjectPathString();
			UE_LOG(LogDefinitionGenerator, Warning, TEXT("%s"), *SourceScanError);
			return 0;
		}
		Orphans.Add(Asset);
	}
	if (Orphans.IsEmpty()) return 0;

	for (const FString& Path : SourcesForType(TypeName))
	{
		const FString& Id = SourceIds.FindChecked(Path);
		const FAssetData* Accepted = Assets.Find(Id);
		if (!Accepted || Accepted->PackageName != FName(*SourcePackages.FindChecked(Path))
			|| !Accepted->GetTagValueRef<bool>(FName(*TypeInfo->GeneratedFlagPropertyName))
			|| Accepted->GetTagValueRef<FString>(FName(*TypeInfo->HashPropertyName)) != SourceHashes.FindChecked(Path)
			|| Accepted->GetTagValueRef<int32>(FName(*TypeInfo->VersionPropertyName)) != TypeInfo->GeneratorVersion
			|| !FPaths::IsSamePath(Root / Accepted->GetTagValueRef<FString>(FName(*TypeInfo->SourcePathPropertyName)), Path))
		{
			SourceScanError = TEXT("Cleanup requires accepted current sources: ") + Path;
			UE_LOG(LogDefinitionGenerator, Warning, TEXT("%s"), *SourceScanError);
			return 0;
		}
		UObject* Asset = Accepted->GetAsset();
		if (Asset && Asset->GetOutermost()->IsDirty()) SourceScanError = TEXT("Unsaved definition: ") + Asset->GetPathName();
		if (!SourceScanError.IsEmpty() || !FDefinitionValidator::ValidateAndNotify(*TypeInfo, Asset, Id, TypeName, SourceScanError))
			return 0;
	}
	if (!FDefinitionAssetManager::CanRetire(Orphans, SourceScanError) || !InputsCurrent(FString(), SourceScanError))
	{
		UE_LOG(LogDefinitionGenerator, Warning, TEXT("%s"), *SourceScanError);
		return 0;
	}
	const int32 DeletedCount = ObjectTools::DeleteObjects(Orphans, false);
	if (DeletedCount != Orphans.Num()) SourceScanError = TEXT("Incomplete orphan cleanup for ") + TypeName;
	UE_LOG(LogDefinitionGenerator, Log, TEXT("[%s] Deleted %d orphaned assets"), *TypeName, DeletedCount);
	if (DeletedCount > 0) CleanupEmptyDirectories(TypeInfo->GeneratedContentPath);

	return DeletedCount;
}

void UDefinitionGeneratorSubsystem::CleanupEmptyDirectories(const FString& ContentPath)
{
	// Convert content path (e.g., "/ProjectDialogue/Trees") to disk path
	FString DiskPath;
	if (!FPackageName::TryConvertLongPackageNameToFilename(ContentPath + TEXT("/"), DiskPath))
	{
		return;
	}

	// Recursively find and delete empty directories (bottom-up)
	TArray<FString> AllDirs;
	IFileManager::Get().FindFilesRecursive(AllDirs, *DiskPath, TEXT("*"), false, true);

	// Sort by depth descending (deepest first) so children are deleted before parents
	AllDirs.Sort([](const FString& A, const FString& B)
	{
		return A.Len() > B.Len();
	});

	for (const FString& Dir : AllDirs)
	{
		TArray<FString> Contents;
		IFileManager::Get().FindFiles(Contents, *(Dir / TEXT("*")), true, true);
		if (Contents.Num() == 0)
		{
			IFileManager::Get().DeleteDirectory(*Dir, false, false);
			UE_LOG(LogDefinitionGenerator, Log, TEXT("Removed empty directory: %s"), *Dir);
		}
	}
}

UObject* UDefinitionGeneratorSubsystem::FindExistingAssetForType(const FString& TypeName, const FString& AssetId)
{
	for (const FString& Route : GetPublishingRoutes(TypeName))
	{
		if (UObject* Asset = FDefinitionAssetManager::FindExistingAsset(RegisteredTypes.FindChecked(Route), AssetId)) return Asset;
	}
	return nullptr;
}

FString UDefinitionGeneratorSubsystem::ComputeFileHash(const FString& FilePath)
{
	return FSyncHashUtils::ComputeNormalizedHashFromFile(FilePath);
}

void UDefinitionGeneratorSubsystem::DiscoverAndRegisterManifests()
{
	FDefinitionSourceScope Scan(*this);
}

FString UDefinitionGeneratorSubsystem::GetSourceDirectoryForType(const FString& TypeName) const
{
	const FDefinitionTypeInfo* TypeInfo = RegisteredTypes.Find(TypeName);
	if (!TypeInfo)
	{
		return FString();
	}
	return GetSourceDirectory(*TypeInfo);
}

FString UDefinitionGeneratorSubsystem::ComputeContentHash(const FString& NormalizedJsonText) const
{
	// KISS: Hash raw JSON file bytes (already normalized line endings in caller)
	// Formatting changes (whitespace, key order) will trigger reapply - that's OK!
	// Reapply is cheap (in-place property updates), so prefer simplicity over canonicalization.

	// CRITICAL: Use UTF-8 byte hashing, not HashAnsiString (which mangles non-ASCII)
	FTCHARToUTF8 Utf8(*NormalizedJsonText);
	const uint8* Data = reinterpret_cast<const uint8*>(Utf8.Get());
	const int32 Len = Utf8.Length();

	FMD5 Md5;
	Md5.Update(Data, Len);
	uint8 Digest[16];
	Md5.Final(Digest);

	return BytesToHex(Digest, 16);
}

FString UDefinitionGeneratorSubsystem::ComputeStructureHash(const UObjectDefinition* Def) const
{
	// Include: mesh count, mesh IDs (sorted), capability types + target meshes (sorted)
	// Sorted for determinism (order doesn't matter since we target meshes by ID)
	// This catches: mesh added/removed, mesh ID changed, capability target changed

	TArray<FString> MeshIds;
	for (const FObjectMeshEntry& Mesh : Def->Meshes)
	{
		// Use mesh ID (stored in Id field)
		FString MeshId = Mesh.Id.IsNone() ? TEXT("") : Mesh.Id.ToString();
		if (MeshId.IsEmpty())
		{
			// Fallback: use asset path if no ID
			MeshId = Mesh.Asset.ToString();
		}
		MeshIds.Add(MeshId);
	}
	MeshIds.Sort();  // Sorted for deterministic hash

	TArray<FString> CapSignatures;
	for (const FObjectCapabilityEntry& Cap : Def->Capabilities)
	{
		// CRITICAL: Use stable capability Type, NOT class name
		// Using class name means renaming a C++ class becomes "structural mismatch"
		FString CapId = Cap.Type.IsNone() ? TEXT("") : Cap.Type.ToString();

		// Include capability ID + target scopes (if applicable)
		FString CapSig = CapId;
		if (Cap.Scope.Num() > 0)
		{
			TArray<FString> ScopeNames;
			for (const FName& ScopeName : Cap.Scope)
			{
				ScopeNames.Add(ScopeName.ToString());
			}
			ScopeNames.Sort();
			CapSig += TEXT(":") + FString::Join(ScopeNames, TEXT(","));
		}
		CapSignatures.Add(CapSig);
	}
	CapSignatures.Sort();  // Sorted for deterministic hash

	// Build signature: count|ids|capabilities
	FString StructSig = FString::Printf(TEXT("Meshes:%d|MeshIds:%s|Caps:%s"),
		Def->Meshes.Num(),
		*FString::Join(MeshIds, TEXT(",")),
		*FString::Join(CapSignatures, TEXT(",")));

	return FMD5::HashAnsiString(*StructSig);
}

bool UDefinitionGeneratorSubsystem::PrepareAbilitySet(UObjectDefinition* ObjDef, UProjectAbilitySet*& NewSet, FString& PackagePath, FString& Error)
{
	FItemSection* Item = ObjDef->GetMutableItemSection();
	if (!Item || (Item->GrantedAbilities.IsEmpty() && Item->GrantedEffects.IsEmpty())) return true;

	const FString Signature = ComputeAbilitySetHash(Item->GrantedAbilities, Item->GrantedEffects);
	const FString Name = TEXT("AS_") + Signature.Left(16);
	PackagePath = TEXT("/ProjectGAS/AbilitySets") / Name;
	const FSoftObjectPath Path(PackagePath + TEXT(".") + Name);
	if (FPackageName::DoesPackageExist(PackagePath))
	{
		auto* Accepted = Cast<UProjectAbilitySet>(Path.TryLoad());
		if (!Accepted || Accepted->GetOutermost()->IsDirty())
		{
			Error = TEXT("Unreadable or edited AbilitySet: ") + PackagePath;
			return false;
		}
		TArray<FSoftClassPath> Abilities;
		TArray<FSoftObjectPath> Effects;
		for (const auto& Class : Accepted->GrantedAbilities) Abilities.Emplace(Class.Get());
		for (const auto& Class : Accepted->GrantedEffects) Effects.Emplace(Class.Get());
		if (ComputeAbilitySetHash(Abilities, Effects) != Signature)
		{
			Error = TEXT("Stored grants disagree with the definition: ") + PackagePath;
			return false;
		}
	}
	else
	{
		NewSet = NewObject<UProjectAbilitySet>(GetTransientPackage(), NAME_None, RF_Transient);
		for (const FSoftClassPath& Ability : Item->GrantedAbilities)
		{
			UClass* Class = Ability.TryLoadClass<UGameplayAbility>();
			if (!Class) { Error = TEXT("Unresolved granted ability: ") + Ability.ToString(); return false; }
			NewSet->GrantedAbilities.Add(Class);
		}
		for (const FSoftObjectPath& Effect : Item->GrantedEffects)
		{
			UClass* Class = LoadClass<UGameplayEffect>(nullptr, *Effect.ToString());
			if (!Class) { Error = TEXT("Unresolved granted effect: ") + Effect.ToString(); return false; }
			NewSet->GrantedEffects.Add(Class);
		}
	}
	Item->EquipAbilitySet = Path;
	return true;
}

FString UDefinitionGeneratorSubsystem::ComputeAbilitySetHash(const TArray<FSoftClassPath>& Abilities, const TArray<FSoftObjectPath>& Effects) const
{
	// Build sorted signature for deterministic hash
	TArray<FString> AbilityPaths;
	for (const FSoftClassPath& Path : Abilities)
	{
		AbilityPaths.Add(Path.ToString());
	}
	AbilityPaths.Sort();

	TArray<FString> EffectPaths;
	for (const FSoftObjectPath& Path : Effects)
	{
		EffectPaths.Add(Path.ToString());
	}
	EffectPaths.Sort();

	FString Signature = FString::Printf(TEXT("Abilities:%s|Effects:%s"),
		*FString::Join(AbilityPaths, TEXT(",")),
		*FString::Join(EffectPaths, TEXT(",")));

	return FMD5::HashAnsiString(*Signature);
}
