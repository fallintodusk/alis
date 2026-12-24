// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "CoreMinimal.h"

class UCharacterMovementComponent;
class UCapsuleComponent;
class USkeletalMeshComponent;

namespace ProjectVisualStance
{
bool IsFloorContact(const UCharacterMovementComponent& Movement, const FHitResult& Hit);

inline bool FootprintsOverlap(const FVector& Offset, double Radius)
{
	return Offset.SizeSquared2D() < FMath::Square(2. * Radius);
}

// A rear obstacle must not drive the upper body through the capsule center.
inline bool CanShift(const FVector& Offset, const FVector& Chest, const FVector& Forward, double Radius)
{
	return FootprintsOverlap(Offset, Radius)
		&& (Offset | Forward) <= FMath::Max(0., -(Chest | Forward)) + UE_KINDA_SMALL_NUMBER;
}

// Only horizontal translation is allowed. Resolve the component of UE's
// separation vector still required at the animated end of the sweep.
inline bool PlanarAdjustment(const FVector& Normal, const FVector& ToContact, double Depth, FVector& Out)
{
	if (!Normal.IsNormalized() || !FMath::IsFinite(Depth) || Depth < 0.) return false;
	const double Missing = (Normal | ToContact) + Depth;
	if (Missing < 0.)
	{
		Out = FVector::ZeroVector;
		return true;
	}
	const double Horizontal = Normal.Size2D();
	if (Horizontal < UE_KINDA_SMALL_NUMBER) return false;
	Out = Normal.GetSafeNormal2D() * (Missing / Horizontal + .1);
	return true;
}

constexpr int32 MaxPasses = 3;
constexpr int32 MaxSupportQueries = 2 * 6 * MaxPasses;

struct FContact
{
	int32 Sweeps = 0, SupportQueries = 0;
#if WITH_DEV_AUTOMATION_TESTS
	int32 Overlaps = 0, PenetrationQueries = 0;
#endif
	bool bResolved = true;
	FVector Offset = FVector::ZeroVector;
};

bool IsStepSupport(const UCharacterMovementComponent& Movement, const FHitResult& Hit,
	double Span, const FCollisionQueryParams& Query, FContact& Result);

FContact Fit(const USkeletalMeshComponent& Mesh, const UCapsuleComponent& Capsule,
	const TArray<FTransform>& Pose);
}
