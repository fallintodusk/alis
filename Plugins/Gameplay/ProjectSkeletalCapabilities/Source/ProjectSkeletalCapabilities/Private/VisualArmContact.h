// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "CoreMinimal.h"
#include "Engine/HitResult.h"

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
EResult Resolve(const FVector& Shoulder, const FVector& Elbow, const FVector& Wrist, float Radius,
	TFunctionRef<bool(const FVector&, FHitResult&)> Sweep, FQuat& OutTurn);
}
