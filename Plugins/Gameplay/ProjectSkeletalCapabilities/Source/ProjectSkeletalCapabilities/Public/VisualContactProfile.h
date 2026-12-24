// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
// One callback covers one published visual pose and both arms.
struct FProjectContactSample
{
	int32 MissingArms = 2;
	int32 SkippedArms = 0;
	int32 Sweeps = 0, StanceSweeps = 0;
	int32 StanceOverlaps = 0, StancePenetrations = 0, SupportQueries = 0;
	int32 VisitedBones = 0;
	int32 InitialOverlaps = 0;
	int32 Unresolved = 0;
};

struct FProjectContactTotals
{
	int32 Poses = 0, FreePoses = 0, ContactPoses = 0, SkippedPoses = 0;
	int32 MissingArms = 0, SkippedArms = 0, InitialOverlaps = 0, Unresolved = 0;
	int32 Sweeps = 0, MaxSweeps = 0, VisitedBones = 0;
	int32 StanceSweeps = 0, MaxStanceSweeps = 0;
	int32 StanceOverlaps = 0, StancePenetrations = 0, SupportQueries = 0;
	double FreeUs = 0, ContactUs = 0, PeakUs = 0;
	uint64 LastUnresolvedFrame = MAX_uint64;

	void Add(const FProjectContactSample& Sample, double Microseconds)
	{
		++Poses;
		MissingArms += Sample.MissingArms;
		SkippedArms += Sample.SkippedArms;
		InitialOverlaps += Sample.InitialOverlaps;
		Unresolved += Sample.Unresolved;
		if (Sample.Unresolved || Sample.InitialOverlaps) LastUnresolvedFrame = GFrameCounter;
		Sweeps += Sample.Sweeps;
		StanceSweeps += Sample.StanceSweeps;
		StanceOverlaps += Sample.StanceOverlaps;
		StancePenetrations += Sample.StancePenetrations;
		SupportQueries += Sample.SupportQueries;
		MaxStanceSweeps = FMath::Max(MaxStanceSweeps, Sample.StanceSweeps);
		VisitedBones += Sample.VisitedBones;
		MaxSweeps = FMath::Max(MaxSweeps, Sample.Sweeps);
		PeakUs = FMath::Max(PeakUs, Microseconds);
		if (Sample.VisitedBones || Sample.Unresolved || Sample.InitialOverlaps)
		{
			++ContactPoses;
			ContactUs += Microseconds;
		}
		else if (Sample.Sweeps || Sample.StanceSweeps)
		{
			++FreePoses;
			FreeUs += Microseconds;
		}
		else ++SkippedPoses;
	}

	// A resolved owner copy can skip all arm sweeps for a whole turn.
	bool HasResolvedPoses(int32 RequiredPoses = 1) const
	{
		return RequiredPoses > 0 && Poses >= RequiredPoses && !MissingArms && !InitialOverlaps && !Unresolved;
	}

	bool IsClear() const
	{
		return HasResolvedPoses() && MaxSweeps > 0 && MaxSweeps <= 16 && MaxStanceSweeps <= 33 && PeakUs > 0;
	}

	FString Describe(const TCHAR* Role) const
	{
		return FString::Printf(TEXT("VisualContact %s poses=%d free=%d avgFreeUs=%.3f contact=%d avgContactUs=%.3f peakUs=%.3f sweeps=%d maxSweeps=%d stanceSweeps=%d maxStanceSweeps=%d visitedBones=%d skippedArms=%d missingArms=%d initialOverlaps=%d unresolved=%d stanceOverlaps=%d stancePenetrations=%d supportQueries=%d"),
			Role, Poses, FreePoses, FreeUs / FMath::Max(1, FreePoses), ContactPoses,
			ContactUs / FMath::Max(1, ContactPoses), PeakUs, Sweeps, MaxSweeps, StanceSweeps, MaxStanceSweeps, VisitedBones,
			SkippedArms, MissingArms, InitialOverlaps, Unresolved, StanceOverlaps, StancePenetrations, SupportQueries);
	}
};

// Optional readback for same-frame skin comparisons. Ordinary timing runs
// leave this disabled so copying transforms does not bias the profile.
struct FProjectContactStages
{
	uint64 Frame = MAX_uint64;
	TArray<FTransform> Retarget, Arms;
	FVector Offset = FVector::ZeroVector;
	bool bResolved = false;
};

struct FProjectContactProfile
{
	TOptional<FProjectContactStages> Stages;
	FProjectContactTotals World, Owner;
};
#endif
