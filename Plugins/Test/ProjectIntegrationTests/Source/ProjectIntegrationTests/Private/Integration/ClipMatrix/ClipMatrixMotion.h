// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "ClipMatrixTypes.h"

namespace ClipMatrixHelpers
{
enum class EMotionStage { Ground, Ascent, Descent };

inline bool MatchesMotion(const FFrameSample& S, EMotionStage Stage, double Yaw, FVector2D Axis, bool bSprint = false)
{
	if (S.Velocity.ContainsNaN() || !FMath::IsFinite(Yaw)) return false;
	const bool bGround = Stage == EMotionStage::Ground;
	if (S.bGrounded != bGround || S.bIsFalling == bGround) return false;
	if (Stage == EMotionStage::Ascent && S.Velocity.Z <= 0.) return false;
	if (Stage == EMotionStage::Descent && S.Velocity.Z >= 0.) return false;
	if (Axis.IsNearlyZero()) return !bGround || S.Velocity.Size2D() < 1.;
	const FVector Direction = FRotator(0., Yaw, 0.).RotateVector(FVector(Axis.GetSafeNormal(), 0.));
	return (S.Velocity | Direction) >= (bSprint ? 600. : 100.);
}

inline bool MatchesClipMotion(const FFrameSample& S, const FClipPhase& Phase)
{
	const EMotionStage Stage = Phase.bJump ? EMotionStage::Ascent :
		Phase.Name.Contains(TEXT("JumpFall")) ? EMotionStage::Descent : EMotionStage::Ground;
	return FMath::Abs(S.CameraPitchDeg - S.RequestedPitchDeg) < 1.f && S.bIsCrouched == Phase.bCrouch
		&& MatchesMotion(S, Stage, S.ControlRotation.Yaw, Phase.MoveInput, Phase.bSprint);
}

// The timed Fall phase can include touchdown. Require one flight from the
// commanded ascent through descent, then continued ground contact in Land.
inline bool HasClipLanding(const TArray<FFrameSample>& Rows, int32 Land, const FClipPhase* Phases)
{
	if (Land < 2 || !Phases[Land - 2].bJump) return false;
	bool bAscending = false, bDescending = false, bLanded = false;
	for (const auto& Row : Rows)
	{
		if (Row.PhaseIndex < Land - 2 || Row.PhaseIndex > Land) continue;
		if (!bAscending)
		{
			bAscending = Row.PhaseIndex == Land - 2 && MatchesClipMotion(Row, Phases[Land - 2]);
			continue;
		}
		if (Row.bGrounded && !Row.bIsFalling)
		{
			if (!bDescending) return false;
			bLanded = true;
		}
		else
		{
			if (bLanded || Row.bGrounded || !Row.bIsFalling) return false;
			bDescending |= Row.PhaseIndex == Land - 1 && MatchesClipMotion(Row, Phases[Land - 1]);
		}
	}
	return bLanded;
}
}
