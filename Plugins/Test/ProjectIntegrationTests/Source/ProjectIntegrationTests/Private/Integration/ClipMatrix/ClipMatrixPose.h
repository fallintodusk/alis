// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "Components/SkeletalMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Dom/JsonObject.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "SceneView.h"

namespace ClipMatrixHelpers
{
void RecordMotionSelection(FJsonObject& Row, USkeletalMeshComponent* Driver, USkeletalMeshComponent* Body);

// Measure both ends of the owner opening against the actual viewport.
inline bool CollectViewClearance(APlayerController* PC, USkeletalMeshComponent* Local,
	const FVector& Eye, double& OutGap)
{
	auto* Player = PC ? PC->GetLocalPlayer() : nullptr;
	FSceneViewProjectionData View;
	FPlane Bottom;
	if (!Player || !Player->ViewportClient || !Player->GetProjectionData(Player->ViewportClient->Viewport, View)
		|| !View.ViewOrigin.Equals(Eye, .1) || !View.ComputeViewProjectionMatrix().GetFrustumBottomPlane(Bottom))
	{
		return false;
	}
	if (!PC->PlayerCameraManager) return false;
	FMinimalViewInfo Lens = PC->PlayerCameraManager->GetCameraCacheView();
	Lens.FOV = PC->PlayerCameraManager->GetFOVAngle();
	auto Clearance = [&](FName Bone)
	{
		const FVector Point = Local->GetSocketLocation(Bone);
		return Bottom.PlaneDot(Lens.bUseFirstPersonParameters && Local->FirstPersonPrimitiveType == EFirstPersonPrimitiveType::FirstPerson
			? Lens.TransformWorldToFirstPerson(Point, false) : Point);
	};
	const double Gap = FMath::Min(Clearance(TEXT("neck_01")), Clearance(TEXT("head")));
	if (!FMath::IsFinite(Gap)) return false;
	OutGap = Gap;
	return true;
}

inline TSharedPtr<FJsonObject> CollectArmPose(USkeletalMeshComponent* Source, USkeletalMeshComponent* Local)
{
	auto Row = MakeShared<FJsonObject>();
	Row->SetNumberField(TEXT("deltaSeconds"), FApp::GetDeltaTime());
	auto Angle = [](FVector A, FVector B) { return FMath::RadiansToDegrees(FMath::Acos(A | B)); };
	for (FString Side : { FString(TEXT("l")), FString(TEXT("r")) })
	{
		const FName Hand(*(TEXT("hand_") + Side));
		const FName Index(*(TEXT("index_01_") + Side));
		const FName Pinky(*(TEXT("pinky_01_") + Side));
		FVector WorldFinger = FVector::ZeroVector, WorldPalm = FVector::ZeroVector;
		const FTransform A = Source->GetSocketTransform(Hand, RTS_Actor);
		const FTransform B = Local->GetSocketTransform(Hand, RTS_Actor);
		Row->SetNumberField(Side + TEXT("WristDeg"), FMath::RadiansToDegrees(A.GetRotation().AngularDistance(B.GetRotation())));
		Row->SetNumberField(Side + TEXT("ReachCm"), FVector::Distance(A.GetLocation(), B.GetLocation()));
		for (auto* Mesh : { Source, Local })
		{
			const FString Key = Side + (Mesh == Source ? TEXT("World") : TEXT("Local"));
			const auto Wrist = Mesh->GetSocketTransform(Hand, RTS_Actor);
			const FVector Elbow = Mesh->GetSocketTransform(FName(*(TEXT("lowerarm_") + Side)), RTS_Actor).GetLocation();
			const FVector Arm = Mesh->GetSocketTransform(FName(*(TEXT("upperarm_") + Side)), RTS_Actor).GetLocation();
			const FVector U = (Elbow - Arm).GetSafeNormal();
			const FVector V = (Wrist.GetLocation() - Elbow).GetSafeNormal();
			const FVector N = U ^ V;
			Row->SetNumberField(Key + TEXT("FlexDeg"), Angle(U, V));
			Row->SetStringField(Key + TEXT("Plane"), N.Size() < .01 ? TEXT("singular") : N.GetSafeNormal().ToString());
			Row->SetStringField(Key + TEXT("Hand"), Wrist.ToString());
			Row->SetStringField(Key + TEXT("WristQuat"), Wrist.GetRotation().ToString());

			// Compare matching sides using the finger bases on the same skeleton.
			if (Mesh->GetBoneIndex(Index) == INDEX_NONE || Mesh->GetBoneIndex(Pinky) == INDEX_NONE) continue;
			const FVector I = Mesh->GetSocketTransform(Index, RTS_Actor).GetLocation() - Wrist.GetLocation();
			const FVector P = Mesh->GetSocketTransform(Pinky, RTS_Actor).GetLocation() - Wrist.GetLocation();
			const FVector Finger = (I + P).GetSafeNormal();
			const FVector Palm = (I ^ P).GetSafeNormal();
			if (Mesh == Source)
			{
				WorldFinger = Finger;
				WorldPalm = Palm;
			}
			else if (WorldFinger.IsNormalized() && WorldPalm.IsNormalized() && Finger.IsNormalized() && Palm.IsNormalized())
			{
				Row->SetNumberField(Side + TEXT("PalmDeg"), Angle(WorldPalm, Palm));
				Row->SetNumberField(Side + TEXT("FingerDeg"), Angle(WorldFinger, Finger));
			}
		}
	}
	return Row;
}
}
