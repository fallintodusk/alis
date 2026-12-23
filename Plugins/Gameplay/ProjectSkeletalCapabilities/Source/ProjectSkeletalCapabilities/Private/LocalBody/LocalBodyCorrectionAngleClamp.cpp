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
	Wire(FacingNode, TEXT("root"), Input);
	FacingNode.TranslationMode = BMM_Additive;
	FacingNode.TranslationSpace = BCS_ComponentSpace;
	Wire(TorsoNode, TEXT("spine_01"), &FacingNode);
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
	Nodes.Add(&FacingNode);
	Nodes.Add(&TorsoNode);
	Nodes.Add(&ArmLeftNode);
	Nodes.Add(&ArmRightNode);
	Nodes.Add(&NeckNode);
}

void FLocalBodyCorrectionAngleClamp::Update(const FSpineLockData& Data)
{
	FacingNode.Alpha = TorsoNode.Alpha = ArmLeftNode.Alpha = ArmRightNode.Alpha = NeckNode.Alpha = 0.f;
	if (!Data.HasNeckTarget() || Data.RootOffsetCS.ContainsNaN() || !Data.FacingRotationCS.IsNormalized()
		|| !Data.TorsoRotationCS.IsNormalized() || !Data.CollarRotationCS.IsNormalized()) return;
	if (!Data.FacingRotationCS.Equals(FQuat::Identity))
	{
		FacingNode.Translation = Data.RootOffsetCS;
		FacingNode.Rotation = Data.FacingRotationCS.Rotator();
		FacingNode.Alpha = 1.f;
	}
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
	Data.RootOffsetCS = FVector::ZeroVector;
	Data.FacingRotationCS = Data.TorsoRotationCS = Data.CollarRotationCS = FQuat::Identity;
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
	const FVector Span = (Shoulders[1].UpperArm - Shoulders[0].UpperArm).GetSafeNormal2D();
	if (Span.IsNearlyZero() || Span.ContainsNaN() || Context.SourceRootCS.ContainsNaN()) return;

	// Capsule yaw can already match the camera while the animation is still turning.
	// Keep small turns, then reduce the allowed lag to zero at the +/-180 seam.
	const double Delta = FMath::Atan2((Span ^ Right).Z, Span | Right);
	constexpr double FreeYaw = UE_DOUBLE_PI / 10;
	const double Turn = FMath::Sign(Delta) * UE_DOUBLE_PI *
		FMath::Max(0., FMath::Abs(Delta) - FreeYaw) / (UE_DOUBLE_PI - FreeYaw);
	const FQuat Facing(FVector::UpVector, Turn);
	const FVector LocalUp = Context.ComponentTransform.InverseTransformVectorNoScale(FVector::UpVector);
	// Turn around the component axis so a leading hip cannot swing the chest into the eye.
	const FVector Center = Context.ComponentTransform.GetLocation();
	FVector Pivot = Center + Facing.RotateVector(Context.SourceSpine01World - Center);
	const FVector Lever = Facing.RotateVector(Context.SourceNeckWorld - Context.SourceSpine01World);
	const FVector Chest = Facing.RotateVector(Context.SourceSpine05World - Context.SourceSpine01World);
	const FVector Axis = Facing.RotateVector(Context.SourceHeadWorld - Context.SourceNeckWorld);
	if (Lever.ContainsNaN() || Axis.ContainsNaN() || Chest.ContainsNaN() || Axis.IsNearlyZero()) return;
	// The rigid chest-to-neck link is unchanged by a turn, stride or crouch.
	// Express the reviewed clearances as proportions of that link on the source skeleton.
	const double NeckSpan = FVector::Distance(Context.SourceSpine05World, Context.SourceNeckWorld);
	if (!FMath::IsFinite(NeckSpan) || NeckSpan <= UE_SMALL_NUMBER) return;
	constexpr double ReferenceSpan = 11.7;
	const double BodyScale = NeckSpan / ReferenceSpan;
	Data.FacingRotationCS = FQuat(LocalUp, Turn);
	Data.RootOffsetCS = Data.FacingRotationCS.RotateVector(Context.SourceRootCS) - Context.SourceRootCS;

	if (Context.FitTurn && !Data.FacingRotationCS.Equals(FQuat::Identity))
	{
		const FVector Shift = Context.FitTurn(Facing);
		Pivot += Shift;
		Data.RootOffsetCS += Context.ComponentTransform.InverseTransformVector(Shift);
	}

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
			const FVector Arm = Facing.RotateVector(Shoulder.Clavicle - Context.SourceSpine01World);
			const FVector Offset = Facing.RotateVector(Shoulder.UpperArm - Shoulder.Clavicle);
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
