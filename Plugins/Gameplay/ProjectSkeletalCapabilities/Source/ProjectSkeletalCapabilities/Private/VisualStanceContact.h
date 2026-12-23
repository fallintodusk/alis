// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "CoreMinimal.h"

class UCapsuleComponent;
class USkeletalMeshComponent;

namespace ProjectVisualStance
{
// Keep the shifted and original footprints overlapping. A rear obstacle must
// not drive the upper body forward through the center of the capsule.
inline bool CanShift(const FVector& Offset, const FVector& Chest, const FVector& Forward, double Radius)
{
	return Offset.SizeSquared2D() < FMath::Square(2. * Radius)
		&& (Offset | Forward) <= FMath::Max(0., -(Chest | Forward)) + UE_KINDA_SMALL_NUMBER;
}

struct FContact
{
	int32 Sweeps = 0;
	bool bResolved = true;
	FVector Offset = FVector::ZeroVector;
};

FContact Fit(const USkeletalMeshComponent& Mesh, const UCapsuleComponent& Capsule,
	const TArray<FTransform>& Pose, const FQuat* OwnerTurn = nullptr);
}
