#include "DefinitionSourceScope.h"
#include "DefinitionGeneratorSubsystem.h"
#include "DefinitionSchemaDiscovery.h"
#include "DefinitionValidator.h"
#include "Engine/DataAsset.h"
#include "Misc/FileHelper.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "SyncHashUtils.h"
#include "DefinitionSourceReader.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "Misc/SecureHash.h"
#include "UObject/Package.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogDefinitionSources, Log, All);

FDefinitionSourceScope::FDefinitionSourceScope(UDefinitionGeneratorSubsystem& InGenerator)
	: Generator(InGenerator)
{
	if (Generator.SourceScanDepth++ == 0)
	{
		Generator.ReadSourceScan();
		if (!Generator.SourceScanError.IsEmpty())
		{
			UE_LOG(LogDefinitionSources, Warning, TEXT("%s"), *Generator.SourceScanError);
		}
	}
}

FDefinitionSourceScope::~FDefinitionSourceScope()
{
	--Generator.SourceScanDepth;
}

FString UDefinitionGeneratorSubsystem::SourceType(const FString& Path) const
{
	return SourceTypes.FindRef(FSyncHashUtils::NormalizeFilePath(Path));
}

TArray<FString> UDefinitionGeneratorSubsystem::SourcesForType(const FString& Type) const
{
	TArray<FString> Files;
	for (const auto& Pair : SourceTypes)
	{
		if (Pair.Value == Type)
		{
			Files.Add(Pair.Key);
		}
	}
	Files.Sort();
	return Files;
}

TArray<FString> UDefinitionGeneratorSubsystem::GetPublishingRoutes(const FString& Type) const
{
	TArray<FString> Routes;
	for (const auto& Pair : RegisteredTypes)
	{
		if (Pair.Value.SemanticType == Type || Pair.Key == Type) Routes.Add(Pair.Key);
	}
	Routes.Sort();
	return Routes;
}

FString UDefinitionGeneratorSubsystem::PublishingRouteForAsset(const UObject& Asset) const
{
	const FString Package = Asset.GetOutermost()->GetName();
	for (const auto& Pair : RegisteredTypes)
	{
		if (Asset.IsA(Pair.Value.DefinitionClass) && Package.StartsWith(Pair.Value.GeneratedContentPath / TEXT("")))
		{
			return Pair.Key;
		}
	}
	return {};
}

bool UDefinitionGeneratorSubsystem::RegenerateSelected(UObject* Asset, FString& Message)
{
	FDefinitionSourceScope Scan(*this);
	Message = SourceScanError;
	if (!Message.IsEmpty()) return false;
	const FString Route = Asset ? PublishingRouteForAsset(*Asset) : FString();
	for (const FString& Path : SourcesForType(Route))
	{
		if (Asset->GetFName() != FName(*SourceIds.FindChecked(Path))) continue;
		const FDefinitionGenerationResult Result = GenerateSource(Route, Path, true, nullptr);
		Message = Result.bSuccess ? FString::Printf(TEXT("Regenerated %s from source"), *Result.AssetId) : Result.ErrorMessage;
		return Result.bSuccess;
	}
	Message = TEXT("No registered source for the selected definition");
	return false;
}

