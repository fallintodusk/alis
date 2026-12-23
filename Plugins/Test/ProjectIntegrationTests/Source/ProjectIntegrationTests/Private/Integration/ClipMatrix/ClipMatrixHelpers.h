// Inline helper functions for ClipMatrix tests.
// Geometry, mesh lookup, JSON loading, debug drawing.
// Separated from ClipMatrixTypes.h to keep the types header lean.

#pragma once

#include "ClipMatrixTypes.h"
#include "LocalBody/LocalBodyAnimInstance.h"
#include "Interfaces/IAssemblyViewConfigSource.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonWriter.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "DrawDebugHelpers.h"

namespace ClipMatrixHelpers
{

// -------------------------------------------------------------------------
// Geometry helpers
// -------------------------------------------------------------------------

inline float ComputeUpperChainLeanDeg(const FVector& UpperChainCameraDelta)
{
	const FVector2D DeltaXZ(UpperChainCameraDelta.X, UpperChainCameraDelta.Z);
	const float DeltaXZLen = DeltaXZ.Size();
	if (DeltaXZLen <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}

	const float DownDot = FMath::Clamp(-UpperChainCameraDelta.Z / DeltaXZLen, -1.0f, 1.0f);
	return FMath::RadiansToDegrees(FMath::Acos(DownDot));
}

inline float ComputePointToSegmentDistance(
	const FVector& Point,
	const FVector& Start,
	const FVector& End,
	FVector* OutClosestPoint = nullptr)
{
	const FVector ClosestPoint = FMath::ClosestPointOnSegment(Point, Start, End);
	if (OutClosestPoint)
	{
		*OutClosestPoint = ClosestPoint;
	}
	return FVector::Dist(Point, ClosestPoint);
}

inline void EvaluateRaySegmentCapsule(
	const FVector& RayOrigin,
	const FVector& RayDir,
	const float RayLength,
	const FVector& SegmentStart,
	const FVector& SegmentEnd,
	const float CapsuleRadius,
	bool& bOutHit,
	float& OutRayDist,
	float& OutPerpDist)
{
	bOutHit = false;
	OutRayDist = -1.f;
	OutPerpDist = -1.f;

	const FVector RayEnd = RayOrigin + RayDir * RayLength;
	FVector ClosestOnRay = FVector::ZeroVector;
	FVector ClosestOnSegment = FVector::ZeroVector;
	FMath::SegmentDistToSegmentSafe(
		RayOrigin, RayEnd,
		SegmentStart, SegmentEnd,
		ClosestOnRay, ClosestOnSegment);

	OutPerpDist = FVector::Dist(ClosestOnRay, ClosestOnSegment);
	if (OutPerpDist > CapsuleRadius)
	{
		return;
	}

	const float HitDist = FVector::DotProduct(ClosestOnRay - RayOrigin, RayDir);
	if (HitDist < 0.f)
	{
		return;
	}

	bOutHit = true;
	OutRayDist = HitDist;
}

inline void DrawDebugSegmentCapsule(
	UWorld* World,
	const FVector& SegmentStart,
	const FVector& SegmentEnd,
	const float Radius,
	const FColor& Color,
	const float LifeTime)
{
	if (!World)
	{
		return;
	}

	const FVector Axis = SegmentEnd - SegmentStart;
	const float SegmentLength = Axis.Size();
	const FVector Center = (SegmentStart + SegmentEnd) * 0.5f;
	const FQuat Rotation = SegmentLength > KINDA_SMALL_NUMBER
		? FQuat::FindBetweenNormals(FVector::UpVector, Axis / SegmentLength)
		: FQuat::Identity;
	DrawDebugCapsule(
		World, Center,
		(SegmentLength * 0.5f) + Radius, Radius,
		Rotation, Color, false, LifeTime, 0, 1.2f);
}

// -------------------------------------------------------------------------
// Mesh helpers
// -------------------------------------------------------------------------

inline USkeletalMeshComponent* FindMeshByRole(AActor* Actor, const FString& Role)
{
	if (!Actor) return nullptr;
	TArray<USkeletalMeshComponent*> Meshes;
	Actor->GetComponents<USkeletalMeshComponent>(Meshes);
	const FString Tag = TEXT("AssemblyRole=") + Role;
	for (USkeletalMeshComponent* M : Meshes)
	{
		if (M->ComponentTags.Contains(FName(*Tag)))
		{
			return M;
		}
	}
	return nullptr;
}

inline USkeletalMeshComponent* FindOwnerVisibleMesh(AActor* Actor)
{
	if (!Actor) return nullptr;

	USkeletalMeshComponent* LocalBody = FindMeshByRole(Actor, TEXT("LocalBody"));
	if (LocalBody && LocalBody->GetSkeletalMeshAsset())
	{
		return LocalBody;
	}
	return nullptr;
}

inline USkeletalMeshComponent* BoundSource(USkeletalMeshComponent* Mesh)
{
	const auto* Anim = Mesh ? Cast<ULocalBodyAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	return Anim ? Anim->GetPoseDiagnostics().CopyPoseNode.SourceMeshComponent.Get() : nullptr;
}

inline FString GetCopyPoseSourceName(USkeletalMeshComponent* Mesh)
{
	return GetNameSafe(BoundSource(Mesh));
}

inline TSharedPtr<FJsonObject> CollectMeshIdentity(AActor* Actor)
{
	TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
	if (!Actor) return Root;

	TArray<USkeletalMeshComponent*> Meshes;
	Actor->GetComponents<USkeletalMeshComponent>(Meshes);

	TArray<TSharedPtr<FJsonValue>> MeshArray;
	for (USkeletalMeshComponent* M : Meshes)
	{
		TSharedPtr<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetStringField(TEXT("name"), M->GetName());
		Obj->SetStringField(TEXT("asset"),
			M->GetSkeletalMeshAsset() ? M->GetSkeletalMeshAsset()->GetName() : TEXT("null"));

		FString RoleStr;
		for (const FName& Tag : M->ComponentTags)
		{
			const FString TagStr = Tag.ToString();
			if (TagStr.StartsWith(TEXT("AssemblyRole=")))
			{
				RoleStr = TagStr.Mid(13);
				break;
			}
		}
		Obj->SetStringField(TEXT("role"), RoleStr);

		Obj->SetStringField(TEXT("animClass"),
			M->GetAnimInstance()
				? M->GetAnimInstance()->GetClass()->GetName()
				: TEXT("none"));
		Obj->SetStringField(TEXT("leaderPose"),
			M->LeaderPoseComponent.IsValid()
				? M->LeaderPoseComponent->GetName()
				: TEXT("none"));
		Obj->SetBoolField(TEXT("hidden"), M->bHiddenInGame);
		Obj->SetBoolField(TEXT("ownerNoSee"), M->bOwnerNoSee);
		Obj->SetBoolField(TEXT("onlyOwnerSee"), M->bOnlyOwnerSee);
		Obj->SetBoolField(TEXT("castHiddenShadow"), M->bCastHiddenShadow);
		Obj->SetBoolField(TEXT("visible"), M->IsVisible());
		Obj->SetStringField(TEXT("parent"),
			M->GetAttachParent() ? M->GetAttachParent()->GetName() : TEXT("root"));

		MeshArray.Add(MakeShared<FJsonValueObject>(Obj));
	}
	Root->SetArrayField(TEXT("meshes"), MeshArray);

	FString ownerVisibleName = TEXT("unknown");
	FString ownerHiddenName = TEXT("unknown");
	for (USkeletalMeshComponent* M : Meshes)
	{
		if (M->bOnlyOwnerSee && M->IsVisible() && !M->bHiddenInGame)
		{
			ownerVisibleName = M->GetName();
		}
		if (M->bOwnerNoSee && !M->bHiddenInGame)
		{
			ownerHiddenName = M->GetName();
		}
	}
	Root->SetStringField(TEXT("ownerVisibleMesh"), ownerVisibleName);
	Root->SetStringField(TEXT("ownerHiddenMesh"), ownerHiddenName);

	return Root;
}

// -------------------------------------------------------------------------
// JSON loading helpers
// -------------------------------------------------------------------------

inline bool LoadHeroView(AActor* Hero, FAssemblyViewConfig& Authored, FAssemblyViewConfig& Generated)
{
	const FString Path = FPaths::ProjectPluginsDir() /
		TEXT("Resources/ProjectObject/Content/Human/Hero/Hero.json");
	FString Json, Eye, Neck;
	TSharedPtr<FJsonObject> Root;
	const TSharedPtr<FJsonObject>* Sections = nullptr;
	const TSharedPtr<FJsonObject>* View = nullptr;
	if (!FFileHelper::LoadFileToString(Json, *Path)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root)
		|| !Root || !Root->TryGetObjectField(TEXT("sections"), Sections)
		|| !(*Sections)->TryGetObjectField(TEXT("view"), View)
		|| !(*View)->TryGetStringField(TEXT("neckOffset"), Neck)
		|| !(*View)->TryGetStringField(TEXT("relativeOffset"), Eye)
		|| !Authored.NeckOffsetFromCamera.InitFromString(Neck)
		|| !Authored.RelativeOffset.InitFromString(Eye)
		|| Authored.RelativeOffset.ContainsNaN() || Authored.NeckOffsetFromCamera.ContainsNaN())
	{
		return false;
	}
	for (UActorComponent* Component : Hero->GetComponents())
	{
		if (auto* Source = Cast<IAssemblyViewConfigSource>(Component))
		{
			return Source->GetViewConfig(Generated)
				&& Generated.RelativeOffset.Equals(Authored.RelativeOffset, 0.001)
				&& Generated.NeckOffsetFromCamera.Equals(Authored.NeckOffsetFromCamera, 0.001);
		}
	}
	return false;
}

