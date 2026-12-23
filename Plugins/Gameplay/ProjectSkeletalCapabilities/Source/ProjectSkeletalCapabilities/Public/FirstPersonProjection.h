// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "CoreMinimal.h"

class UCameraComponent;
class APawn;

// Centered perspective lens used by the capsule and the copied pose.
struct PROJECTSKELETALCAPABILITIES_API FProjectFirstPersonProjection
{
	float VerticalHalfFov;
	float NearRadius;
	float OwnerFov = 0.f;

	static FProjectFirstPersonProjection Resolve(const APawn& Pawn, const UCameraComponent& Camera);
};
