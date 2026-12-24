// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "LocalBodyCorrectionAngleClamp.h"
#include "LocalBodyAnimInstance.h"

void FLocalBodyCorrectionAngleClamp::InitializeNodes(UAnimInstance*, FAnimNode_Base* Input)
{
	auto Wire = [](FAnimNode_ModifyBone& Node, FName Bone, FAnimNode_Base* Parent)
	{
		Node.BoneToModify.BoneName = Bone;
		Node.TranslationMode = BMM_Ignore;
		Node.ScaleMode = BMM_Ignore;
		Node.RotationMode = BMM_Additive;
		Node.RotationSpace = BCS_ComponentSpace;
		Node.Alpha = 0.f;
		Node.ComponentPose.SetLinkNode(Parent);
	};
	Wire(TorsoNode, TEXT("spine_01"), Input);
	Wire(ArmLeftNode, TEXT("clavicle_l"), &TorsoNode);
	Wire(ArmRightNode, TEXT("clavicle_r"), &ArmLeftNode);
	Wire(NeckNode, TEXT("neck_01"), &ArmRightNode);
}

FAnimNode_Base* FLocalBodyCorrectionAngleClamp::GetOutputNode()
{
	return &NeckNode;
}

void FLocalBodyCorrectionAngleClamp::GetNodes(TArray<FAnimNode_Base*>& Nodes)
{
	Nodes.Add(&TorsoNode);
	Nodes.Add(&ArmLeftNode);
	Nodes.Add(&ArmRightNode);
	Nodes.Add(&NeckNode);
}

void FLocalBodyCorrectionAngleClamp::Update(const FSpineLockData& Data)
{
	TorsoNode.Alpha = ArmLeftNode.Alpha = ArmRightNode.Alpha = NeckNode.Alpha = 0.f;
	if (!Data.HasNeckTarget()
		|| !Data.TorsoRotationCS.IsNormalized() || !Data.CollarRotationCS.IsNormalized()) return;
	if (!Data.TorsoRotationCS.Equals(FQuat::Identity))
	{
		TorsoNode.Rotation = Data.TorsoRotationCS.Rotator();
		ArmLeftNode.Rotation = ArmRightNode.Rotation = Data.TorsoRotationCS.Inverse().Rotator();
		TorsoNode.Alpha = ArmLeftNode.Alpha = ArmRightNode.Alpha = 1.f;
	}
	if (!Data.CollarRotationCS.Equals(FQuat::Identity))
	{
		NeckNode.Rotation = Data.CollarRotationCS.Rotator();
		NeckNode.Alpha = 1.f;
	}
}

