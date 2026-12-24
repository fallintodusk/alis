// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "MotionMatchingCapability.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimClassInterface.h"
#include "BoneControllers/AnimNode_FootPlacement.h"
#include "BoneControllers/AnimNode_OffsetRootBone.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectMotionBridgeTest,
	"Project.Gameplay.SkeletalCapabilities.MotionMatching.DriverInputs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectMotionBridgeTest::RunTest(const FString&)
{
	UMotionMatchingCapability::FGraphFields Schema;
	TestFalse(TEXT("Reject unrelated anim classes"), Schema.Bind(UAnimInstance::StaticClass()));
	auto* Graph = LoadClass<UAnimInstance>(nullptr,
		TEXT("/MotionMatching/Blueprints/SandboxCharacter_CMC_ABP.SandboxCharacter_CMC_ABP_C"));
	if (!TestNotNull(TEXT("Load the character graph"), Graph)) return false;
	if (!TestTrue(TEXT("All sample fields match the typed input"), Schema.Bind(Graph))) return false;
	uint8 Sentinel = MAX_uint8;
	TestFalse(TEXT("Reject a missing authored gait"), Schema.Resolve(Schema.Gait, TEXT("MissingGait"), Sentinel));
	TestEqual(TEXT("Missing mapping does not publish a value"), Sentinel, uint8(MAX_uint8));
	auto CheckEnum = [this](const FByteProperty* Field, int64 Value, const TCHAR* Expected)
	{
		const auto* Enum = Field->Enum.Get();
		const int32 Index = Enum->GetIndexByValue(Value);
		TestTrue(FString::Printf(TEXT("%s maps to %s"), *Field->GetName(), Expected),
			Index != INDEX_NONE && Enum->GetAuthoredNameStringByIndex(Index) == Expected);
	};
	CheckEnum(Schema.Mode, 0, TEXT("OnGround"));
	CheckEnum(Schema.Mode, 1, TEXT("InAir"));
	CheckEnum(Schema.Stance, 0, TEXT("Stand"));
	CheckEnum(Schema.Stance, 1, TEXT("Crouch"));
	CheckEnum(Schema.Rotation, 1, TEXT("Strafe"));
	CheckEnum(Schema.Gait, 0, TEXT("Walk"));
	CheckEnum(Schema.Gait, 1, TEXT("Run"));
	CheckEnum(Schema.Gait, 2, TEXT("Sprint"));
	auto* Child = LoadClass<UAnimInstance>(nullptr,
		TEXT("/ProjectSkeletalCapabilities/MotionMatching/ABP_MotionDriver.ABP_MotionDriver_C"));
	if (!TestTrue(TEXT("Driver inherits the installed sample"), Child && Child->GetSuperClass() == Graph)) return false;
	TestTrue(TEXT("Inherited graph schema"), Schema.Bind(Child));
	const auto* Event = Child->FindFunctionByName(TEXT("BlueprintUpdateAnimation"));
	TestTrue(TEXT("Driver owns the game-thread handoff"), Event && Event->GetOuter() == Child);
	auto* Mesh = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/MotionMatching/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin"));
	if (!TestNotNull(TEXT("Load the shared driver"), Mesh)) return false;
	auto* Instance = NewObject<UAnimInstance>(NewObject<USkeletalMeshComponent>(), Child);
	if (!TestNotNull(TEXT("Shared root control"), Schema.OffsetRoot)) return false;
	auto* Root = Schema.OffsetRoot->ContainerPtrToValuePtr<FAnimNode_OffsetRootBone>(Instance);
	for (double Delta : {-179., -7., 0., 7., 179.})
	{
		const FQuat Base = FRotator(0., 177., 0.).Quaternion();
		Root->SetOffsetRootRotation(Base * FRotator(0., Delta, 0.).Quaternion());
		Schema.LimitTurnLag(*Instance, Base);
		const FQuat Expected = Base * FRotator(0., FMath::Clamp(Delta, -18., 18.), 0.).Quaternion();
		TestTrue(TEXT("Preserve small turns and bound reversals across yaw wrap"),
			Root->GetOffsetRootRotation().Equals(Expected, 1.e-5));
	}
	const auto& Bones = Mesh->GetRefSkeleton();
	const int32 Ball = Bones.FindBoneIndex(TEXT("ball_r"));
	if (!TestTrue(TEXT("Driver ball is an ankle child"), Ball != INDEX_NONE &&
		Bones.GetParentIndex(Ball) == Bones.FindBoneIndex(TEXT("foot_r")))) return false;
	const double Span = Bones.GetRefBonePose()[Ball].GetTranslation().Size();
	for (auto* Property : IAnimClassInterface::GetFromClass(Child)->GetAnimNodeProperties())
	{
		if (Property->Struct != FAnimNode_FootPlacement::StaticStruct()) continue;
		auto* Node = Property->ContainerPtrToValuePtr<FAnimNode_FootPlacement>(Instance);
		const auto& Defaults = Property->ContainerPtrToValuePtr<FAnimNode_FootPlacement>(Child->GetDefaultObject())->TraceSettings;
		const float OriginalRadius = Defaults.SweepRadius;
		for (double Scale : {1., .75, 1.25})
		{
			TestTrue(TEXT("Configure the inherited control"),
				UMotionMatchingCapability::ConfigureFootPlacement(*Instance, *Mesh, FVector(Scale)));
			TestTrue(TEXT("Sweep follows driver scale without compounding"),
				FMath::IsNearlyEqual(double(Node->TraceSettings.SweepRadius), Span * Scale, .001));
			TestEqual(TEXT("No interpolated penetration allowance"), Node->TraceSettings.MaxGroundPenetration, 0.f);
		}
		TestEqual(TEXT("Shared graph defaults unchanged"), Defaults.SweepRadius, OriginalRadius);
		if (!TestTrue(TEXT("Has both feet"), Node->LegDefinitions.Num() == 2)) return false;
		Node->LegDefinitions.Last().BallBone.BoneName = NAME_None;
		const float Before = Node->TraceSettings.SweepRadius;
		TestFalse(TEXT("Reject incomplete footprint"),
			UMotionMatchingCapability::ConfigureFootPlacement(*Instance, *Mesh, FVector::OneVector));
		TestEqual(TEXT("Failed setup leaves the node intact"), Node->TraceSettings.SweepRadius, Before);
		return true;
	}
	AddError(TEXT("Missing native Foot Placement"));
	return false;
}
#endif
