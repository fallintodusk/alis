// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "VisualArmContact.h"
#include "VisualStanceContact.h"
#include "VisualContactProfile.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectVisualArmContactTest,
	"Project.Gameplay.SkeletalCapabilities.VisualArmContact.Corner",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectVisualArmContactTest::RunTest(const FString&)
{
	using namespace ProjectVisualArmContact;
	constexpr float Radius = 7.f;
	for (double Scale : { .75, 1., 1.25 })
	{
		const FVector Chest = FVector(-5., 0., 0.) * Scale;
		auto CanShift = [&](FVector Shift)
		{
			return ProjectVisualStance::CanShift(Shift * Scale, Chest, FVector::ForwardVector, 23. * Scale);
		};
		TestTrue(TEXT("A stride may step back from a front wall"), CanShift(FVector(-25., -10., 0.)));
		TestFalse(TEXT("Rear rail cannot push the chest through the eye"), CanShift(FVector(18., 0., 0.)));
		TestFalse(TEXT("City17 rail cannot detach the pose"), CanShift(FVector(60., 23., 0.)));
		TestFalse(TEXT("Reject disjoint lateral footprints"), CanShift(FVector(0., 50., 0.)));
		const FVector Joint = FVector(25., 0., 0.) * Scale;
		const FVector End = Joint + FVector(0., 24., 0.) * Scale;
		TestTrue(TEXT("Joint proxy follows size"), FMath::IsNearlyEqual(
			double(JointRadius(FVector::ZeroVector, Joint, End)), Radius * Scale));
		TestEqual(TEXT("Flexion preserves radius"), JointRadius(FVector::ZeroVector, Joint, End),
			JointRadius(FVector::ZeroVector, Joint, FVector(49., 0., 0.) * Scale));

		// The wrist center clears X=0 even though the scaled sphere penetrates.
		const FVector Pivot = FVector(16., 0., 0.) * Scale;
		const FVector Mid = FVector(1., 0., -20.) * Scale;
		const FVector Tip = Mid + FVector(0., 0., -24.) * Scale;
		const float Proxy = JointRadius(Pivot, Mid, Tip);
		auto Wall = [&](const FVector& Point, FHitResult& Hit)
		{
			if (Point.X >= Proxy) return false;
			Hit.ImpactNormal = FVector::ForwardVector;
			Hit.ImpactPoint = FMath::Lerp(Pivot, Point, (Pivot.X - Proxy) / (Pivot.X - Point.X));
			Hit.ImpactPoint.X = 0.;
			return true;
		};
		FQuat Correction;
		TestTrue(TEXT("Center-only check misses scaled penetration"), Tip.X > 0 && Tip.X < Proxy);
		TestTrue(TEXT("Scaled contact corrected"), Resolve(Pivot, Mid, Tip, Proxy, Wall, Correction) == EResult::Corrected);
		for (const FVector& Point : { Mid, Tip })
		{
			const FVector Resolved = Pivot + Correction.RotateVector(Point - Pivot);
			TestTrue(TEXT("Scaled sphere clears plane"), Resolved.X >= Radius * Scale);
		}
	}
	const FVector Origin(23, 23, -12);
	const FVector Shoulder(18, 8, 0);
	const FVector Elbow(10, -10, -25);
	const FVector Wrist(-15, -20, -20);
	int32 Queries = 0;
	// Only the first blocking plane of a sweep is visible to the solver.
	auto Corner = [&](const FVector& End, FHitResult& Hit)
	{
		++Queries;
		double First = 1;
		for (const FVector& Normal : { FVector::ForwardVector, FVector::RightVector })
		{
			if ((Normal | End) >= Radius) continue;
			const double Time = ((Origin | Normal) - Radius) / ((Origin - End) | Normal);
			if (Time >= First) continue;
			First = Time;
			Hit.ImpactNormal = Normal;
			Hit.ImpactPoint = FMath::Lerp(Origin, End, Time) - Normal * Radius;
		}
		return First < 1;
	};

	FQuat Turn;
	TestTrue(TEXT("Both planes resolved"), Resolve(Shoulder, Elbow, Wrist, Radius, Corner, Turn) == EResult::Corrected);
	TestTrue(TEXT("Both joints rechecked within budget"), Queries >= 4 && Queries <= 8);
	const FVector E = Shoulder + Turn.RotateVector(Elbow - Shoulder);
	const FVector W = Shoulder + Turn.RotateVector(Wrist - Shoulder);
	TestTrue(TEXT("Elbow clearance"), E.X >= Radius && E.Y >= Radius);
	TestTrue(TEXT("Wrist clearance"), W.X >= Radius && W.Y >= Radius);
	TestTrue(TEXT("Upper arm length"), FMath::IsNearlyEqual((E - Shoulder).Size(), (Elbow - Shoulder).Size()));
	TestTrue(TEXT("Forearm length"), FMath::IsNearlyEqual((W - E).Size(), (Wrist - Elbow).Size()));
	Queries = 0;
	TestTrue(TEXT("Free pose preserved"), Resolve(Shoulder, E, W, Radius, Corner, Turn) == EResult::Clear
		&& Turn.Equals(FQuat::Identity) && Queries == 2);

	auto Overlap = [](const FVector&, FHitResult& Hit) { Hit.bStartPenetrating = true; return true; };
	TestTrue(TEXT("Initial overlap is explicit"), Resolve(Shoulder, Elbow, Wrist, Radius, Overlap, Turn)
		== EResult::InitialOverlap && Turn.Equals(FQuat::Identity));
	Queries = 0;
	auto Trapped = [&](const FVector&, FHitResult& Hit)
	{
		++Queries;
		Hit.ImpactNormal = FVector::ForwardVector;
		Hit.ImpactPoint = FVector::ZeroVector;
		return true;
	};
	TestTrue(TEXT("Never publish an unchecked turn"), Resolve(Shoulder, Elbow, Wrist, Radius, Trapped, Turn)
		== EResult::Unresolved && Turn.Equals(FQuat::Identity) && Queries <= 8);

	FProjectContactTotals Stats;
	TestFalse(TEXT("No evaluations"), Stats.IsClear());
	FProjectContactSample Sample;
	Sample.MissingArms = 0;
	Sample.Sweeps = 4;
	Stats.Add(Sample, 3.);
	Sample.Sweeps = 8;
	Sample.VisitedBones = 120;
	Stats.Add(Sample, 11.);
	TestTrue(TEXT("Whole poses by outcome"), Stats.IsClear() && Stats.Poses == 2 && Stats.FreePoses == 1
		&& Stats.ContactPoses == 1 && Stats.Sweeps == 12 && Stats.MaxSweeps == 8
		&& Stats.FreeUs == 3. && Stats.ContactUs == 11. && Stats.PeakUs == 11.);
	for (int32* Counter : { &Sample.InitialOverlaps, &Sample.Unresolved, &Sample.MissingArms })
	{
		auto Failed = Stats;
		*Counter = 1;
		Failed.Add(Sample, 5.);
		*Counter = 0;
		Failed.Add(Sample, 6.);
		TestFalse(TEXT("Later success cannot hide invalid contact"), Failed.IsClear());
	}
	return true;
}
#endif
