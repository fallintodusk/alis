// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Integration/ClipMatrix/ClipMatrixSampler.h"
#include "LocalBody/ILocalBodyCorrection.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FClipMatrixAcceptanceTest,
	"ProjectIntegrationTests.Unit.ClipMatrix.AngleClamp",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FClipMatrixAcceptanceTest::RunTest(const FString&)
{
	using namespace ClipMatrixHelpers;
	// BodyPresentation crouch controls 6 and 7, measured at -79 degrees, 16:9.
	auto Gap = [](double X, double Z) { return -(Z + .5625 * X) / FMath::Sqrt(1. + .5625 * .5625); };
	FFrameSample S;
	S.Mode = int32(ELocalBodyUpperChainMode::AngleClamp);
	S.PhaseIndex = 0;
	S.bValidPose = S.bDownlook = true;
	S.bGrounded = true;
	S.CameraPitchDeg = S.RequestedPitchDeg = -79;
	S.SourceNeckChainDist = S.CorrectedNeckChainDist = 11.6998f;
	S.CorrectedNeckChainErrorDist = 0;
	S.UpperAttachmentErrorCm = 0;
	S.BodyClearanceCm = 36.936;
	S.OpeningBottomGapCm = FMath::Min(Gap(10.28, -23.35), Gap(1.43, -18.38));
	S.bNeckGapExceeded = true;
	auto Summary = [](const TArray<FFrameSample>& Rows) { return BuildPhaseSummary(Rows, 0, ClipMatrixHelpers::GPhases, ClipMatrixHelpers::GNumPhases); };
	TestFalse(TEXT("Exterior survives historical target mismatch"), Summary({S, S, S}).bFailed);
	S.bNeckGapExceeded = false;
	auto Bad = S;
	Bad.OpeningBottomGapCm = FMath::Min(Gap(11.87, -12.07), Gap(11.83, -2.03));
	TestTrue(TEXT("A single exposed opening fails"), Summary({S, Bad, S}).bFailed);
	Bad = S;
	Bad.BodyClearanceCm = 11.34;
	TestTrue(TEXT("Leading shoulder"), Summary({Bad}).bFailed);
	Bad = S;
	Bad.UpperAttachmentErrorCm = 2.;
	TestTrue(TEXT("Same length, changed attachment direction"), Summary({Bad}).bFailed);
	Bad = S;
	Bad.CorrectedNeckChainDist += 5;
	Bad.CorrectedNeckChainErrorDist = 5;
	TestTrue(TEXT("Stretched chain"), Summary({Bad}).bFailed);
	Bad = S;
	Bad.Mode = int32(ELocalBodyUpperChainMode::ChainIK);
	Bad.bNeckGapExceeded = true;
	TestTrue(TEXT("Pin strategy retains prior tests"), Summary({Bad, Bad, Bad}).bFailed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FClipMatrixMotionTest,
	"ProjectIntegrationTests.Unit.ClipMatrix.Motion",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FClipMatrixMotionTest::RunTest(const FString&)
{
	using namespace ClipMatrixHelpers;
	auto Sample = [](int32 Phase, FVector Velocity, bool bAir = false, double Yaw = 0.)
	{
		FFrameSample S;
		S.PhaseIndex = Phase;
		S.FrameNumber = Phase + 1;
		S.CameraPitchDeg = S.RequestedPitchDeg = -79;
		S.ControlRotation.Yaw = Yaw;
		S.Velocity = Velocity;
		S.Speed = Velocity.Size();
		S.bIsFalling = bAir;
		S.bGrounded = !bAir;
		return S;
	};
	auto Reached = [](const TArray<FFrameSample>& Rows)
	{
		return BuildPhaseSummary(Rows, Rows.Last().PhaseIndex, ClipMatrixHelpers::GPhases,
			ClipMatrixHelpers::GNumPhases).bReachedMotion;
	};
	const auto Rise = Sample(6, FVector(300, 0, 300), true);
	const auto Fall = Sample(7, FVector(300, 0, -300), true);
	const auto Land = Sample(8, FVector::ZeroVector);
	TestFalse(TEXT("Vertical jump cannot prove running"), Reached({Sample(6, FVector(0, 0, 300), true)}));
	TestFalse(TEXT("Vertical fall cannot prove forward motion"), Reached({Rise, Sample(7, FVector(0, 0, -300), true)}));
	TestFalse(TEXT("Vertical speed cannot prove sprinting"), Reached({Sample(1, FVector(0, 0, 700), true)}));
	TestTrue(TEXT("Left is negative Y at zero yaw"), Reached({Sample(12, FVector(0, -300, 0))}));
	TestFalse(TEXT("Left cannot prove right"), Reached({Sample(13, FVector(0, -300, 0))}));
	TestFalse(TEXT("Negative Y is right at half turn"), Reached({Sample(12, FVector(0, -300, 0), false, 180.)}));
	TestTrue(TEXT("Strafe uses input yaw"), Reached({Sample(13, FVector(0, -300, 0), false, 180.)}));
	TestFalse(TEXT("Ground sprint must be grounded"), Reached({Sample(1, FVector(700, 0, 10), true)}));
	TestFalse(TEXT("Descending cannot prove ascent"), Reached({Sample(6, FVector(300, 0, -300), true)}));
	TestFalse(TEXT("Ascending cannot prove descent"), Reached({Rise, Sample(7, FVector(300, 0, 300), true)}));
	TestFalse(TEXT("Stationary pose cannot prove landing"), Reached({Land}));
	TestFalse(TEXT("Landing requires ascent"), Reached({Fall, Land}));
	TestFalse(TEXT("Landing requires descent"), Reached({Rise, Land}));
	TestTrue(TEXT("Forward takeoff"), Reached({Rise}));
	TestTrue(TEXT("Forward descent"), Reached({Rise, Fall}));
	TestTrue(TEXT("Full landing"), Reached({Rise, Fall, Land}));
	const auto Touchdown = Sample(7, FVector(500, 0, 0));
	TestTrue(TEXT("Touchdown can precede the timed Land phase"), Reached({Rise, Fall, Touchdown, Land}));
	TestFalse(TEXT("Separate flights cannot prove a single jump"), Reached({Rise, Touchdown, Fall, Land}));
	TestFalse(TEXT("A second fall invalidates sustained landing"), Reached({Rise, Fall, Touchdown, Fall, Land}));
	TestFalse(TEXT("A sprint requires positive forward velocity"), Reached({Sample(1, FVector(-700, 0, 0))}));
	TestTrue(TEXT("Sprinting along control yaw"), Reached({Sample(1, FVector(0, 700, 0), false, 90.)}));
	return true;
}
#endif
