// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "ProjectWorldAuthoredOverlayRealization.h"

#include "ProjectWorldAuthoredOverlay.h"
#include "ProjectWorldCanonicalBundle.h"
#include "ProjectWorldGeneratedGeometry.h"
#include "ProjectWorldRealizationService.h"

#include "Algo/AllOf.h"
#include "EngineUtils.h"
#include "LevelInstance/LevelInstanceActor.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "WorldPartition/ActorDescContainerInstance.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionHandle.h"

DEFINE_LOG_CATEGORY_STATIC(LogProjectWorldAuthoredOverlayRealization, Log, All);

namespace ProjectWorldAuthoredOverlayRealization
{
	namespace
	{
		constexpr const TCHAR* PlacementTagPrefix = TEXT("ProjectWorld.ActorPlacement=");

		FName ValueTag(const TCHAR* Prefix, const FString& Value)
		{
			return FName(*(FString(Prefix) + Value));
		}

		FString AnchorId(const TArray<FName>& Tags, const FString& Prefix)
		{
			for (const FName& Tag : Tags)
			{
				const FString Value = Tag.ToString();
				if (Value.StartsWith(Prefix))
				{
					return Value.RightChop(Prefix.Len());
				}
			}
			return FString();
		}

		struct FAnchorPolicy
		{
			FString Owner;
			const TCHAR* IdentityPrefix;
			const TCHAR* OwnerPrefix;
			const TCHAR* GuidNamespace;
			const TCHAR* ActorNamePrefix;
			const TCHAR* LabelPrefix;
			bool bSpatial;
			TArray<FName> SetTags;

			FGuid Guid(const FString& Id) const
			{
				return ProjectWorldGeneratedGeometry::StableGuid(Owner + GuidNamespace + Id);
			}
		};

		bool IsCurrentAnchorActor(
			const ALevelInstance& Actor, const FAnchorPolicy& Policy,
			const FProjectWorldAuthoredAnchorEvidence& Evidence)
		{
			const FTransform ExpectedTransform(Evidence.WorldRotation, Evidence.WorldLocation);
			return Actor.GetActorGuid() == Policy.Guid(Evidence.OverlayId) &&
				Actor.IsPackageExternal() &&
				Actor.GetActorTransform().Equals(ExpectedTransform, 0.01) &&
				Actor.GetWorldAssetPackage() == Evidence.AuthoredPackage &&
				Actor.Tags.Contains(ProjectWorldGeneratedGeometry::GeneratedTag) &&
				Actor.Tags.Contains(ValueTag(Policy.OwnerPrefix, Policy.Owner)) &&
				Actor.Tags.Contains(ValueTag(Policy.IdentityPrefix, Evidence.OverlayId)) &&
				Actor.Tags.Contains(ValueTag(TEXT("ProjectWorld.AuthoredPackage="), Evidence.AuthoredPackage)) &&
				Algo::AllOf(Policy.SetTags, [&Actor](FName Tag) { return Actor.Tags.Contains(Tag); }) &&
				Actor.GetIsSpatiallyLoaded() == Policy.bSpatial && !Actor.bEnableAutoLODGeneration;
		}

		bool SaveExternalActor(AActor* Actor)
		{
			UPackage* Package = Actor != nullptr ? Actor->GetExternalPackage() : nullptr;
			if (Package == nullptr)
			{
				return false;
			}
			const FString Filename = FPackageName::LongPackageNameToFilename(
				Package->GetName(), FPackageName::GetAssetPackageExtension());
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
			FSavePackageArgs Arguments;
			Arguments.SaveFlags = SAVE_NoError;
			return UPackage::SavePackage(Package, nullptr, *Filename, Arguments);
		}
	}

	bool Resolve(
		const FProjectWorldCanonicalBundle& Bundle,
		const FString& ProfilePath,
		FProjectWorldAuthoredOverlaySet& OutSet,
		FProjectWorldRealizationResult& OutResult,
		FString& OutErrorCode,
		FString& OutError)
	{
		if (!ProjectWorldAuthoredOverlay::Load(
			ProfilePath, OutSet, OutErrorCode, OutError))
		{
			return false;
		}

		OutResult.AuthoredOverlaySetId = OutSet.OverlaySetId;
		OutResult.AuthoredOverlaySetHash = OutSet.SetHash;
		for (const FProjectWorldAuthoredOverlay& Overlay : OutSet.Overlays)
		{
			FProjectWorldAnchorResolution Resolution;
			if (!ProjectWorldAuthoredOverlay::Resolve(
				Bundle, OutSet, Overlay, Resolution, OutError))
			{
				++OutResult.AuthoredAnchorRefusedCount;
				OutErrorCode = TEXT("authored-overlay-resolution");
				return false;
			}
			if (Resolution.bPlaces && !FPackageName::DoesPackageExist(Overlay.AuthoredPackage))
			{
				++OutResult.AuthoredAnchorRefusedCount;
				OutErrorCode = TEXT("authored-overlay-package");
				OutError = FString::Printf(
					TEXT("Authored package does not exist: %s"), *Overlay.AuthoredPackage);
				return false;
			}

			FProjectWorldAuthoredAnchorEvidence& Evidence = OutResult.AuthoredAnchors.AddDefaulted_GetRef();
			Evidence.OverlayId = Overlay.OverlayId;
			Evidence.AuthoredPackage = Overlay.AuthoredPackage;
			Evidence.WorldLocation = Resolution.WorldLocation;
			Evidence.WorldRotation = Resolution.WorldRotation;
			Evidence.DriftMeters = Resolution.DriftMeters;
			Evidence.HorizontalTotalErrorMeters = Resolution.HorizontalTotalErrorMeters;
			Evidence.VerticalTotalErrorMeters = Resolution.VerticalTotalErrorMeters;
			Evidence.bSurfaceSnapped = Resolution.bSurfaceSnapped;
			Evidence.bPlaces = Resolution.bPlaces;
			++OutResult.AuthoredAnchorResolvedCount;
			OutResult.AuthoredAnchorMaximumDriftMeters = FMath::Max(
				OutResult.AuthoredAnchorMaximumDriftMeters, Resolution.DriftMeters);
			if (Resolution.bPlaces)
			{
				++OutResult.AuthoredAnchorPlacedCount;
			}
			else
			{
				++OutResult.AuthoredMaskCount;
			}
		}
		OutErrorCode.Reset();
		return true;
	}

