// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "VisualArmContact.h"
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
		auto Wall = [&](const FProjectContactSegment& Segment, FHitResult& Hit)
		{
			const FVector Point = Segment.A.X < Segment.B.X ? Segment.A : Segment.B;
			if (Point.X >= Proxy) return false;
			Hit.ImpactNormal = FVector::ForwardVector;
			Hit.ImpactPoint = FMath::Lerp(Pivot, Point, (Pivot.X - Proxy) / (Pivot.X - Point.X));
			Hit.ImpactPoint.X = 0.;
			return true;
		};
		FQuat Correction;
		TestTrue(TEXT("Center-only check misses scaled penetration"), Tip.X > 0 && Tip.X < Proxy);
		TestTrue(TEXT("Scaled contact corrected"), Resolve(Pivot, Mid, Tip, Tip, Proxy, Wall, Correction) == EResult::Corrected);
		const FVector SafeWrist = FVector(12., 0., -44.) * Scale;
		const FVector SafeElbow = FVector(14., 0., -22.) * Scale;
		const FVector Finger = SafeWrist - FVector(15., 0., 0.) * Scale;
		const FProjectContactSegment Palm{SafeWrist, Finger, Proxy};
		TestTrue(TEXT("Capsule follows the hand axis"), Palm.Rotation().GetAxisZ().Equals((Finger - SafeWrist).GetSafeNormal()));
		TestTrue(TEXT("Capsule includes the finger"), FMath::IsNearlyEqual(double(Palm.Shape().GetCapsuleHalfHeight()),
			FVector::Distance(SafeWrist, Finger) * .5 + Proxy, .001));
		FQuat HandTurn;
		TestTrue(TEXT("Clear wrist with penetrating finger"), Resolve(Pivot, SafeElbow, SafeWrist, Finger, Proxy,
			Wall, HandTurn) == EResult::Corrected && (Pivot + HandTurn.RotateVector(Finger - Pivot)).X >= Proxy);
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
	auto Corner = [&](const FProjectContactSegment& Segment, FHitResult& Hit)
	{
		const auto& End = Segment.A;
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
	TestTrue(TEXT("Both planes resolved"), Resolve(Shoulder, Elbow, Wrist, Wrist, Radius, Corner, Turn) == EResult::Corrected);
	TestTrue(TEXT("Both joints rechecked within budget"), Queries >= 4 && Queries <= 8);
	const FVector E = Shoulder + Turn.RotateVector(Elbow - Shoulder);
	const FVector W = Shoulder + Turn.RotateVector(Wrist - Shoulder);
	TestTrue(TEXT("Elbow clearance"), E.X >= Radius && E.Y >= Radius);
	TestTrue(TEXT("Wrist clearance"), W.X >= Radius && W.Y >= Radius);
	TestTrue(TEXT("Upper arm length"), FMath::IsNearlyEqual((E - Shoulder).Size(), (Elbow - Shoulder).Size()));
	TestTrue(TEXT("Forearm length"), FMath::IsNearlyEqual((W - E).Size(), (Wrist - Elbow).Size()));
	Queries = 0;
	TestTrue(TEXT("Free pose preserved"), Resolve(Shoulder, E, W, W, Radius, Corner, Turn) == EResult::Clear
		&& Turn.Equals(FQuat::Identity) && Queries == 2);

	auto Overlap = [](const FProjectContactSegment&, FHitResult& Hit) { Hit.bStartPenetrating = true; return true; };
	TestTrue(TEXT("Initial overlap is explicit"), Resolve(Shoulder, Elbow, Wrist, Wrist, Radius, Overlap, Turn)
		== EResult::InitialOverlap && Turn.Equals(FQuat::Identity));
	Queries = 0;
	auto Trapped = [&](const FProjectContactSegment&, FHitResult& Hit)
	{
		++Queries;
		Hit.ImpactNormal = FVector::ForwardVector;
		Hit.ImpactPoint = FVector::ZeroVector;
		return true;
	};
	TestTrue(TEXT("Never publish an unchecked turn"), Resolve(Shoulder, Elbow, Wrist, Wrist, Radius, Trapped, Turn)
		== EResult::Unresolved && Turn.Equals(FQuat::Identity) && Queries <= 8);
	return true;
}
#endif
