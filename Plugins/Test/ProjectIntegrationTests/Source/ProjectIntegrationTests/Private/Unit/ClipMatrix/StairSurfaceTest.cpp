// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Integration/ClipMatrix/StairSurface.h"

namespace ClipMatrixHelpers
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectStairSurfaceTest, "ProjectIntegrationTests.Unit.ClipMatrix.StairSurface",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectStairSurfaceTest::RunTest(const FString&)
{
	const FTransform Basis(FRotator(0, 40, 0), FVector(30, 20, 10));
	const TArray<FTread> Stairs{{Basis, FVector(-30,-20,0), FVector(0,20,32)},
		{Basis, FVector(0,-20,0), FVector(30,20,16)}};
	FSole Shoe;
	Shoe.Add(Basis.TransformPosition(FVector(-2,25,10)), 0, Stairs);
	TestEqual(TEXT("Beyond lateral edge"), Shoe.Vertex, INDEX_NONE);
	Shoe.Add(Basis.TransformPosition(FVector(1,0,16)), 1, Stairs);
	TestTrue(TEXT("Lower step contact"), Shoe.Tread == 1 && Shoe.Near());
	Shoe.Add(Basis.TransformPosition(FVector(-1,0,29)), 2, Stairs);
	TestTrue(TEXT("Higher tread crosses shoe"), Shoe.Tread == 0 && FMath::IsNearlyEqual(Shoe.Gap, -3.));
	auto ThroughRiser = [&](double Z, double Y)
	{
		return Stairs[0].CrossesSide(Basis.TransformPosition(FVector(-1,Y,Z+4)),
			Basis.TransformPosition(FVector(1,Y-1,Z)), Basis.TransformPosition(FVector(1,Y+1,Z)));
	};
	TestTrue(TEXT("Triangle cuts edge with all vertices clear"), ThroughRiser(29., 0.));
	TestFalse(TEXT("Tangent to top edge"), ThroughRiser(30., 0.));
	TestFalse(TEXT("Beyond the finite riser"), ThroughRiser(29., 25.));
	FSole Feet[4];
	TArray<FVector> P{Basis.TransformPosition(FVector(-10,0,32)), Basis.TransformPosition(FVector(10,0,16))};
	Feet[0].Add(P[0], 0, Stairs);
	Feet[2].Add(P[1], 1, Stairs);
	FPlantSignal Signal[2] = {{0., 1., P[0]}, {0., 1., P[1]}};
	// The stop clip has two low-speed windows separated by a recovery step.
	TestFalse(TEXT("Stationary capsule still playing the stop"), FPlantSignal::CanStartHold(false, Signal));
	Signal[1].Speed = Signal[1].Threshold;
	TestFalse(TEXT("Recovery at the release threshold"), FPlantSignal::CanStartHold(true, Signal));
	Signal[1].Speed = -1.;
	TestFalse(TEXT("Missing right contact curve"), FPlantSignal::CanStartHold(true, Signal));
	Signal[1].Speed = 0.;
	TestTrue(TEXT("Settled idle"), FPlantSignal::CanStartHold(true, Signal));
	auto Observe = [&](FSplitTurn& TestTurn, uint64 Frame, bool bCrossing = false)
	{
		const bool bTurn = Frame > 5;
		TestTurn.Observe(Frame, .25, 0., bTurn ? FRotator::NormalizeAxis(160. + 18. * (Frame - 5)) : 160.,
			0, bCrossing, bTurn, Feet, Signal);
	};
	FSplitTurn Stable, Broken, Crossing, Slip, Missing, Toe, Short, Lift, Unknown, Floating, Pivot, Unobserved, Lost;
	for (uint64 Frame = 1; Frame <= 10; ++Frame)
	{
		Observe(Stable, Frame);
		Observe(Crossing, Frame, Frame == 7);
		if (Frame == 1 || Frame > 5) Observe(Short, Frame);
		if (Frame != 3) Observe(Missing, Frame);
		if (Frame == 3) Feet[2].Tread = 0;
		Observe(Broken, Frame);
		Feet[2].Tread = 1;
		Feet[1].Gap = Frame == 7 ? -.5 : .5;
		Observe(Toe, Frame);
		Feet[1] = {};
		Signal[0].Ball.Y += (Frame - 1.) * .5;
		Observe(Slip, Frame);
		Signal[0].Ball = P[0];
		Signal[0].Speed = Frame > 5 ? 10. : 0.;
		Observe(Unobserved, Frame);
		Signal[0].Speed = Frame == 7 ? -1. : 0.;
		Observe(Unknown, Frame);
		Signal[0].Speed = 0.;
		Feet[0].Gap = Frame == 3 ? 15. : 0.;
		Observe(Floating, Frame);
		Feet[0].Gap = Frame >= 9 ? 15. : 0.;
		Observe(Lost, Frame);
		Feet[0].Gap = Frame == 7 ? 15. : 0.;
		Feet[1] = Feet[0];
		Feet[1].Gap = 0.;
		Observe(Pivot, Frame);
		Feet[1] = {};
		Signal[0].Speed = Frame == 7 ? 10. : 0.;
		if (Frame >= 7) Signal[0].Ball.X += 10.;
		Observe(Lift, Frame);
		Signal[0] = {0., 1., P[0]};
		Feet[0].Gap = 0.;
	}
	TestTrue(TEXT("Stationary split and turn"), Stable.Sustained());
	TestTrue(TEXT("Lift and replant reset only that foot"), Lift.Sustained());
	TestTrue(TEXT("Heel can pivot on the ball"), Pivot.Sustained());
	TestFalse(TEXT("No observed turn contact"), Unobserved.Sustained());
	TestFalse(TEXT("Unknown curve is not a release"), Unknown.Sustained());
	TestFalse(TEXT("Missing stationary support"), Floating.Sustained());
	TestFalse(TEXT("Lost support at the end of the turn"), Lost.Sustained());
	TestFalse(TEXT("Transient contact"), Short.Sustained());
	TestFalse(TEXT("Same tread during hold"), Broken.Sustained());
	TestFalse(TEXT("Triangle crossing while turning"), Crossing.Sustained());
	TestFalse(TEXT("Toe penetration"), Toe.Sustained());
	TestFalse(TEXT("Cumulative ball slip"), Slip.Sustained());
	TestEqual(TEXT("Missing frame"), Missing.FirstFailure, uint64(4));
	return true;
}
}
#endif
