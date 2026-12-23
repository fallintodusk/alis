// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "CoreMinimal.h"

namespace ProjectFirstPerson
{
inline float AdvanceHeight(float EyeHeight, float PreviousTarget, float TargetHeight, float DeltaSeconds, float& EyeTravelSpeed)
{
	if (TargetHeight != PreviousTarget)
	{
		constexpr float StanceSeconds = .2f;
		// A reversal keeps the full stance speed even if the previous transition was interrupted.
		EyeTravelSpeed = FMath::Max(FMath::Abs(TargetHeight - EyeHeight),
			FMath::Abs(TargetHeight - PreviousTarget)) / StanceSeconds;
	}
	return FMath::FInterpConstantTo(EyeHeight, TargetHeight,
		FMath::Clamp(DeltaSeconds, 0.f, 1.f / 30.f), EyeTravelSpeed);
}

inline FVector FitStandingReference(const FVector& Reference, float ReferenceHeight, float ReferenceRadius,
	float HalfHeight, float Radius, float NearRadius)
{
	// Preserve the authored inset from the crown as the capsule changes height or girth.
	const float WidthScale = Radius / ReferenceRadius;
	const float Inner = FMath::Max(0.f, Radius - NearRadius);
	const float Axis = HalfHeight - Radius;
	const float Z = FMath::Clamp(HalfHeight - (ReferenceHeight - float(Reference.Z)) * WidthScale,
		-Axis - Inner, Axis + Inner);
	const float Cap = FMath::Max(0.f, FMath::Abs(Z) - Axis);
	const float MaxReach = FMath::FloorToFloat(FMath::Sqrt(FMath::Max(0.f, Inner * Inner - Cap * Cap)));
	FVector Desired = (Reference * WidthScale).GetClampedToMaxSize2D(MaxReach);
	Desired.Z = Z;
	return Desired;
}
}
