// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "Misc/AutomationTest.h"
#include "Solvers/MotionSolverLibrary.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMotionSpringHitchTest,
	"Project.Motion.Kinematic.CriticalSpringHitch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMotionSpringHitchTest::RunTest(const FString& Parameters)
{
	float Angle = 0.0f;
	float Velocity = 0.0f;
	constexpr float Target = -45.0f;
	for (float Dt : {0.016f, 0.25f, 0.5f, 0.033f, 1.0f})
	{
		const float Next = UMotionSolverLibrary::SpringDamperFloat(Angle, Target, Velocity, Dt, 100.0f, 20.0f);
		TestTrue(TEXT("A critically damped hinge approaches its target monotonically"),
			Next >= Target - KINDA_SMALL_NUMBER && Next <= Angle + KINDA_SMALL_NUMBER);
		Angle = Next;
	}
	TestTrue(TEXT("The hitching hinge settles at its target"), FMath::IsNearlyEqual(Angle, Target, 0.1f));
	return true;
}
#endif
