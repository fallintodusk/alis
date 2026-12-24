// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "ContactSurface.h"

namespace ClipMatrixHelpers
{
struct FTread
{
	FTransform Transform;
	FVector Min, Max;

	bool Under(const FVector& P) const
	{
		const auto Local = Transform.InverseTransformPosition(P);
		return Local.X >= Min.X && Local.X <= Max.X && Local.Y >= Min.Y && Local.Y <= Max.Y;
	}

	bool CrossesSide(const FVector& A, const FVector& B, const FVector& C) const;
	double Top() const { return Transform.TransformPosition(Max).Z; }
};

struct FSole
{
	double Gap = MAX_dbl;
	int32 Tread = INDEX_NONE, Vertex = INDEX_NONE;
	FVector Position = FVector::ZeroVector;

	void Add(const FVector& Point, int32 Index, const TArray<FTread>& Steps)
	{
		// The fixture is ordered from highest to lowest, including shared edges.
		for (int32 I = 0; I < Steps.Num(); ++I)
		{
			if (!Steps[I].Under(Point)) continue;
			const double Height = Point.Z - Steps[I].Top();
			if (Height < Gap) *this = {Height, I, Index, Point};
			return;
		}
	}

	bool Near() const;
};

// The sampled speed curve describes authored intent. UE's private lock
// state can also release a plant for excessive extension or twist.
struct FPlantSignal
{
	double Speed = -1., Threshold = 0.;
	FVector Ball = FVector::ZeroVector;

	bool Available() const
	{
		return FMath::IsFinite(Speed) && Speed >= 0. && FMath::IsFinite(Threshold)
			&& Threshold > 0. && !Ball.ContainsNaN();
	}

	bool Slow() const { return Available() && Speed < Threshold; }

	static bool CanStartHold(bool bLooping, const FPlantSignal (&Feet)[2])
	{
		return bLooping && Feet[0].Slow() && Feet[1].Slow();
	}
};

struct FSplitTurn
{
	struct FAnchor
	{
		FVector Ball = FVector::ZeroVector;
		double Elapsed = 0.;
		bool bActive = false;
	};
	FAnchor Anchors[2];
	int32 Tread[2] = {INDEX_NONE, INDEX_NONE};
	uint64 Last = 0, FirstFailure = 0;
	int32 Lod = INDEX_NONE, Count = 0, HoldCount = 0;
	double Time = 0., HoldTime = 0., StartYaw = 0., Turn = 0., PeakDrift = 0.;
	bool bTurning = false, TurnContact[2]{};

	void Observe(uint64 Frame, double Dt, double Speed, double Yaw, int32 CurrentLod, bool bCrossing,
		bool bTurn, const FSole (&Feet)[4], const FPlantSignal (&Signal)[2]);
	bool Sustained() const
	{
		return HoldCount >= 3 && HoldTime >= 1. && !FirstFailure && Time >= 1. && Turn > 45.
			&& TurnContact[0] && TurnContact[1];
	}
};

struct FStairSurface
{
	struct FSample
	{
		uint64 Frame;
		FVector Pelvis, DriverPelvis;
		double ActorYaw, DeltaSeconds;
		FPlantSignal Plant[2];
		double Speed, Angle[2], Thigh[2], Calf[2];
	};
	uint64 HoldFrame = 0, TurnFrame = 0;
	TArray<FSample> Samples;
	FContactSurface Skin;

	bool Capture(USkeletalMeshComponent& Mesh, USkeletalMeshComponent& Driver, uint64 Frame,
		const TArray<FTransform>* Pose = nullptr);
	bool Measure(USkeletalMeshComponent& Mesh, const TArray<UStaticMeshComponent*>& Steps,
		const FString& Label, const FString& Root, FAutomationTestBase& Test, bool bSplit, bool bDiagnostic = false);
};
}