	static bool Reconcile(
		UWorld* World, const FAnchorPolicy& Policy,
		const TArray<FProjectWorldAuthoredAnchorEvidence>& Anchors, bool bApply,
		FProjectWorldRealizationResult& OutResult, TArray<FString>& OutPackages, FString& OutError)
	{
		TMap<FString, ALevelInstance*> Existing;
		TArray<AActor*> Stale;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			const FString OverlayId = AnchorId(It->Tags, Policy.IdentityPrefix);
			if (OverlayId.IsEmpty() ||
				!It->Tags.Contains(ValueTag(Policy.OwnerPrefix, Policy.Owner)))
			{
				continue;
			}
			ALevelInstance* LevelInstance = Cast<ALevelInstance>(*It);
			if (LevelInstance == nullptr || Existing.Contains(OverlayId))
			{
				OutError = FString::Printf(
					TEXT("Generated authored-overlay identity is invalid or duplicated: %s"), *OverlayId);
				return false;
			}
			Existing.Add(OverlayId, LevelInstance);
		}

		TSet<FString> PlacedIds;
		for (const FProjectWorldAuthoredAnchorEvidence& Evidence : Anchors)
		{
			if (!Evidence.bPlaces)
			{
				continue;
			}
			PlacedIds.Add(Evidence.OverlayId);
			ALevelInstance* Actor = Existing.FindRef(Evidence.OverlayId);
			if (!bApply && (Actor == nullptr || !IsCurrentAnchorActor(*Actor, Policy, Evidence)))
			{
				OutError = TEXT("Saved Level Instance differs from the actor placement: ") + Evidence.OverlayId;
				return false;
			}
			if (Actor == nullptr)
			{
				FActorSpawnParameters SpawnParameters;
				SpawnParameters.Name = FName(*FString::Printf(
					TEXT("%s%s"), Policy.ActorNamePrefix, *Evidence.OverlayId));
				SpawnParameters.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Required_ErrorAndReturnNull;
				SpawnParameters.OverrideActorGuid = Policy.Guid(Evidence.OverlayId);
				Actor = World->SpawnActor<ALevelInstance>(
					ALevelInstance::StaticClass(),
					FTransform(Evidence.WorldRotation, Evidence.WorldLocation),
					SpawnParameters);
				if (Actor == nullptr)
				{
					OutError = FString::Printf(
						TEXT("Cannot create authored-overlay anchor actor: %s"), *Evidence.OverlayId);
					return false;
				}
				++OutResult.CreatedActorCount;
			}
			else
			{
				if (IsCurrentAnchorActor(*Actor, Policy, Evidence))
				{
					++OutResult.PreservedActorCount;
					OutPackages.Add(Actor->GetExternalPackage()->GetName());
					continue;
				}
				++OutResult.UpdatedActorCount;
			}

			const FString AssetName = FPackageName::GetLongPackageAssetName(Evidence.AuthoredPackage);
			const TSoftObjectPtr<UWorld> WorldAsset(
				FSoftObjectPath(Evidence.AuthoredPackage + TEXT(".") + AssetName));
			Actor->SetPackageExternal(true);
			Actor->Modify();
			Actor->SetActorTransform(FTransform(Evidence.WorldRotation, Evidence.WorldLocation));
			if (!Actor->SetWorldAsset(WorldAsset))
			{
				OutError = FString::Printf(
					TEXT("Cannot bind authored package %s to overlay %s."),
					*Evidence.AuthoredPackage, *Evidence.OverlayId);
				return false;
			}
			Actor->Tags.Reset();
			Actor->Tags.Add(ProjectWorldGeneratedGeometry::GeneratedTag);
			Actor->Tags.Add(ValueTag(Policy.OwnerPrefix, Policy.Owner));
			Actor->Tags.Add(ValueTag(Policy.IdentityPrefix, Evidence.OverlayId));
			Actor->Tags.Add(ValueTag(TEXT("ProjectWorld.AuthoredPackage="), Evidence.AuthoredPackage));
			Actor->Tags.Append(Policy.SetTags);
			Actor->SetActorLabel(FString(Policy.LabelPrefix) + Evidence.OverlayId);
			Actor->SetIsSpatiallyLoaded(Policy.bSpatial);
			Actor->bEnableAutoLODGeneration = false;
			Actor->MarkPackageDirty();
			const bool bPersistentMap =
				!World->PersistentLevel->GetPackage()->GetName().StartsWith(TEXT("/Temp/"));
			if (bPersistentMap && !SaveExternalActor(Actor))
			{
				OutError = FString::Printf(
					TEXT("Cannot save authored-overlay anchor actor: %s"), *Evidence.OverlayId);
				return false;
			}
			if (bPersistentMap)
			{
				++OutResult.SelfSavedActorMutationCount;
				OutPackages.Add(Actor->GetExternalPackage()->GetName());
			}
			UE_LOG(
				LogProjectWorldAuthoredOverlayRealization,
				Display,
				TEXT("[ProjectWorldAuthoredOverlayRealization::Apply] Prepared anchor - overlay=%s external=%d package=%s persisted=%d"),
				*Evidence.OverlayId,
				Actor->IsPackageExternal() ? 1 : 0,
				Actor->GetExternalPackage() ? *Actor->GetExternalPackage()->GetName() : TEXT("none"),
				bPersistentMap ? 1 : 0);
		}

