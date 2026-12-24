// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Misc/AutomationTest.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Integration/ClipMatrix/SplineContactGeometry.h"
#include "Integration/ClipMatrix/NativeLegReplay.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"

namespace ClipMatrixHelpers
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectSplineContactTest,
	"ProjectIntegrationTests.Unit.ClipMatrix.SplineContact",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FProjectSplineContactTest::RunTest(const FString&)
{
	FContactTriangles Body{{{-2,-2,0}, {2,-2,0}, {0,2,0}}, {{0,1,2}}};
	FContactTriangles Rail{{{0,0,-1}, {0,0,1}, {0,1,1}}, {{0,1,2}}};
	FContactTriangles Empty;
	TestTrue(TEXT("Missing data remains unknown"), CompareSurfaces(Body, Empty) == ERelation::Unknown);
	for (double Scale : {.5, 1., 2.})
	{
		for (double Side : {-1., 1.})
		{
			auto Shape = Rail;
			for (auto& V : Shape.Vertices) { V.Y *= Side; V *= Scale; }
			TestTrue(TEXT("Interior crossing"), CompareSurfaces(Body, Shape) == ERelation::Crossing);
			for (auto& V : Shape.Vertices) V.Z += Scale * 2.;
			TestTrue(TEXT("Separated triangles"), CompareSurfaces(Body, Shape) == ERelation::Separate);
		}
	}
	FContactTriangles Box{{{0,0,0}, {8,0,0}, {0,8,0}, {0,0,8}}, {{0,2,1},{0,1,3},{0,3,2},{1,2,3}}};
	FContactTriangles Inside{{{1,1,1},{2,1,1},{1,2,1}}, {{0,1,2}}};
	TestTrue(TEXT("Enclosed without a crossing"), CompareSurfaces(Inside, Box) == ERelation::Enclosed);
	TestTrue(TEXT("Reversed containment"), CompareSurfaces(Box, Inside) == ERelation::Enclosed);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectKneeReplayTest,
	"ProjectIntegrationTests.Unit.ClipMatrix.KneeReplay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectKneeReplayTest::RunTest(const FString&)
{
	auto* Asset = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/MotionMatching/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin"));
	if (!TestNotNull(TEXT("Load the sample skeleton"), Asset)) return false;
	auto* Mesh = NewObject<USkeletalMeshComponent>();
	Mesh->SetSkeletalMeshAsset(Asset);
	FContactSurface::FFrame Reference;
	Reference.Matrices.Init(FMatrix44f::Identity, Asset->GetRefBasesInvMatrix().Num());
	const int32 Knee = Mesh->GetBoneIndex(TEXT("calf_l"));
	if (!TestTrue(TEXT("Mapped knee"), Reference.Matrices.IsValidIndex(Knee))) return false;
	const FVector Pole = Asset->GetRefSkeleton().GetBoneAbsoluteTransform(Knee).GetLocation() + FVector(50., 30., 0.);
	double Residual = 0.;
	for (double Scale : {1., .75, 1.25})
	{
		auto Frame = Reference;
		Frame.World.SetScale3D(FVector(Scale));
		FNativeLegReplay Replay;
		if (!TestTrue(TEXT("Uniformly scaled pose"), Replay.SolvePole(*Mesh, Frame, 0, Pole))) return false;
		if (Scale == 1.) Residual = Replay.KneeError;
		TestTrue(TEXT("Pole residual in world cm"), Residual > 0. && FMath::IsNearlyEqual(Replay.KneeError, Residual * Scale, .001));
		TestTrue(TEXT("Pinned ankle and rigid segments"), Replay.FootDrift < .001 && Replay.FootAngle < .001 && Replay.LengthError < .001);
	}
	FNativeLegReplay Replay;
	Reference.World.SetScale3D(FVector(1., 2., 1.));
	TestFalse(TEXT("Reject distorted chain"), Replay.SolvePole(*Mesh, Reference, 0, Pole));
	TestTrue(TEXT("Rejected replay preserves skin"), Reference.Matrices[Knee] == FMatrix44f::Identity);
	return true;
}
}
#endif
