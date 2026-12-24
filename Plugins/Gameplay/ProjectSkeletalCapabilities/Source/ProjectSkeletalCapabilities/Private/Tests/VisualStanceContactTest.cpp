// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "VisualStanceContact.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Character.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectVisualFloorContactTest,
	"Project.Gameplay.SkeletalCapabilities.VisualStanceContact.Floor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectVisualFloorContactTest::RunTest(const FString&)
{
	using ProjectVisualStance::IsFloorContact;
	auto* Movement = NewObject<UCharacterMovementComponent>();
	FHitResult Ground;
	Ground.bBlockingHit = true;
	Ground.Normal = Ground.ImpactNormal = FVector::UpVector;
	TestFalse(TEXT("Unknown support"), IsFloorContact(*Movement, Ground));
	Movement->CurrentFloor.SetFromSweep(Ground, 0.f, true);
	FHitResult Rail = Ground;
	Rail.ImpactPoint.X = 30.;
	TestTrue(TEXT("Coplanar floor"), IsFloorContact(*Movement, Rail));
	Rail.ImpactPoint.Z = 60.;
	TestTrue(TEXT("Flat rail is walkable"), Movement->IsWalkable(Rail));
	TestFalse(TEXT("Flat rail is still an obstacle"), IsFloorContact(*Movement, Rail));
	Ground.Normal = Ground.ImpactNormal = FVector(-.5, 0., 1.).GetSafeNormal();
	Movement->CurrentFloor.SetFromSweep(Ground, 0.f, true);
	Ground.ImpactPoint = FVector(30., 0., 15.);
	TestTrue(TEXT("Same ramp at a different height"), IsFloorContact(*Movement, Ground));
	Ground.bStartPenetrating = true;
	TestFalse(TEXT("Preserve initial penetration"), IsFloorContact(*Movement, Ground));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectVisualStepContactTest,
	"Project.Gameplay.SkeletalCapabilities.VisualStanceContact.Step",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectVisualStepContactTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Step test world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Character = World->SpawnActor<ACharacter>();
	auto* Actor = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Character"), Character) || !TestNotNull(TEXT("Step"), Actor)) return false;
	auto& Movement = *Character->GetCharacterMovement();
	Movement.SetMovementMode(MOVE_Walking);
	FHitResult Floor;
	Floor.bBlockingHit = true;
	Floor.Normal = Floor.ImpactNormal = FVector::UpVector;
	Movement.CurrentFloor.SetFromSweep(Floor, 0.f, true);
	auto* Blocker = NewObject<UBoxComponent>(Actor);
	Blocker->SetCollisionProfileName(TEXT("BlockAll"));
	Blocker->RegisterComponent();
	const double Span = 15.;
	ProjectVisualStance::FContact Fit;
	Fit.Sweeps = 1;
	const auto& Query = FCollisionQueryParams::DefaultQueryParam;
	auto Support = [&](double Rise, double Depth, bool bInitial = false, double Width = 100., double Approach = 0.)
	{
		Blocker->SetBoxExtent(FVector(Depth * .5, Width * .5, Rise * .5));
		Blocker->SetWorldLocation(FVector(100. + Depth * .5, 0., Rise * .5));
		FHitResult Hit;
		// Keep the real Chaos instance and element IDs even for controlled normals.
		if (!TestTrue(TEXT("Swept surface exists"), Blocker->LineTraceComponent(Hit,
			FVector(90., 0., Rise * .5), FVector(100. + Depth * .5, 0., Rise * .5), Query))) return false;
		Hit.bBlockingHit = true;
		Hit.bStartPenetrating = bInitial;
		Hit.ImpactPoint = FVector(100., 0., Rise);
		Hit.TraceStart = Hit.ImpactPoint - FVector::ForwardVector.RotateAngleAxis(Approach, FVector::UpVector) * Span;
		Hit.ImpactNormal = bInitial ? FVector::UpVector : -FVector::ForwardVector;
		return ProjectVisualStance::IsStepSupport(Movement, Hit, Span, Query, Fit);
	};
	TestTrue(TEXT("Second tread"), Support(16., 30.));
	TestTrue(TEXT("Second blocker in the same sweep"), Support(32., 30.));
	TestTrue(TEXT("Overlapping leg at tread edge"), Support(16., 30., true));
	TestFalse(TEXT("Narrow rail in step range"), Support(16., Span * .5));
	const int32 BeforeRail = Fit.SupportQueries;
	TestFalse(TEXT("Rail along its length"), Support(16., 40., false, Span * .5));
	TestTrue(TEXT("Length passed before width failed"), Fit.SupportQueries - BeforeRail > 2);
	TestFalse(TEXT("Vertical initial normal along rail"), Support(16., 40., true, Span * .5));
	TestFalse(TEXT("Oblique initial overlap along rail"), Support(16., 40., true, Span * .75, 15.));
	auto* Rail = NewObject<UBoxComponent>(Actor);
	Rail->SetCollisionProfileName(TEXT("BlockAll"));
	Rail->SetBoxExtent(FVector(20., 2., 20.));
	Rail->SetWorldLocation(FVector(120., Span, 20.));
	Rail->RegisterComponent();
	TestTrue(TEXT("Narrow usable tread beside rail"), Support(16., 30., false, Span * 1.25));
	TestFalse(TEXT("High flat rail"), Support(Movement.MaxStepHeight + 1., 30.));
	Blocker->CanCharacterStepUpOn = ECB_No;
	TestFalse(TEXT("Step disallowed by component"), Support(16., 30.));
	Blocker->CanCharacterStepUpOn = ECB_Yes;
	// Two separated boxes on one component span all the probes together.
	auto* Pieces = NewObject<UInstancedStaticMeshComponent>(Actor);
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("Step fixture"), Cube)) return false;
	Pieces->SetStaticMesh(Cube);
	Pieces->SetCollisionProfileName(TEXT("BlockAll"));
	Pieces->AddInstance(FTransform(FQuat::Identity, FVector(202.,0.,8.), FVector(.04,.5,.16)));
	Pieces->AddInstance(FTransform(FQuat::Identity, FVector(213.,0.,8.), FVector(.14,.5,.16)));
	Pieces->RegisterComponent();
	FHitResult First, Second;
	if (!TestTrue(TEXT("First instance hit"), Pieces->LineTraceComponent(First, FVector(190.,0.,12.), FVector(203.,0.,12.), Query))
		|| !TestTrue(TEXT("Second instance hit"), Pieces->LineTraceComponent(Second, FVector(215.,0.,40.), FVector(215.,0.,0.), Query)))
		return false;
	TestTrue(TEXT("Distinct shapes on the same component"), First.GetComponent() == Pieces &&
		Second.GetComponent() == Pieces && First.Item != Second.Item);
	// Component geometry traces use overlap responses. Simulate the blocking sweep.
	First.bBlockingHit = true;
	Fit.SupportQueries = 0;
	TestFalse(TEXT("Detached support"), ProjectVisualStance::IsStepSupport(Movement, First, Span, Query, Fit));
	TestTrue(TEXT("Detached support reached"), Fit.SupportQueries >= 2);
	Fit.SupportQueries = ProjectVisualStance::MaxSupportQueries;
	TestFalse(TEXT("Unconfirmed tread remains blocking"), Support(16., 30.));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectVisualStanceAdjustmentTest,
	"Project.Gameplay.SkeletalCapabilities.VisualStanceContact.Adjustment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectVisualStanceAdjustmentTest::RunTest(const FString&)
{
	using ProjectVisualStance::PlanarAdjustment;
	FVector Shift;
	TestTrue(TEXT("A long segment can leave a blocked start"),
		PlanarAdjustment(FVector::ForwardVector, FVector(-8.,0.,0.), 4., Shift) && Shift.IsZero());
	const FVector Slope = FVector(2.,0.,1.).GetSafeNormal();
	TestTrue(TEXT("Recover the horizontal component on a bevel"),
		PlanarAdjustment(Slope, FVector(3.,0.,0.), 4., Shift) && Shift.Z == 0. && ((Shift | Slope) > 3. * Slope.X + 4.));
	TestTrue(TEXT("A shallow underside can request a disjoint horizontal move"),
		PlanarAdjustment(FVector(.01, 0., -1.).GetSafeNormal(), FVector::ZeroVector, 2., Shift)
		&& !ProjectVisualStance::FootprintsOverlap(Shift, 23.));
	TestFalse(TEXT("Vertical penetration cannot be solved horizontally"),
		PlanarAdjustment(FVector::UpVector, FVector::ZeroVector, 2., Shift));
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
	}
	return true;
}
#endif
