// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Integration/ClipMatrix/ContactSurface.h"

namespace ClipMatrixHelpers
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectContactSurfaceTest,
	"ProjectIntegrationTests.Unit.ClipMatrix.ContactSurface",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectContactSurfaceTest::RunTest(const FString&)
{
	const FTransform Frame(FRotator(0, 31, 0), FVector(18, 19, 20), FVector(.1, 3, 5));
	const FContactFace Face{ Frame, FVector(-1), FVector(1), 0 };
	double Gap = 0;
	TestTrue(TEXT("Joint clears face"), Face.Project(Frame.TransformPosition(FVector(-90, 0, 0)), Gap) && Gap > 7);
	TestTrue(TEXT("Tangent garment"), Face.Project(Frame.TransformPosition(FVector(-1, 0, 0)), Gap) && SurfaceClear(Gap));
	TestTrue(TEXT("Vertex penetrates despite joint clearance"),
		Face.Project(Frame.TransformPosition(FVector(-.5, 0, 0)), Gap) && !SurfaceClear(Gap));
	TestFalse(TEXT("Outside finite face"), Face.Project(Frame.TransformPosition(FVector(-.5, 1.2, 0)), Gap));
	return true;
}
}
#endif
