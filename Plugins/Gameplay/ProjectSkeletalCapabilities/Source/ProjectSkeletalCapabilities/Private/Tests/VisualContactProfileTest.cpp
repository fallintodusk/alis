// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "VisualContactProfile.h"
#include "Misc/AutomationTest.h"
#include "VisualBodyContactCapability.h"
#include "ProjectVisualBodyMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectVisualContactProfileTest,
	"Project.Gameplay.SkeletalCapabilities.VisualContactProfile.Outcomes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectVisualContactProfileTest::RunTest(const FString&)
{
	FProjectContactTotals Stats;
	TestFalse(TEXT("No evaluations"), Stats.HasResolvedPoses());
	TestFalse(TEXT("No profile"), Stats.IsClear());
	FProjectContactSample Sample;
	Sample.MissingArms = 0;
	Sample.Sweeps = 4;
	Sample.StanceOverlaps = 1;
	Stats.Add(Sample, 3.);
	Sample.Sweeps = 8;
	Sample.StancePenetrations = 2;
	Sample.SupportQueries = 3;
	Sample.VisitedBones = 120;
	Stats.Add(Sample, 11.);
	TestTrue(TEXT("Whole poses by outcome"), Stats.IsClear() && Stats.Poses == 2 && Stats.FreePoses == 1
		&& Stats.ContactPoses == 1 && Stats.Sweeps == 12 && Stats.MaxSweeps == 8
		&& Stats.StanceOverlaps == 2 && Stats.StancePenetrations == 2 && Stats.SupportQueries == 3
		&& Stats.FreeUs == 3. && Stats.ContactUs == 11. && Stats.PeakUs == 11.);
	for (int32* Counter : { &Sample.InitialOverlaps, &Sample.Unresolved, &Sample.MissingArms })
	{
		auto Failed = Stats;
		*Counter = 1;
		Failed.Add(Sample, 5.);
		*Counter = 0;
		Failed.Add(Sample, 6.);
		TestTrue(TEXT("Later success cannot hide invalid contact"), !Failed.IsClear() && !Failed.HasResolvedPoses());
	}

	FProjectContactTotals Copy;
	FProjectContactSample Skipped;
	Skipped.MissingArms = 0;
	Skipped.SkippedArms = 2;
	Copy.Add(Skipped, 1.);
	TestTrue(TEXT("Unchanged owner copy is resolved"), Copy.HasResolvedPoses());
	TestFalse(TEXT("One copy cannot cover two samples"), Copy.HasResolvedPoses(2));
	TestFalse(TEXT("Empty sample window"), Copy.HasResolvedPoses(0));
	TestFalse(TEXT("Skipped sweeps cannot prove wall clearance"), Copy.IsClear());
	Stats.MaxSweeps = 16;
	Stats.MaxStanceSweeps = 33;
	TestTrue(TEXT("Inclusive query budgets"), Stats.IsClear());
	Stats.MaxSweeps = 17;
	TestFalse(TEXT("Excessive arm queries"), Stats.IsClear());
	Stats.MaxSweeps = 16;
	Stats.MaxStanceSweeps = 34;
	TestFalse(TEXT("Excessive stance queries"), Stats.IsClear());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectVisualBlockerFilterTest,
	"Project.Gameplay.SkeletalCapabilities.VisualBodyContact.BlockerFilter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectVisualBlockerFilterTest::RunTest(const FString&)
{
	auto* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Pawn = World->SpawnActor<ACharacter>();
	auto* Actor = World->SpawnActor<AActor>();
	auto* Asset = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/MotionMatching/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin"));
	if (!TestNotNull(TEXT("Character"), Pawn) || !TestNotNull(TEXT("Blocker"), Actor)
		|| !TestNotNull(TEXT("Rig"), Asset)) return false;
	auto* Wall = NewObject<UBoxComponent>(Actor);
	Wall->SetCollisionProfileName(TEXT("BlockAll"));
	Wall->SetBoxExtent(FVector(5., 100., 100.));
	Wall->SetWorldLocation(FVector(60., 0., 0.));
	Wall->RegisterComponent();
	auto* Capability = NewObject<UVisualBodyContactCapability>(Pawn);
	auto* Mesh = Pawn->GetMesh();
	Mesh->SetSkeletalMesh(Asset);
	TArray<FTransform> Input;
	Input.Init(FTransform::Identity, Asset->GetRefSkeleton().GetNum());
	auto Place = [&](FName Bone, FVector Position)
	{
		const int32 Id = Mesh->GetBoneIndex(Bone);
		if (!Input.IsValidIndex(Id) || !Mesh->RequiredBones.Contains(Id)) return false;
		Input[Id].SetLocation(Mesh->GetComponentTransform().InverseTransformPosition(Position));
		return true;
	};
	if (!TestTrue(TEXT("Reach beyond capsule with a hand and a foot"),
		Place(TEXT("upperarm_l"), {0., 10., 20.}) && Place(TEXT("lowerarm_l"), {30., 10., 10.}) &&
		Place(TEXT("hand_l"), {60., 10., 0.}) && Place(TEXT("middle_03_l"), {65., 10., 0.}) &&
		Place(TEXT("foot_l"), {50., 0., -40.}) && Place(TEXT("ball_l"), {60., 0., -40.}))) return false;
	const int32 Hand = Mesh->GetBoneIndex(TEXT("hand_l"));
	const int32 Foot = Mesh->GetBoneIndex(TEXT("foot_l"));
	auto Check = [&](const TCHAR* Label, bool bBlocks)
	{
		auto Pose = Input;
		Capability->AdjustWorldPose(*Mesh, Pose);
		const FVector Shift = Pose[Foot].GetLocation() - Input[Foot].GetLocation();
		const FVector Reach = Pose[Hand].GetLocation() - Input[Hand].GetLocation() - Shift;
		TestEqual(FString(Label) + TEXT(" stance"), !Shift.IsNearlyZero(), bBlocks);
		TestEqual(FString(Label) + TEXT(" arm"), !Reach.IsNearlyZero(), bBlocks);
	};
	auto* Capsule = Pawn->GetCapsuleComponent();
	Check(TEXT("Blocking wall"), true);
	Capsule->IgnoreComponentWhenMoving(Wall, true);
	Check(TEXT("Ignored component"), false);
	Capsule->IgnoreComponentWhenMoving(Wall, false);
	Capsule->IgnoreActorWhenMoving(Actor, true);
	Check(TEXT("Ignored actor"), false);
	Capsule->IgnoreActorWhenMoving(Actor, false);
	Check(TEXT("Restored blocker"), true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectVisualShoeTest,
	"Project.Gameplay.SkeletalCapabilities.VisualBodyContact.Shoe",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectVisualShoeTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Pawn = World->SpawnActor<ACharacter>();
	auto* Asset = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/MotionMatching/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin"));
	if (!TestNotNull(TEXT("Pawn"), Pawn) || !TestNotNull(TEXT("Rig"), Asset)) return false;
	auto* Mesh = Pawn->GetMesh();
	Mesh->SetSkeletalMesh(Asset);
	auto* Contact = NewObject<UVisualBodyContactCapability>(Pawn);
	auto& Movement = *Pawn->GetCharacterMovement();
	Movement.SetMovementMode(MOVE_Walking);
	FHitResult Floor;
	Floor.bBlockingHit = true;
	Floor.Normal = Floor.ImpactNormal = FVector::UpVector;
	Movement.CurrentFloor.SetFromSweep(Floor, 0.f, true);
	TArray<FTransform> Pose;
	const auto& Bones = Asset->GetRefSkeleton();
	for (int32 Id = 0; Id < Bones.GetNum(); ++Id) Pose.Add(Bones.GetBoneAbsoluteTransform(Id));
	const auto Input = Pose;
	Contact->FitShoes(*Mesh, Pose);
	if (!TestTrue(TEXT("Skin supplies both shoe shapes"), Contact->bHaveShoes)) return false;
	const auto& Leg = Contact->Shoes[0];
	const int32 Foot = Leg.Ankle, Toe = Leg.Toe;
	TestTrue(TEXT("Open air preserves animation"), Pose[Foot].Equals(Input[Foot]));
	auto* Step = NewObject<UBoxComponent>(World->SpawnActor<AActor>());
	Step->SetCollisionProfileName(TEXT("BlockAll"));
	const auto& Box = Leg.Part[1];
	const FTransform Frame = Pose[Toe] * Mesh->GetComponentTransform();
	const FVector Axis = (Frame.GetRotation() * Box.Orientation).GetAxisX();
	const FVector Edge = Frame.TransformPosition(Box.Center) + Axis * Box.Extent.X;
	Step->SetBoxExtent(FVector(Box.Extent.X, Box.Extent.Y, Box.Extent.Z));
	Step->SetWorldLocationAndRotation(Edge, Axis.Rotation());
	Step->RegisterComponent();
	Step->CanCharacterStepUpOn = ECB_No;
	Contact->FitShoes(*Mesh, Pose);
	TestTrue(TEXT("Non-step blockers stay with stance"), Pose[Foot].Equals(Input[Foot]));
	Step->CanCharacterStepUpOn = ECB_Yes;
	Contact->FitShoes(*Mesh, Pose);
	TestTrue(TEXT("Toe overlap lifts the shoe"), Pose[Toe].GetLocation().Z > Input[Toe].GetLocation().Z);
	TestTrue(TEXT("Heel and toe stay together"), Pose[Toe].GetRelativeTransform(Pose[Foot]).Equals(
		Input[Toe].GetRelativeTransform(Input[Foot]), .001));
	for (int32 Joint : {Leg.Knee, Foot})
	{
		const int32 Parent = Bones.GetParentIndex(Joint);
		TestEqual(TEXT("No leg stretching"), FVector::Dist(Pose[Joint].GetLocation(), Pose[Parent].GetLocation()),
			FVector::Dist(Input[Joint].GetLocation(), Input[Parent].GetLocation()), .001);
	}
	Pose = Input;
	const FVector Shin = Pose[Leg.Knee].GetLocation() - Pose[Foot].GetLocation();
	const double Thigh = FVector::Dist(Pose[Leg.Hip].GetLocation(), Pose[Leg.Knee].GetLocation());
	const FVector Forward = (Pose[Toe].GetLocation() - Pose[Foot].GetLocation()).GetSafeNormal2D();
	const FVector Knee = Pose[Foot].GetLocation() + Forward * Shin.Size();
	Pose[Leg.Knee].SetLocation(Knee);
	Pose[Leg.Hip].SetLocation(Knee + FVector::UpVector * Thigh);
	Contact->FitShoes(*Mesh, Pose);
	TestTrue(TEXT("A lifted toe must not fold the ankle above a crouched knee"),
		Pose[Foot].GetLocation().Z <= Pose[Leg.Knee].GetLocation().Z + UE_KINDA_SMALL_NUMBER);
	Pose = Input;
	const double Pad = Box.Extent.Z;
	const double Overlap = FMath::Min(Pad, Box.Extent.X) * .5;
	Step->SetWorldLocation(Edge + Axis * (Box.Extent.X - Overlap));
	const FVector Bent = Knee + FVector::UpVector * Pad;
	Pose[Leg.Knee].SetLocation(Bent);
	Pose[Leg.Hip].SetLocation(Bent + FVector::UpVector * Thigh);
	Contact->FitShoes(*Mesh, Pose);
	const double Lift = Pose[Foot].GetLocation().Z - Input[Foot].GetLocation().Z;
	const FVector Corrected = (Pose[Toe] * Mesh->GetComponentTransform()).TransformPosition(Box.Center);
	TestTrue(TEXT("A shallow toe crossing backs out of the riser"),
		((Frame.TransformPosition(Box.Center) - Corrected) | Axis) >= Overlap);
	TestTrue(TEXT("A bent leg still responds to a toe overlap without lifting past the knee"),
		Lift > 0. && Lift <= Pad && Pose[Leg.Knee].GetLocation().Z > Pose[Foot].GetLocation().Z);
	// Vertical overlap is now smaller than the horizontal overlap.
	// An ordinary minimum translation would lift the already level shin.
	Step->SetWorldLocation(Step->GetComponentLocation() - FVector::UpVector * (2. * Pad - Overlap * .5));
	Pose = Input;
	Pose[Leg.Knee].SetLocation(Knee);
	Pose[Leg.Hip].SetLocation(Knee + FVector::UpVector * Thigh);
	Contact->FitShoes(*Mesh, Pose);
	const FVector Corner = (Pose[Toe] * Mesh->GetComponentTransform()).TransformPosition(Box.Center);
	TestTrue(TEXT("A horizontal shin clears a shallow top corner sideways"),
		((Frame.TransformPosition(Box.Center) - Corner) | Axis) >= Overlap
		&& Pose[Foot].GetLocation().Z <= Pose[Leg.Knee].GetLocation().Z + UE_KINDA_SMALL_NUMBER);
	Movement.SetMovementMode(MOVE_Falling);
	Pose = Input;
	Contact->FitShoes(*Mesh, Pose);
	TestTrue(TEXT("No grounding in flight"), Pose[Foot].Equals(Input[Foot]));
	return true;
}
#endif