void UDefinitionGeneratorSubsystem::ReadSourceScan()
{
	SourceTypes.Reset();
	SourceIds.Reset();
	SourcePackages.Reset();
	SourceHashes.Reset();
	SourceScanError.Reset();
	FString Args;
	for (const FString& Type : ManualTypes)
	{
		const auto& Info = RegisteredTypes.FindChecked(Type);
		Args += FString::Printf(TEXT(" --extra \"%s\" \"%s\" \"%s\" \"%s\" \"%s\" \"%s\" \"%s\" %d"), *Type, *Info.SchemaPath,
			*FPaths::ConvertRelativePathToFull(GetSourceDirectory(Info)), *Info.GeneratedContentPath, *Info.PluginName,
			*Info.IdPropertyName, *Info.DefinitionClass->GetPathName(), Info.bFlattenGeneratedPath ? 1 : 0);
	}

	TSharedPtr<FJsonObject> Batch;
	const bool bReadBatch = FDefinitionSourceReader::Read(Args, Batch, SourceScanError);
	if (Batch.IsValid())
	{
		TArray<FString> Roots;
		if (Batch->TryGetStringArrayField(TEXT("watchRoots"), Roots) && !Roots.IsEmpty())
		{
			SourceWatchRoots = MoveTemp(Roots);
		}
	}
	if (!bReadBatch) return;
	const TSharedPtr<FJsonObject>* Schemas = nullptr;
	const TSharedPtr<FJsonObject>* Contracts = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Files = nullptr;
	if (!Batch->TryGetObjectField(TEXT("contracts"), Contracts)
		|| !Batch->TryGetObjectField(TEXT("schemas"), Schemas) || !Batch->TryGetArrayField(TEXT("files"), Files))
	{
		SourceScanError = TEXT("Invalid definition discovery response");
		return;
	}
	const TSharedPtr<FJsonObject>* Hashes = nullptr;
	if (!Batch->TryGetObjectField(TEXT("inputHashes"), Hashes))
	{
		SourceScanError = TEXT("Missing validated schema and publisher hashes");
		return;
	}
	ContractHashes.Reset();
	for (const auto& Pair : (*Hashes)->Values) ContractHashes.Add(FString(Pair.Key), Pair.Value->AsString());
	TMap<FString, FDefinitionTypeInfo> Types;
	for (const auto& Pair : (*Schemas)->Values)
	{
		const FString Name(Pair.Key);
		if (ManualTypes.Contains(Name))
		{
			Types.Add(Name, RegisteredTypes.FindChecked(Name));
			continue;
		}
		auto Schema = FDefinitionSchemaDiscovery::ParseSchema(Pair.Value->AsString(), (*Contracts)->GetObjectField(Name));
		if (!Schema.bSuccess || (Schema.TypeName != Name && Name != Schema.TypeInfo.PluginName + TEXT("/") + Schema.TypeName))
		{
			SourceScanError = FString::Printf(TEXT("Invalid registration for %s: %s"), *Name, *Schema.ErrorMessage);
			return;
		}
		Schema.TypeInfo.SemanticType = Schema.TypeName;
		Types.Add(Name, MoveTemp(Schema.TypeInfo));
	}
	for (const auto& Pair : RegisteredTypes)
	{
		if (!Types.Contains(Pair.Key))
		{
			SourceScanError = FString::Printf(TEXT("Previously registered definition type disappeared: %s"), *Pair.Key);
			return;
		}
	}
	TSet<FName> Packages;
	TMap<FName, TArray<FString>> PathsById;
	for (const auto& File : *Files)
	{
		const auto& Row = File->AsObject();
		const FString Path = Row->GetStringField(TEXT("path"));
		const FString Route = Row->GetStringField(TEXT("route"));
		const FString Id = Row->GetStringField(TEXT("id"));
		const FString Package = Row->GetStringField(TEXT("package"));
		if (!Types.Contains(Route) || Id.Len() >= NAME_SIZE || Package.Len() >= NAME_SIZE || !FName::IsValidXName(Id, INVALID_OBJECTNAME_CHARACTERS)
			|| FName(*Id).IsNone() || !FPackageName::IsValidLongPackageName(Package) || Packages.Contains(FName(*Package)))
		{
			SourceScanError = FString::Printf(TEXT("Invalid or duplicate Unreal destination %s for %s"), *Package, *Path);
			return;
		}
		Packages.Add(FName(*Package));
		PathsById.FindOrAdd(FName(*Id)).Add(Path);
		SourceTypes.Add(Path, Route);
		SourcePackages.Add(Path, Package);
		SourceIds.Add(Path, Row->GetStringField(TEXT("id")));
		SourceHashes.Add(Path, Row->GetStringField(TEXT("hash")));
	}
	// The recorded source on an accepted package owns its identity until explicitly retired.
	auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	TArray<FString> Roots;
	for (const auto& Pair : Types) Roots.AddUnique(Pair.Value.GeneratedContentPath);
	Registry.ScanPathsSynchronous(Roots);
	struct FReservation
	{
		FString Route;
		FSoftObjectPath Asset;
	};
	TMap<FPrimaryAssetId, FReservation> Reservations;
	TSet<FName> ContestedNames;
	for (const auto& Pair : Types)
	{
		const auto& Info = Pair.Value;
		const FString SourceRoot = GetSourceDirectory(Info);
		FARFilter Filter;
		Filter.PackagePaths.Add(FName(*Info.GeneratedContentPath));
		Filter.ClassPaths.Add(Info.DefinitionClass->GetClassPathName());
		Filter.bRecursivePaths = true;
		TArray<FAssetData> Assets;
		Registry.GetAssets(Filter, Assets);
		TSet<FName> AcceptedIds;
		for (const FAssetData& Asset : Assets)
		{
			if (AcceptedIds.Contains(Asset.AssetName))
			{
				SourceScanError = TEXT("Ambiguous accepted asset ID in ") + Info.GeneratedContentPath + TEXT(": ") + Asset.AssetName.ToString();
				return;
			}
			AcceptedIds.Add(Asset.AssetName);
			FPrimaryAssetId Primary = Asset.GetPrimaryAssetId();
			if (!Primary.IsValid() && Info.DefinitionClass->IsChildOf(UPrimaryDataAsset::StaticClass())
				&& Asset.GetTagValueRef<bool>(FName(*Info.GeneratedFlagPropertyName)))
			{
				const UObject* Loaded = Asset.GetAsset();
				if (!Loaded || !(Primary = Loaded->GetPrimaryAssetId()).IsValid())
				{
					SourceScanError = TEXT("Cannot verify accepted primary identity: ") + Asset.GetObjectPathString();
					return;
				}
			}
			if (Primary.IsValid())
			{
				if (const FReservation* Other = Reservations.Find(Primary))
				{
					SourceScanError = FString::Printf(TEXT("Duplicate accepted primary ID %s: %s and %s"),
						*Primary.ToString(), *Other->Asset.ToString(), *Asset.GetObjectPathString());
					return;
				}
				Reservations.Add(Primary, FReservation{Pair.Key, Asset.GetSoftObjectPath()});
				const auto* Claims = PathsById.Find(Primary.PrimaryAssetName);
				if (Claims && Claims->ContainsByPredicate([&](const FString& Path)
					{ return SourceTypes.FindChecked(Path) != Pair.Key || Asset.AssetName != Primary.PrimaryAssetName; }))
					ContestedNames.Add(Primary.PrimaryAssetName);
			}
			const FString Recorded = Asset.GetTagValueRef<FString>(FName(*Info.SourcePathPropertyName));
			if (Recorded.IsEmpty() || !Asset.GetTagValueRef<bool>(FName(*Info.GeneratedFlagPropertyName))) continue;
			const FString Source = FSyncHashUtils::NormalizeFilePath(SourceRoot / Recorded);
			const FString* Route = SourceTypes.Find(Source);
			if (Route && (*Route != Pair.Key || FName(*SourceIds.FindChecked(Source)) != Asset.AssetName))
			{
				SourceScanError = TEXT("Retire the accepted identity explicitly before replacing ") + Asset.GetObjectPathString() + TEXT(" from ") + Source;
				return;
			}
		}
	}
	// Distinct reflected classes can return the same real primary asset type.
	for (const auto& Group : PathsById)
	{
		if (Group.Value.Num() < 2 && !ContestedNames.Contains(Group.Key)) continue;
		TSet<FPrimaryAssetId> Ids;
		for (const FString& Path : Group.Value)
		{
			FString Json;
			TSharedPtr<FJsonObject> Document;
			UObject* Candidate = nullptr;
			if (FFileHelper::LoadFileToString(Json, *Path)
				&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Document) && Document.IsValid())
			{
				Candidate = FDefinitionValidator::ImportCandidate(Types.FindChecked(SourceTypes.FindChecked(Path)),
					Document, nullptr, Group.Key, SourceScanError);
			}
			if (!Candidate)
			{
				SourceScanError = FString::Printf(TEXT("Cannot verify identity of %s: %s"), *Path, *SourceScanError);
				return;
			}
			const FPrimaryAssetId Primary = Candidate->GetPrimaryAssetId();
			if (const FReservation* Owner = Reservations.Find(Primary))
			{
				if (Owner->Route != SourceTypes.FindChecked(Path) || Owner->Asset.GetAssetFName() != Group.Key)
				{
					SourceScanError = FString::Printf(TEXT("Primary asset ID %s is reserved by %s; explicitly retire it before publishing %s"),
						*Primary.ToString(), *Owner->Asset.ToString(), *Path);
					return;
				}
			}
			if (Primary.IsValid() && Ids.Contains(Primary))
			{
				SourceScanError = FString::Printf(TEXT("Duplicate primary asset ID %s at %s"), *Primary.ToString(), *Path);
				return;
			}
			if (Primary.IsValid()) Ids.Add(Primary);
		}
	}
	RegisteredTypes = MoveTemp(Types);
}

bool UDefinitionGeneratorSubsystem::InputsCurrent(const FString& Source, FString& Error) const
{
	if (!Source.IsEmpty() && ComputeFileHash(Source) != SourceHashes.FindRef(FSyncHashUtils::NormalizeFilePath(Source)))
	{
		Error = TEXT("Source changed during generation: ") + Source;
		return false;
	}
	TArray<uint8> Buffer;
	Buffer.SetNumUninitialized(64 * 1024);
	for (const auto& Pair : ContractHashes)
	{
		const FMD5Hash Hash = FMD5Hash::HashFile(*Pair.Key, &Buffer);
		if (!Hash.IsValid() || !LexToString(Hash).Equals(Pair.Value, ESearchCase::IgnoreCase))
		{
			Error = TEXT("Schema or publisher changed during generation: ") + Pair.Key;
			return false;
		}
	}
	return true;
}
