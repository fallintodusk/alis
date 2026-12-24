// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "ContactSurface.h"

namespace ClipMatrixHelpers
{
// Read scene collision during the pose sample, before measuring any skin.
struct FSceneKneeTargets
{
	TOptional<FVector> Pole[2];
	int32 BlockedStarts = 0;
	bool Capture(const USkeletalMeshComponent& Mesh);
};

// Replay the same published skin with a changed knee pole or an FBIK goal.
// This counterfactual never publishes a pose to a mesh.
struct FNativeLegReplay
{
	enum class EMode { TwoBone, Pinned, PrePull, Guided };

	double FootAngle = 0, FootDrift = 0, PelvisDrift = 0, KneeError = 0, LengthError = 0;
	double TargetError = 0;
	FName Knee;
	bool Solve(USkeletalMeshComponent& Mesh, FContactSurface::FFrame& Frame,
		const TArray<FVector>& Crossings, EMode Mode);
	bool SolvePole(USkeletalMeshComponent& Mesh, FContactSurface::FFrame& Frame,
		int32 Side, const FVector& Pole);

private:
	bool Solve(USkeletalMeshComponent& Mesh, FContactSurface::FFrame& Frame,
		const TArray<FVector>& Crossings, EMode Mode, int32 Side, const FVector& Pole);
};
}