		for (const TPair<FString, ALevelInstance*>& Pair : Existing)
		{
			if (!PlacedIds.Contains(Pair.Key))
			{
				Stale.Add(Pair.Value);
			}
		}
		if (!bApply && !Stale.IsEmpty())
		{
			OutError = TEXT("Saved map contains placements absent from the placement profile.");
			return false;
		}
		for (AActor* Actor : Stale)
		{
			if (!World->EditorDestroyActor(Actor, true))
			{
				OutError = TEXT("Cannot remove a stale authored-overlay anchor actor.");
				return false;
			}
			++OutResult.RemovedActorCount;
		}
		return true;
	}

	bool Apply(
		UWorld* World, const FProjectWorldCanonicalBundle& Bundle, const FProjectWorldAuthoredOverlaySet& Set,
		FProjectWorldRealizationResult& OutResult, FString& OutError)
	{
		const FAnchorPolicy Policy{Bundle.GridId, TEXT("ProjectWorld.AuthoredOverlay="), TEXT("ProjectWorld.Grid="),
			TEXT("|authored-overlay|"), TEXT("ProjectWorld_AuthoredOverlay_"), TEXT("Authored Overlay - "), true,
			{ValueTag(TEXT("ProjectWorld.AuthoredOverlaySet="), Set.SetHash),
			 ValueTag(TEXT("ProjectWorld.Resolver="), FString::FromInt(Set.ResolverVersion))}};
		TArray<FString> Packages;
		return Reconcile(World, Policy, OutResult.AuthoredAnchors, true, OutResult, Packages, OutError);
	}

	bool IsPlacementAnchor(const AActor& Actor)
	{
		return !AnchorId(Actor.Tags, PlacementTagPrefix).IsEmpty();
	}

	bool ReconcilePlacements(
		UWorld* World, const FString& MapPackage, const TArray<FProjectWorldAuthoredAnchorEvidence>& Anchors,
		bool bApply, FProjectWorldRealizationResult& OutResult, TArray<FString>& OutPackages, FString& OutError)
	{
		UWorldPartition* Partition = World->GetWorldPartition();
		UActorDescContainerInstance* Container = Partition ? Partition->GetActorDescContainerInstance() : nullptr;
		if (!Container || !World->PersistentLevel->IsUsingExternalActors())
		{
			OutError = TEXT("Actor placement requires a saved World Partition map using external actors.");
			return false;
		}

		TArray<FGuid> OwnedIds;
		for (UActorDescContainerInstance::TIterator<> It(Container); It; ++It)
		{
			if (!AnchorId(It->GetTags(), PlacementTagPrefix).IsEmpty())
			{
				OwnedIds.Add(It->GetGuid());
			}
		}
		TArray<FWorldPartitionReference> Loaded;
		for (const FGuid& Id : OwnedIds)
		{
			FWorldPartitionReference& Reference = Loaded.Emplace_GetRef(Partition, Id);
			if (!Reference.IsValid() || !Reference.GetActor())
			{
				OutError = FString::Printf(TEXT("Cannot load saved placement anchor %s."), *Id.ToString());
				return false;
			}
		}
		const FAnchorPolicy Policy{MapPackage, PlacementTagPrefix, TEXT("ProjectWorld.PlacementMap="),
			TEXT("|actor-placement|"), TEXT("ProjectWorld_ActorPlacement_"), TEXT("Actor Placement - "), false, {}};
		return Reconcile(World, Policy, Anchors, bApply, OutResult, OutPackages, OutError);
	}
}
