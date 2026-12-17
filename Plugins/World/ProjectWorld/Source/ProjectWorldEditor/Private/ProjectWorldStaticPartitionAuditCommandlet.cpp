// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "ProjectWorldStaticPartitionAuditCommandlet.h"

#include "ProjectWorldRuntimeProfile.h"
#include "ProjectWorldSavedProjection.h"
#include "ProjectWorldStaticPartitionAudit.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogProjectWorldStaticPartitionAudit, Log, All);

namespace
{
	bool IsSafeResultPath(const FString& ResultPath)
	{
		const FString EvidenceRoot = FPaths::ConvertRelativePathToFull(
			FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Validation/WorldRealization")));
		return FPaths::IsUnderDirectory(FPaths::ConvertRelativePathToFull(ResultPath), EvidenceRoot);
	}

	bool WriteReceipt(const FString& ResultPath, const TSharedPtr<FJsonObject>& Receipt)
	{
		FString Json;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
		if (!FJsonSerializer::Serialize(Receipt.ToSharedRef(), Writer))
		{
			return false;
		}
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(ResultPath), true);
		return FFileHelper::SaveStringToFile(Json, *ResultPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
}

UProjectWorldStaticPartitionAuditCommandlet::UProjectWorldStaticPartitionAuditCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UProjectWorldStaticPartitionAuditCommandlet::Main(const FString& Params)
{
	TArray<FString> Tokens;
	TArray<FString> Switches;
	TMap<FString, FString> Parameters;
	ParseCommandLine(*Params, Tokens, Switches, Parameters);
	struct FAudit
	{
		FString Map;
		FString Selected;
		FString Result;
		TArray<FProjectWorldRuntimeProfile> Profiles;
	};
	int32 Count = 1;
	if (const FString* Value = Parameters.Find(TEXT("Count")))
	{
		if (!LexTryParseString(Count, **Value) || Count < 1 || Count > Parameters.Num() / 4)
		{
			UE_LOG(LogProjectWorldStaticPartitionAudit, Error, TEXT("Invalid partition audit count."));
			return 2;
		}
	}

	TArray<FAudit> Audits;
	TSet<FString> Maps;
	TArray<FString> Results;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FString Suffix = Index ? FString::FromInt(Index) : FString();
		FAudit& Audit = Audits.AddDefaulted_GetRef();
		Audit.Map = Parameters.FindRef(TEXT("Map") + Suffix);
		Audit.Selected = Parameters.FindRef(TEXT("SelectedProfile") + Suffix);
		Audit.Result = FPaths::ConvertRelativePathToFull(Parameters.FindRef(TEXT("Result") + Suffix));
		const bool bOverlap = Results.ContainsByPredicate([&Audit](const FString& Other)
		{
			return FPaths::IsSamePath(Other, Audit.Result) || FPaths::IsUnderDirectory(Other, Audit.Result)
				|| FPaths::IsUnderDirectory(Audit.Result, Other);
		});
		if (!FPackageName::IsValidLongPackageName(Audit.Map) ||
			!Audit.Map.StartsWith(TEXT("/ProjectWorldData/Generated/")) || Maps.Contains(Audit.Map.ToLower()) ||
			!IsSafeResultPath(Audit.Result) || bOverlap || FPaths::GetCleanFilename(Audit.Result).IsEmpty() ||
			IFileManager::Get().DirectoryExists(*Audit.Result) ||
			IFileManager::Get().FileExists(*Audit.Result))
		{
			UE_LOG(LogProjectWorldStaticPartitionAudit, Error,
				TEXT("Expected a distinct generated map and a fresh validation path: %s %s"), *Audit.Map, *Audit.Result);
			return 2;
		}
		Maps.Add(Audit.Map.ToLower());
		Results.Add(Audit.Result);

		TArray<FString> Paths;
		Parameters.FindRef(TEXT("RuntimeProfiles") + Suffix).ParseIntoArray(Paths, TEXT("|"), false);
		TSet<FString> Ids;
		for (const FString& Path : Paths)
		{
			FProjectWorldRuntimeProfile& Profile = Audit.Profiles.AddDefaulted_GetRef();
			FString Code;
			FString Error;
			if (!ProjectWorldRuntimeProfile::Load(FPaths::ConvertRelativePathToFull(Path), Profile, Code, Error) ||
				Ids.Contains(Profile.ProfileId))
			{
				UE_LOG(LogProjectWorldStaticPartitionAudit, Error,
					TEXT("Invalid or duplicate runtime profile %s: %s %s"), *Path, *Code, *Error);
				return 3;
			}
			Ids.Add(Profile.ProfileId);
		}
		if (!Ids.Contains(Audit.Selected))
		{
			UE_LOG(LogProjectWorldStaticPartitionAudit, Error, TEXT("Missing selected profile for %s."), *Audit.Map);
			return 3;
		}
	}

	for (const FAudit& Audit : Audits)
	{
		TArray<FWorldPartitionReference> References;
		FString Error;
		UWorld* World = ProjectWorldVerify::LoadSavedMap(Audit.Map, References, Error);
		if (!World)
		{
			UE_LOG(LogProjectWorldStaticPartitionAudit, Error, TEXT("%s"), *Error);
			return 4;
		}
		TSharedPtr<FJsonObject> Receipt;
		const bool bAccepted = ProjectWorldStaticPartitionAudit::Capture(
			World, Audit.Profiles, Audit.Selected, Receipt, Error);
		if (!Receipt || !WriteReceipt(Audit.Result, Receipt) || !bAccepted)
		{
			UE_LOG(LogProjectWorldStaticPartitionAudit, Error,
				TEXT("Partition audit or receipt failed for %s (%s): %s"), *Audit.Map, *Audit.Result, *Error);
			return 5;
		}
	}
	return 0;
}
