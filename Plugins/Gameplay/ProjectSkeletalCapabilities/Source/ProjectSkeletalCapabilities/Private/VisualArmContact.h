// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "CoreMinimal.h"
#include "Engine/HitResult.h"
#include "CollisionShape.h"

struct FProjectContactSegment
{
	FVector A, B;
	double Radius;

	FVector Center() const { return (A + B) * .5; }
	FQuat Rotation() const { return A == B ? FQuat::Identity : FQuat::FindBetweenNormals(FVector::UpVector, (B - A).GetSafeNormal()); }
	FCollisionShape Shape() const
	{
		const double Length = FVector::Distance(A, B);
		return Length > UE_SMALL_NUMBER ? FCollisionShape::MakeCapsule(Radius, Radius + .5 * Length)
			: FCollisionShape::MakeSphere(Radius);
	}
};

namespace ProjectVisualArmContact
{
// Size the joint proxy from rigid segments so elbow flexion cannot shrink it.
inline float JointRadius(const FVector& Shoulder, const FVector& Elbow, const FVector& Wrist)
{
	return float((FVector::Distance(Shoulder, Elbow) + FVector::Distance(Elbow, Wrist)) / 7.);
}

enum class EResult : uint8 { Clear, Corrected, InitialOverlap, Unresolved };

// The sweep always starts at the same torso point. Accept a turn only after
// both joints are clear in that orientation, including previously hidden faces.
EResult Resolve(const FVector& Shoulder, const FVector& Elbow, const FVector& Wrist, const FVector& Finger, float Radius,
	TFunctionRef<bool(const FProjectContactSegment&, FHitResult&)> Sweep, FQuat& OutTurn);
}
