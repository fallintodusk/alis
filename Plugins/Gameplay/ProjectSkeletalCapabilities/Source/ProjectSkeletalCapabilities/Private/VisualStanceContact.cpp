// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "VisualStanceContact.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "VisualArmContact.h"

namespace ProjectVisualStance
{
// The collision capsule does not enclose a stride, a bent knee or the fingers.
// Translate the published pose as one unit so feet stay at their animated height.
FContact Fit(const USkeletalMeshComponent& Mesh, const UCapsuleComponent& Capsule,
	const TArray<FTransform>& Pose, const FQuat* OwnerTurn)
{
	struct FSupport { FVector Center; double Radius; };
	TArray<FSupport, TInlineAllocator<11>> Points;
	const FTransform Frame = Mesh.GetComponentTransform();
	auto Joint = [&](FName Bone, FVector& Position)
	{
		const int32 Id = Mesh.GetBoneIndex(Bone);
		if (!Pose.IsValidIndex(Id) || !Mesh.RequiredBones.Contains(Id) || !Pose[Id].IsValid()) return false;
		Position = Frame.TransformPosition(Pose[Id].GetLocation());
		if (OwnerTurn) Position = Frame.GetLocation() + OwnerTurn->RotateVector(Position - Frame.GetLocation());
		return true;
	};
	auto Side = [&](FName Knee, FName Ankle, FName Toe, FName Shoulder, FName Elbow, FName Wrist, FName Finger)
	{
		FVector K, A, T, S, E, W, F;
		if (Joint(Ankle, A) && Joint(Toe, T) && Joint(Knee, K))
		{
			// The ankle-to-ball span covers the toe box and the bent knee.
			const double Span = FVector::Distance(A, T);
			Points.Add({T, Span});
			Points.Add({K, Span});
		}
		if (!OwnerTurn && Joint(Shoulder, S) && Joint(Elbow, E) && Joint(Wrist, W))
		{
			const double Radius = ProjectVisualArmContact::JointRadius(S, E, W);
			Points.Add({W, Radius});
			Points.Add({E, Radius});
			if (Joint(Finger, F)) Points.Add({F, Radius});
		}
	};
	Side(TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("middle_02_l"));
	Side(TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("middle_02_r"));
	FVector Head, Neck;
	if (!OwnerTurn && Joint(TEXT("head"), Head) && Joint(TEXT("neck_01"), Neck))
		Points.Add({Head, FVector::Distance(Head, Neck)});

	const FVector Center = Capsule.GetComponentLocation();
	const double Radius = Capsule.GetScaledCapsuleRadius();
	const double Axis = Capsule.GetScaledCapsuleHalfHeight() - Radius;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(VisualStanceContact), false, Mesh.GetOwner());
	const FCollisionResponseParams Response(Capsule.GetCollisionResponseToChannels());
	FContact Result;
	// In open space one overlap can rule out every horizontal sweep. Include
	// the axis starts as well as the endpoints so a thin wall cannot be missed.
	FBox Bounds(ForceInit);
	for (auto& Point : Points)
	{
		Point.Center.Z = FMath::Clamp(Point.Center.Z, Center.Z - Axis, Center.Z + Axis);
		if (Point.Radius <= UE_SMALL_NUMBER || FVector::Dist2D(Center, Point.Center) + Point.Radius <= Radius) continue;
		const FVector Start(Center.X, Center.Y, Point.Center.Z);
		Bounds += FBox::BuildAABB(Start, FVector(Point.Radius));
		Bounds += FBox::BuildAABB(Point.Center, FVector(Point.Radius));
	}
	if (!Bounds.IsValid || !Mesh.GetWorld()->OverlapBlockingTestByChannel(Bounds.GetCenter(), FQuat::Identity,
		Capsule.GetCollisionObjectType(), FCollisionShape::MakeBox(Bounds.GetExtent()), Query, Response)) return Result;

	FVector Offset = FVector::ZeroVector;
	// Confirm against all supports after each displacement, including the opposite wall.
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		bool bBlocked = false;
		for (const auto& Point : Points)
		{
			const FVector End = Point.Center + Offset;
			if (Point.Radius <= UE_SMALL_NUMBER || FVector::Dist2D(Center, End) + Point.Radius <= Radius) continue;
			// Start at a safe point on the axis. Keep the query parallel to the floor.
			FHitResult Hit;
			++Result.Sweeps;
			if (!Mesh.GetWorld()->SweepSingleByChannel(Hit, FVector(Center.X, Center.Y, End.Z), End,
				FQuat::Identity, Capsule.GetCollisionObjectType(), FCollisionShape::MakeSphere(Point.Radius),
				Query, Response)) continue;
			if (Hit.bStartPenetrating)
			{
				Result.bResolved = false;
				return Result;
			}
			if (!FMath::IsNearlyZero(Hit.ImpactNormal.Z, .01)) continue;
			const FVector Normal = Hit.ImpactNormal.GetSafeNormal2D();
			const double Gap = (End - Hit.ImpactPoint) | Normal;
			Offset += Normal * FMath::Max(0., Point.Radius + .1 - Gap);
			bBlocked = true;
		}
		if (!bBlocked)
		{
			FVector Chest;
			if (!Offset.IsNearlyZero() && (!Joint(TEXT("spine_05"), Chest)
				|| !CanShift(Offset, Chest - Center, Capsule.GetForwardVector(), Radius)))
			{
				Result.bResolved = false;
				return Result;
			}
			Result.Offset = Frame.InverseTransformVector(Offset);
			return Result;
		}
	}
	Result.bResolved = false;
	return Result;
}
}
