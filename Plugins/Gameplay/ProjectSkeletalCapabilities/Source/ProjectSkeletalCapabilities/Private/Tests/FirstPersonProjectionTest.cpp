// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "FirstPersonLens.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectFirstPersonProjectionTest,
	"Project.Gameplay.SkeletalCapabilities.LocalBody.Projection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectFirstPersonProjectionTest::RunTest(const FString&)
{
	FMinimalViewInfo Lens;
	Lens.FOV = 90;
	Lens.AspectRatio = 16.f / 9.f;
	Lens.bConstrainAspectRatio = false;
	Lens.PerspectiveNearClipPlane = 5;
	const auto Desktop = ProjectFirstPerson::Measure(Lens, {1920,1080}, AspectRatio_MaintainYFOV);
	const auto Wide = ProjectFirstPerson::Measure(Lens, {3840,1080}, AspectRatio_MaintainYFOV);
	TestEqual(TEXT("Desktop guard"), Desktop.NearRadius, 9.f);
	TestTrue(TEXT("Wide near corners fit"), Wide.NearRadius >= FVector(5, 10, 2.8125).Size());
	TestEqual(TEXT("Maintain Y keeps vertical angle"), Wide.VerticalHalfFov, Desktop.VerticalHalfFov);
	const auto FixedX = ProjectFirstPerson::Measure(Lens, {3840,1080}, AspectRatio_MaintainXFOV);
	TestTrue(TEXT("Maintain X changes vertical angle"), FixedX.VerticalHalfFov < Wide.VerticalHalfFov);
	Lens.PerspectiveNearClipPlane = 10;
	TestTrue(TEXT("Near distance changes the guard"), ProjectFirstPerson::Measure(Lens, {1920,1080}, AspectRatio_MaintainYFOV).NearRadius > Desktop.NearRadius);
	return true;
}
#endif