void FLocalBodyCorrectionAngleClamp::EvaluateGameThread(
	const FLocalBodyFrameContext& Context, FSpineLockData& Data)
{
	Data.TorsoRotationCS = Data.CollarRotationCS = FQuat::Identity;
	if (!Context.bHasSourceHead || !Context.bHasSourceNeck || !Context.bHasSourceSpine01
		|| !Context.bHasSourceSpine05 || !(Context.VerticalHalfFov > 0.f)) return;

	const FVector Right = Context.CameraTransform.GetUnitAxis(EAxis::Y);
	const FVector Forward = Right ^ FVector::UpVector;
	const FVector LocalRight = Context.ComponentTransform.InverseTransformVectorNoScale(Right);
	const auto& Shoulders = Context.ShouldersWorld;
	for (const auto& Shoulder : Shoulders)
	{
		if (Shoulder.Clavicle.ContainsNaN() || Shoulder.UpperArm.ContainsNaN()) return;
	}
	const FVector Pivot = Context.SourceSpine01World;
	const FVector Lever = Context.SourceNeckWorld - Pivot;
	const FVector Chest = Context.SourceSpine05World - Pivot;
	const FVector Axis = Context.SourceHeadWorld - Context.SourceNeckWorld;
	if (Lever.ContainsNaN() || Axis.ContainsNaN() || Chest.ContainsNaN() || Axis.IsNearlyZero()) return;
	// The rigid chest-to-neck link is unchanged by a turn, stride or crouch.
	// Express the reviewed clearances as proportions of that link on the source skeleton.
	const double NeckSpan = FVector::Distance(Context.SourceSpine05World, Context.SourceNeckWorld);
	if (!FMath::IsFinite(NeckSpan) || NeckSpan <= UE_SMALL_NUMBER) return;
	constexpr double ReferenceSpan = 11.7;
	const double BodyScale = NeckSpan / ReferenceSpan;
	const double MaxTilt = FMath::DegreesToRadians(double(Settings.MaxTiltDeg));
	auto ClearanceTilt = [&](const FVector& Arm, const FVector& PlaneNormal, double Margin)
	{
		const double Radius = FVector::VectorPlaneProject(Arm, Right).Size();
		if (Radius < UE_SMALL_NUMBER) return 0.;
		const double Limit = ((Context.CameraWorldPos - Pivot) | PlaneNormal) - Margin;
		const double Angle = FMath::Atan2(Arm | PlaneNormal, Arm | (PlaneNormal ^ Right));
		return FMath::Clamp(Angle - FMath::Asin(FMath::Clamp(Limit / Radius, -1.0, 1.0)), 0.0, MaxTilt);
	};

	// During crouch entry the eye can drop to chest height before the pose settles.
	const double Height = (Context.CameraWorldPos.Z - Pivot.Z - Chest.Z) / BodyScale;
	const double ChestTilt = (1. - FMath::SmoothStep(10., 25., Height)) * ClearanceTilt(Chest, Forward, 17. * BodyScale);
	// Keep the opening behind the eye until the lower frustum edge passes vertical.
	const double Bottom = FMath::Max(UE_DOUBLE_HALF_PI,
		FMath::DegreesToRadians(-double(Context.ControlPitch)) + Context.VerticalHalfFov);
	const FVector Normal = Forward * FMath::Sin(Bottom) + FVector::UpVector * FMath::Cos(Bottom);
	const FVector Along = Normal ^ Right;
	const double Margin = BodyScale * FMath::Lerp(12., 9., FMath::SmoothStep(45., 60., -double(Context.ControlPitch)));
	double Tilt = FMath::Max(ChestTilt, ClearanceTilt(Lever, Normal, Margin));

	// The clavicle counter-rotation preserves the offset to the upper arm. A leading
	// shoulder can reach the eye in a crouch turn even when the centerline clears.
	auto ShouldersClear = [&](double Angle)
	{
		const FQuat Pitch(Right, -Angle);
		for (const auto& Shoulder : Shoulders)
		{
			const FVector Arm = Shoulder.Clavicle - Pivot;
			const FVector Offset = Shoulder.UpperArm - Shoulder.Clavicle;
			const FVector Joint = Pivot + Pitch.RotateVector(Arm) + Offset;
			if (FVector::DistSquared(Joint, Context.CameraWorldPos) < FMath::Square(13. * BodyScale)) return false;
		}
		return true;
	};
	if (!ShouldersClear(Tilt) && ShouldersClear(MaxTilt))
	{
		double High = MaxTilt;
		for (int32 Step = 0; Step < 10; ++Step)
		{
			const double Mid = (Tilt + High) * .5;
			if (ShouldersClear(Mid)) High = Mid;
			else Tilt = Mid;
		}
		Tilt = High;
	}
	Data.TorsoRotationCS = FQuat(LocalRight, -Tilt);

	// Only remove residual forward lean of the open neck above the shirt.
	const double Lean = FMath::Atan2(Axis | Normal, Axis | Along) - Tilt;
	const double CollarTilt = FMath::Clamp(Lean, 0.0, MaxTilt);
	Data.CollarRotationCS = FQuat(LocalRight, -CollarTilt);
}
