// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "LocalBodyAnimInstance.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalBodyRecoveryTest,
	"ProjectSkeletalCapabilities.LocalBody.TargetRecovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FLocalBodyRecoveryTest::RunTest(const FString&)
{
	FLocalBodyCorrectionChainIK Chain;
	FLocalBodyCorrectionAngleClamp Clamp;
	FLocalBodyCorrectionTransitionGuard Guard;
	FAnimNode_ModifyBone Input;
	auto Check = [&](ILocalBodyCorrection& Mode, int32 NeckIndex, const FString& Name)
	{
		Mode.InitializeNodes(nullptr, &Input);
		TArray<FAnimNode_Base*> Nodes;
		Mode.GetNodes(Nodes);
		const bool bRotationOnly = &Mode == &Clamp;
		if (!TestEqual(Name + TEXT(" node count"), Nodes.Num(), bRotationOnly ? 5 : 4)) return;
		auto* Neck = static_cast<FAnimNode_ModifyBone*>(Nodes[NeckIndex]);
		TestEqual(Name + TEXT(" initial"), Neck->Alpha, 0.f);
		Mode.Update({});
		TestEqual(Name + TEXT(" no target"), Neck->Alpha, 0.f);

		FSpineLockData Data;
		Data.bValid = Data.bNeckTargetValid = true;
		Data.NeckTargetCS = FVector(2, 4, 150);
		Data.CollarRotationCS = FQuat(FVector::RightVector, -0.3);
		Mode.Update(Data);
		TestEqual(Name + TEXT(" valid A"), Neck->Alpha, 1.f);
		if (bRotationOnly)
		{
			TestTrue(Name + TEXT(" consumed rotation A"), Neck->Rotation.Quaternion().Equals(Data.CollarRotationCS, 0.001));
		}
		else TestEqual(Name + TEXT(" consumed A"), Neck->Translation, Data.NeckTargetCS);
		Mode.Update({});
		TestEqual(Name + TEXT(" invalid after A"), Neck->Alpha, 0.f);
		Data.NeckTargetCS.X += 7;
		Data.CollarRotationCS = FQuat(FVector::RightVector, -0.6);
		Mode.Update(Data);
		TestEqual(Name + TEXT(" first valid B"), Neck->Alpha, 1.f);
		if (bRotationOnly)
		{
			TestTrue(Name + TEXT(" consumed rotation B"), Neck->Rotation.Quaternion().Equals(Data.CollarRotationCS, 0.001));
		}
		else TestEqual(Name + TEXT(" consumed B"), Neck->Translation, Data.NeckTargetCS);
		Data.NeckTargetCS.Z = std::numeric_limits<double>::quiet_NaN();
		Mode.Update(Data);
		TestEqual(Name + TEXT(" nonfinite"), Neck->Alpha, 0.f);
		Mode.InitializeNodes(nullptr, &Input);
		TestEqual(Name + TEXT(" reinit"), Neck->Alpha, 0.f);
	};
	Check(Chain, 0, TEXT("ChainIK"));
	TArray<FAnimNode_Base*> Nodes;
	Chain.GetNodes(Nodes);
	auto* Left = static_cast<FAnimNode_TwoBoneIK*>(Nodes[2]);
	auto* Right = static_cast<FAnimNode_TwoBoneIK*>(Nodes[3]);
	FSpineLockData Hands;
	Hands.bValid = Hands.bHandTargetsValid = true;
	Hands.HandLTargetCS = FVector(4, -10, 5);
	Hands.HandRTargetCS = FVector(4, 10, 5);
	Chain.Update(Hands);
	TestEqual(TEXT("Left arm enabled"), Left->Alpha, 1.f);
	TestEqual(TEXT("Right arm enabled"), Right->Alpha, 1.f);
	Hands.JointTargetLCS.Z = std::numeric_limits<double>::quiet_NaN();
	Chain.Update(Hands);
	TestEqual(TEXT("Invalid elbow disables paired restoration"), Left->Alpha + Right->Alpha, 0.f);
	Hands.JointTargetLCS.Z = 2;
	Hands.HandLTargetCS.X += 10;
	Chain.Update(Hands);
	TestEqual(TEXT("Recovered pair"), Left->Alpha + Right->Alpha, 2.f);
	TestEqual(TEXT("First recovered wrist"), Left->EffectorLocation, Hands.HandLTargetCS);
	Check(Clamp, 4, TEXT("AngleClamp"));
	Nodes.Reset();
	Clamp.GetNodes(Nodes);
	FSpineLockData Turn;
	Turn.bValid = Turn.bNeckTargetValid = true;
	Turn.FacingRotationCS = FRotator(0, -135, 0).Quaternion();
	Turn.RootOffsetCS = FVector(4, -2, 0);
	Turn.TorsoRotationCS = FQuat(FVector::RightVector, -.42);
	Clamp.Update(Turn);
	auto* Facing = static_cast<FAnimNode_ModifyBone*>(Nodes[0]);
	TestEqual(TEXT("Root travels with the turn"), Facing->Translation, Turn.RootOffsetCS);
	TestEqual(TEXT("Owner turn active"), Facing->Alpha, 1.f);
	TestTrue(TEXT("Copied pose turns together"), Facing->Rotation.Quaternion().Equals(Turn.FacingRotationCS, .001));
	for (int32 I = 0; I < 3; ++I)
	{
		auto* Node = static_cast<FAnimNode_ModifyBone*>(Nodes[I+1]);
		TestEqual(TEXT("Torso and both clavicles active"), Node->Alpha, 1.f);
		TestTrue(TEXT("Arms cancel torso pitch"), Node->Rotation.Quaternion().Equals(
			I == 0 ? Turn.TorsoRotationCS : Turn.TorsoRotationCS.Inverse(), .001));
	}
	Turn.bValid = false;
	Clamp.Update(Turn);
	for (auto* Node : Nodes)
	{
		TestEqual(TEXT("Missing input clears the entire correction"), static_cast<FAnimNode_ModifyBone*>(Node)->Alpha, 0.f);
	}
	Check(Guard, 3, TEXT("TransitionGuard"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalBodyShoulderClearanceTest,
	"Project.Gameplay.SkeletalCapabilities.LocalBody.ShoulderClearance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FLocalBodyShoulderClearanceTest::RunTest(const FString&)
{
	// City17 LowLevel moving crouch turn, expressed in the eye yaw frame.
	FLocalBodyCorrectionAngleClamp Clamp;
	FLocalBodyFrameContext Context;
	Context.ComponentTransform = FTransform::Identity;
	Context.CameraWorldPos = FVector(11., 0., 45.);
	Context.CameraTransform = FTransform(Context.CameraWorldPos);
	Context.VerticalHalfFov = FMath::Atan(.5625f);
	Context.bHasSourceHead = Context.bHasSourceNeck = Context.bHasSourceSpine01 = Context.bHasSourceSpine05 = true;
	Context.SourceSpine01World = FVector(1.008, 11.713, 3.683);
	Context.SourceSpine05World = FVector(17.95, 11.713, 32.921);
	Context.SourceNeckWorld = FVector(25.643, 18.405, 38.659);
	Context.SourceHeadWorld = Context.SourceNeckWorld + FVector::UpVector * 10.;
	Context.ShouldersWorld[0] = {FVector(21.926, 10., 36.572), FVector(26.697, -1.323, 34.506)};
	Context.ShouldersWorld[1] = {FVector(20.271, 14., 36.753), FVector(16.545, 30.229, 34.639)};
	FSpineLockData Data;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Clamp.EvaluateGameThread(Context, Data);
		for (double Scale : { .75, 1.25 })
		{
			auto Other = Context;
			Other.CameraWorldPos *= Scale;
			Other.CameraTransform.SetLocation(Other.CameraWorldPos);
			Other.SourceSpine01World *= Scale;
			Other.SourceSpine05World *= Scale;
			Other.SourceNeckWorld *= Scale;
			Other.SourceHeadWorld *= Scale;
			for (auto& Arm : Other.ShouldersWorld)
			{
				Arm.Clavicle *= Scale;
				Arm.UpperArm *= Scale;
			}
			FSpineLockData Fit;
			Clamp.EvaluateGameThread(Other, Fit);
			TestTrue(TEXT("Proportional skeletons preserve torso and collar angles"),
				Data.TorsoRotationCS.Equals(Fit.TorsoRotationCS, 1.e-5) &&
				Data.CollarRotationCS.Equals(Fit.CollarRotationCS, 1.e-5));
		}
		const auto& Shoulder = Context.ShouldersWorld[Side];
		const FVector Lever = Shoulder.Clavicle - Context.SourceSpine01World;
		const FVector Joint = Shoulder.UpperArm + Data.TorsoRotationCS.RotateVector(Lever) - Lever;
		TestTrue(TEXT("Leading shoulder clears the eye"), FVector::Dist(Context.CameraWorldPos, Joint) >= 12.);
		TestTrue(TEXT("Keep the authored turn"), Data.FacingRotationCS.Equals(FQuat::Identity));
		TestTrue(TEXT("Limit additional tilt"), Data.TorsoRotationCS.GetAngle() < FMath::DegreesToRadians(45.));

		Swap(Context.ShouldersWorld[0], Context.ShouldersWorld[1]);
		for (auto& Arm : Context.ShouldersWorld)
		{
			Arm.Clavicle.Y *= -1.;
			Arm.UpperArm.Y *= -1.;
		}
	}
	for (auto& Arm : Context.ShouldersWorld)
	{
		Arm.Clavicle.Y += 40.;
		Arm.UpperArm.Y += 40.;
	}
	Clamp.EvaluateGameThread(Context, Data);
	TestTrue(TEXT("Clear shoulders preserve the chest fit"),
		FMath::IsNearlyEqual(FMath::RadiansToDegrees(Data.TorsoRotationCS.GetAngle()), 39.86, .05));
	return true;
}
#endif
