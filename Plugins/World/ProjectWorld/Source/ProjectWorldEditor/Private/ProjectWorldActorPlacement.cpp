// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "ProjectWorldActorPlacement.h"

#include "ProjectWorldAuthoredOverlayRealization.h"
#include "ProjectWorldDataRoots.h"
#include "ProjectWorldRealizationService.h"
#include "ProjectWorldSchemaReference.h"

#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Serialization/JsonSerializer.h"
#include "Utilities/ProjectSha256.h"

namespace ProjectWorldRealization
{
	UWorld* LoadOrCreateWorld(const FString& MapPackagePath, bool& bOutExisting, FString& OutError);
}

namespace ProjectWorldActorPlacement
{
	namespace
	{
		bool IsPlacementId(const FString& Id)
		{
			for (const TCHAR C : Id)
			{
				if (!(C >= 'a' && C <= 'z') && !(C >= '0' && C <= '9') && C != '_')
				{
					return false;
				}
			}
			return !Id.IsEmpty() && Id.Len() <= 64;
		}

		bool ReadPlacements(const FString& Path, const FString& Map, const FProjectWorldDataRoots& Roots,
			TArray<FProjectWorldAuthoredAnchorEvidence>& Out, FString& OutError)
		{
			FString Json;
			TSharedPtr<FJsonObject> Profile;
			const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
			if (!FFileHelper::LoadFileToString(Json, *Path) ||
				!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Profile) ||
				!Profile || Profile->Values.Num() != 4 || !Profile->HasTypedField<EJson::String>(TEXT("$schema")) ||
				!Profile->HasTypedField<EJson::Number>(TEXT("schema_version")) ||
				Profile->GetNumberField(TEXT("schema_version")) != 1.0 ||
				!Profile->HasTypedField<EJson::String>(TEXT("map_package")) ||
				Profile->GetStringField(TEXT("map_package")) != Map ||
				!Profile->TryGetArrayField(TEXT("placements"), Entries))
			{
				OutError = TEXT("Invalid actor placement profile or wrong target map.");
				return false;
			}
			if (!ProjectWorldSchemaReference::ResolvesToCanonical(Path, Profile->GetStringField(TEXT("$schema")),
				TEXT("project_world_actor_placement.schema.json"), OutError))
			{
				return false;
			}

