// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "StanceViewFit.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectStanceFitTest,
	"Project.Gameplay.Character.View.StanceFit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectStanceFitTest::RunTest(const FString&)
{
	const FVector Reference(23, 0, 73);
	auto Fit = [&](float Height, float Radius, float Near)
	{
		return ProjectFirstPerson::FitStandingReference(Reference, 88, 23, Height, Radius, Near);
	};
	TestTrue(TEXT("Standing calibration"), Fit(88, 23, 9).Equals(FVector(11, 0, 73)));
	TestTrue(TEXT("Crouch calibration"), Fit(60, 23, 9).Equals(FVector(11, 0, 45)));
	TestTrue(TEXT("Same height with wider lens reduces reach"), Fit(88, 23, 12).X < Fit(88, 23, 9).X);
	// The horizontal fit changes halfway through each stance, independently of vertical travel.
	for (int32 FPS : { 30, 60, 120 })
	{
		const int32 Steps = FPS / 5;
		for (bool bDescending : { true, false })
		{
			const float HalfHeight = bDescending ? 60.f : 88.f;
			const float Start = bDescending ? 161.f : 105.f;
			const float End = bDescending ? 105.f : 161.f;
			float Eye = Start;
			float Previous = Start;
			float Speed = 0.f;
			for (int32 Step = 1; Step <= Steps; ++Step)
			{
				const bool bWide = Step > Steps / 2;
				const FVector Offset = Fit(HalfHeight, 23, bWide ? 11 : 9);
				const float Target = HalfHeight + float(Offset.Z);
				Eye = ProjectFirstPerson::AdvanceHeight(Eye, Previous, Target, 1.f / FPS, Speed);
				Previous = Target;
				TestEqual(TEXT("Lens refits reach"), Offset.X, bWide ? 8. : 11.);
				TestTrue(TEXT("Stance follows uninterrupted trajectory"),
					FMath::IsNearlyEqual(Eye, FMath::Lerp(Start, End, float(Step) / Steps), .001f));
			}
		}
	}
	for (float Scale : { .75f, 1.f, 1.25f })
	{
		const float Radius = 23 * Scale;
		for (float Height : { 60.f, 88.f, 105.f })
		{
			const FVector Eye = Fit(Height, Radius, 9);
			const FVector Top(0., 0., Height - Radius);
			TestTrue(TEXT("Crown inset follows proportions"), FMath::IsNearlyEqual(Height - Eye.Z, 15. * Scale));
			TestTrue(TEXT("Near sphere fits rounded cap"), FVector::Dist(Eye, Top) + 9. <= Radius);
		}
	}
	return true;
}
#endif