// Independent reference for the flat Hero fixture, with no overhead obstructions.
struct FHeroViewReference
{
	double Height = 161;

	FVector Step(const ACharacter* Hero)
	{
		const double Target = Hero->bIsCrouched ? 105.0 : 161.0;
		const double Travel = 56.0 * FMath::Min(1.0 / 30.0, double(Hero->GetWorld()->GetDeltaSeconds())) / 0.2;
		Height += FMath::Clamp(Target - Height, -Travel, Travel);
		return FVector(11, 0, Height - (Hero->bIsCrouched ? 60 : 88));
	}
};

inline bool HasPoseInputs(ACharacter* Hero, USkeletalMeshComponent* Local)
{
	auto* World = FindMeshByRole(Hero, TEXT("WorldBody"));
	if (!Local || !World || !World->GetSkeletalMeshAsset() || !World->GetAnimInstance()
		|| Local != FindOwnerVisibleMesh(Hero) || BoundSource(Local) != World
		|| World->GetSkeletalMeshAsset() != Local->GetSkeletalMeshAsset()
		|| World->GetPredictedLODLevel() != Local->GetPredictedLODLevel())
	{
		return false;
	}
	for (auto* Mesh : { World, Local })
	{
		auto IsPresent = [Mesh](FName Name)
		{
			const int32 Index = Mesh->GetBoneIndex(Name);
			return Mesh->RequiredBones.Contains(Index) && Mesh->GetComponentSpaceTransforms().IsValidIndex(Index)
				&& Mesh->GetBoneTransform(Index).IsValid() && !Mesh->IsBoneHiddenByName(Name);
		};
		for (FName Name : TrackedBones)
		{
			if (!IsPresent(Name)) return false;
		}
		for (const TCHAR* Name : { TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("hand_l"), TEXT("hand_r"),
			TEXT("index_01_l"), TEXT("index_01_r"), TEXT("pinky_01_l"), TEXT("pinky_01_r") })
		{
			if (!IsPresent(FName(Name))) return false;
		}
	}
	return true;
}

} // namespace ClipMatrixHelpers