			TSet<FString> Ids;
			for (const TSharedPtr<FJsonValue>& Entry : *Entries)
			{
				const TSharedPtr<FJsonObject>* Object = nullptr;
				FString Id, Package, AssetFilename;
				if (!Entry->TryGetObject(Object) || !Object || !*Object ||
					!(*Object)->HasTypedField<EJson::String>(TEXT("id")) ||
					!(*Object)->TryGetStringField(TEXT("id"), Id) || !IsPlacementId(Id) ||
					Ids.Contains(Id) ||
					!(*Object)->HasTypedField<EJson::String>(TEXT("level_package")) ||
					!(*Object)->TryGetStringField(TEXT("level_package"), Package) ||
					!Roots.IsAuthoredPackage(Package) || !FPackageName::DoesPackageExist(Package, &AssetFilename) ||
					!AssetFilename.EndsWith(FPackageName::GetMapPackageExtension()))
				{
					OutError = TEXT("Invalid or duplicate actor placement or missing authored level: ") + Id;
					return false;
				}

				FVector Position = FVector::ZeroVector;
				double Yaw = 0.0;
				const TArray<TSharedPtr<FJsonValue>>* Coordinates = nullptr;
				const bool bPosition = (*Object)->HasField(TEXT("position_cm"));
				const bool bYaw = (*Object)->HasField(TEXT("yaw_degrees"));
				if ((*Object)->Values.Num() != 2 + static_cast<int32>(bPosition) + static_cast<int32>(bYaw) ||
					(bPosition && (!(*Object)->TryGetArrayField(TEXT("position_cm"), Coordinates) || Coordinates->Num() != 3)) ||
					(bYaw && (!(*Object)->HasTypedField<EJson::Number>(TEXT("yaw_degrees")) ||
						!(*Object)->TryGetNumberField(TEXT("yaw_degrees"), Yaw) || !FMath::IsFinite(Yaw) || FMath::Abs(Yaw) > 360.0)))
				{
					OutError = TEXT("Invalid placement transform: ") + Id;
					return false;
				}
				for (int32 Axis = 0; bPosition && Axis < 3; ++Axis)
				{
					const TSharedPtr<FJsonValue>& Coordinate = (*Coordinates)[Axis];
					if (Coordinate->Type != EJson::Number || !Coordinate->TryGetNumber(Position[Axis]) ||
						!FMath::IsFinite(Position[Axis]))
					{
						OutError = TEXT("Invalid local coordinate for placement: ") + Id;
						return false;
					}
				}
				Ids.Add(Id);
				FProjectWorldAuthoredAnchorEvidence& Anchor = Out.AddDefaulted_GetRef();
				Anchor.OverlayId = Id;
				Anchor.AuthoredPackage = Package;
				Anchor.WorldLocation = Position;
				Anchor.WorldRotation = FRotator(0.0, Yaw, 0.0);
				Anchor.bPlaces = true;
			}
			Out.Sort([](const auto& A, const auto& B) { return A.OverlayId < B.OverlayId; });
			return true;
		}
	}

	int32 Run(const FString& ProfilePath, const FString& MapPackage, const FString& ResultPath, bool bApply)
	{
		if (!FPaths::IsUnderDirectory(ResultPath, FPaths::Combine(FPaths::ProjectDir(), TEXT("tmp/world"))) ||
			FPaths::IsSamePath(ProfilePath, ResultPath))
		{
			return 2;
		}
		FString Error, Hash, VerifiedHash;
		TArray<FProjectWorldAuthoredAnchorEvidence> Anchors;
		TArray<FString> Packages;
		FProjectWorldRealizationResult Result;
		FProjectWorldDataRoots Roots;
		bool bExisting = false;
		bool bAccepted = false;
		TArray<FString> MapSegments;
		MapPackage.ParseIntoArray(MapSegments, TEXT("/"), true);
		if (!MapSegments.IsEmpty() && FProjectWorldDataRoots::Resolve(MapSegments[0], Roots, Error) &&
			Roots.IsGeneratedPackage(MapPackage) &&
			FProjectSha256::HashFile(ProfilePath, Hash) && ReadPlacements(ProfilePath, MapPackage, Roots, Anchors, Error) &&
			FProjectSha256::HashFile(ProfilePath, VerifiedHash) && Hash == VerifiedHash &&
			FPackageName::DoesPackageExist(MapPackage))
		{
			UWorld* World = ProjectWorldRealization::LoadOrCreateWorld(MapPackage, bExisting, Error);
			bAccepted = World && bExisting &&
				ProjectWorldAuthoredOverlayRealization::ReconcilePlacements(
					World, MapPackage, Anchors, bApply, Result, Packages, Error);
		}
		if (Error.IsEmpty() && !bAccepted)
		{
			Error = TEXT("Actor placement requires a readable profile and an existing generated map.");
		}
		TSharedRef<FJsonObject> Receipt = MakeShared<FJsonObject>();
		Receipt->SetStringField(TEXT("status"), bAccepted ? TEXT("accepted") : TEXT("rejected"));
		Receipt->SetStringField(TEXT("detail"), Error);
		Receipt->SetStringField(TEXT("map_package"), MapPackage);
		Receipt->SetStringField(TEXT("actor_placement_profile_sha256"), Hash);
		Receipt->SetNumberField(TEXT("saved_anchors"), Result.SelfSavedActorMutationCount);
		Receipt->SetNumberField(TEXT("removed_anchors"), Result.RemovedActorCount);
		TArray<TSharedPtr<FJsonValue>> Values;
		for (const FString& Package : Packages)
		{
			Values.Add(MakeShared<FJsonValueString>(Package));
		}
		Receipt->SetArrayField(TEXT("anchor_packages"), Values);
		FString Json;
		if (!FJsonSerializer::Serialize(Receipt, TJsonWriterFactory<>::Create(&Json)) ||
			!FFileHelper::SaveStringToFile(Json, *ResultPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			return 7;
		}
		return bAccepted ? 0 : 2;
	}
}
