// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "Components/SkeletalMeshComponent.h"

namespace ClipMatrixHelpers
{
// Reconstruct from the published world-space pose so the two representations
// and scaled test characters are checked independently of the sweep inputs.
struct FArmContactEnvelope
{
	FVector Shoulder, Elbow, Wrist;

	static bool Read(USkeletalMeshComponent& Mesh, const FString& Side, FArmContactEnvelope& Arm)
	{
		auto ReadJoint = [&](const TCHAR* Prefix, FVector& Point)
		{
			const int32 Index = Mesh.GetBoneIndex(FName(*(Prefix + Side)));
			if (Index == INDEX_NONE || !Mesh.RequiredBones.Contains(Index)) return false;
			Point = Mesh.GetBoneTransform(Index).GetLocation();
			return !Point.ContainsNaN();
		};
		return ReadJoint(TEXT("upperarm_"), Arm.Shoulder) && ReadJoint(TEXT("lowerarm_"), Arm.Elbow)
			&& ReadJoint(TEXT("hand_"), Arm.Wrist) && Arm.UpperLength() > 0 && Arm.LowerLength() > 0;
	}

	double UpperLength() const { return FVector::Distance(Shoulder, Elbow); }
	double LowerLength() const { return FVector::Distance(Elbow, Wrist); }
	double Radius() const { return (UpperLength() + LowerLength()) / 7.; }

	bool Clears(const FPlane& Plane) const
	{
		// Allow 0.1 mm for float sweep and published pose roundoff, one tenth
		// of the margin added by the contact correction.
		const double Limit = Radius() - .01;
		return UpperLength() > 0 && LowerLength() > 0 && FMath::IsFinite(Limit)
			&& Plane.PlaneDot(Elbow) >= Limit && Plane.PlaneDot(Wrist) >= Limit;
	}
};
}
