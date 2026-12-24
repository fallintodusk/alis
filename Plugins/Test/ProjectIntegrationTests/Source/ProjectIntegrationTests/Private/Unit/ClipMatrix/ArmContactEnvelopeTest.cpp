// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Integration/ClipMatrix/ArmContactEnvelope.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectArmContactEnvelopeTest,
	"ProjectIntegrationTests.Unit.ClipMatrix.ContactEnvelope",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectArmContactEnvelopeTest::RunTest(const FString&)
{
	const FPlane Front(FVector::ZeroVector, FVector::ForwardVector);
	const FPlane Side(FVector::ZeroVector, FVector::RightVector);
	for (const double Scale : { .75, 1., 1.25 })
	{
		const ClipMatrixHelpers::FArmContactEnvelope Arm{
			FVector(32, 7, 24) * Scale, FVector(7, 7, 24) * Scale, FVector(7, 7, 0) * Scale };
		TestTrue(TEXT("Scaled tangency at both planes"), Arm.Clears(Front) && Arm.Clears(Side));
		TestTrue(TEXT("Expected radius at this scale"), FMath::IsNearlyEqual(Arm.Radius(), 7. * Scale));
		// Flex the arm to expose just one of the two joints to the side wall.
		auto Bent = Arm;
		Bent.Wrist = Bent.Elbow + FVector(0., 24., 0.) * Scale;
		const FPlane OneCm(FVector(0, Bent.Elbow.Y - 1., 0), FVector::RightVector);
		TestTrue(TEXT("Elbow center outside wall"), OneCm.PlaneDot(Bent.Elbow) > 0);
		TestFalse(TEXT("Elbow sphere intersects wall"), Bent.Clears(OneCm));
		Bent.Wrist = Bent.Elbow - FVector(0., 24., 0.) * Scale;
		const FPlane WristWall(Bent.Wrist - FVector::RightVector * (7. * Scale - .02), FVector::RightVector);
		TestFalse(TEXT("Wrist penetration beyond tolerance"), Bent.Clears(WristWall));
	}
	return true;
}
#endif
