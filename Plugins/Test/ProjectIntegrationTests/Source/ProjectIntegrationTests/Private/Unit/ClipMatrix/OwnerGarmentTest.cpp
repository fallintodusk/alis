// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Integration/ClipMatrix/ClipMatrixImage.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectOwnerGarmentTest,
	"ProjectIntegrationTests.Unit.ClipMatrix.OwnerGarment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectOwnerGarmentTest::RunTest(const FString&)
{
	// Sampled from the moving turn on the clean floor.
	auto Cloth = [](FColor Pixel)
	{
		return ClipMatrixHelpers::IsOwnerGarment(FLinearColor::FromSRGBColor(Pixel));
	};
	TestTrue(TEXT("Lit shirt"), Cloth(FColor(65, 61, 57)));
	TestTrue(TEXT("Shaded jeans"), Cloth(FColor(34, 33, 37)));
	TestFalse(TEXT("Head shadow"), Cloth(FColor(60, 66, 86)));
	TestFalse(TEXT("Lit floor"), Cloth(FColor(194, 187, 183)));
	TestFalse(TEXT("Hand"), Cloth(FColor(241, 184, 128)));
	return true;
}
#endif
