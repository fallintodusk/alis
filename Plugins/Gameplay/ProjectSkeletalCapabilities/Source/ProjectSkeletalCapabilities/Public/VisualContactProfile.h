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
	bool bTurnShift = false;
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
	double FreeUs = 0, ContactUs = 0, PeakUs = 0;

	void Add(const FProjectContactSample& Sample, double Microseconds)
	{
		++Poses;
		MissingArms += Sample.MissingArms;
		SkippedArms += Sample.SkippedArms;
		InitialOverlaps += Sample.InitialOverlaps;
		Unresolved += Sample.Unresolved;
		Sweeps += Sample.Sweeps;
		StanceSweeps += Sample.StanceSweeps;
		MaxStanceSweeps = FMath::Max(MaxStanceSweeps, Sample.StanceSweeps);
		VisitedBones += Sample.VisitedBones;
		MaxSweeps = FMath::Max(MaxSweeps, Sample.Sweeps);
		PeakUs = FMath::Max(PeakUs, Microseconds);
		if (Sample.bTurnShift || Sample.VisitedBones || Sample.Unresolved || Sample.InitialOverlaps)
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

	bool IsClear() const
	{
		return Poses > 0 && !MissingArms && !InitialOverlaps && !Unresolved
			&& MaxSweeps > 0 && MaxSweeps <= 16 && MaxStanceSweeps <= 33 && PeakUs > 0;
	}

	FString Describe(const TCHAR* Role) const
	{
		return FString::Printf(TEXT("VisualContact %s poses=%d free=%d avgFreeUs=%.3f contact=%d avgContactUs=%.3f peakUs=%.3f sweeps=%d maxSweeps=%d stanceSweeps=%d maxStanceSweeps=%d visitedBones=%d skippedArms=%d missingArms=%d initialOverlaps=%d unresolved=%d"),
			Role, Poses, FreePoses, FreeUs / FMath::Max(1, FreePoses), ContactPoses,
			ContactUs / FMath::Max(1, ContactPoses), PeakUs, Sweeps, MaxSweeps, StanceSweeps, MaxStanceSweeps, VisitedBones,
			SkippedArms, MissingArms, InitialOverlaps, Unresolved);
	}
};

struct FProjectContactProfile
{
	FProjectContactTotals World, Owner;
};
#endif
