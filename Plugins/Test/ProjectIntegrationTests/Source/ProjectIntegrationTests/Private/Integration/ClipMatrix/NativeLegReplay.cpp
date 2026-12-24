// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "NativeLegReplay.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"
#include "Core/PBIKBody.h"
#include "Core/PBIKSolver.h"
#include "Engine/SkeletalMesh.h"
#include "TwoBoneIK.h"

namespace ClipMatrixHelpers
{
bool FSceneKneeTargets::Capture(const USkeletalMeshComponent& Mesh)
{
	const auto* Character = Cast<ACharacter>(Mesh.GetOwner());
	const auto* Capsule = Character ? Character->GetCapsuleComponent() : nullptr;
	auto* World = Mesh.GetWorld();
	if (!Capsule || !World) return false;
	const FVector Center = Capsule->GetComponentLocation();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(SceneKneeTargets), false, Character);
	FCollisionResponseParams Response;
	Capsule->InitSweepCollisionParams(Query, Response);
	for (int32 Side : {0, 1})
	{
		auto Joint = [&](FName Bone, FVector& P)
		{
			const int32 Id = Mesh.GetBoneIndex(Bone);
			if (Id == INDEX_NONE || !Mesh.RequiredBones.Contains(Id)) return false;
			P = Mesh.GetBoneTransform(Id).GetLocation();
			return !P.ContainsNaN();
		};
		FVector Knee, Ankle, Ball;
		if (!Joint(Side ? TEXT("calf_r") : TEXT("calf_l"), Knee) ||
			!Joint(Side ? TEXT("foot_r") : TEXT("foot_l"), Ankle) ||
			!Joint(Side ? TEXT("ball_r") : TEXT("ball_l"), Ball)) return false;
		const double Radius = FVector::Dist(Ankle, Ball);
		if (!FMath::IsFinite(Radius) || Radius <= UE_SMALL_NUMBER) return false;
		FHitResult Hit;
		if (!World->SweepSingleByChannel(Hit, FVector(Center.X, Center.Y, Knee.Z), Knee,
			FQuat::Identity, Capsule->GetCollisionObjectType(), FCollisionShape::MakeSphere(Radius),
			Query, Response)) continue;
		if (Hit.bStartPenetrating)
		{
			++BlockedStarts;
			continue;
		}
		if (Hit.Location.ContainsNaN()) return false;
		Pole[Side] = Mesh.GetComponentTransform().InverseTransformPosition(Hit.Location);
	}
	return true;
}

bool FNativeLegReplay::SolvePole(USkeletalMeshComponent& Mesh, FContactSurface::FFrame& Frame,
	int32 Side, const FVector& Pole)
{
	if ((Side != 0 && Side != 1) || Pole.ContainsNaN()) return false;
	return Solve(Mesh, Frame, {}, EMode::TwoBone, Side, Pole);
}

bool FNativeLegReplay::Solve(USkeletalMeshComponent& Mesh, FContactSurface::FFrame& Frame,
	const TArray<FVector>& Crossings, EMode Mode)
{
	if (Crossings.IsEmpty()) return false;
	return Solve(Mesh, Frame, Crossings, Mode, INDEX_NONE, FVector::ZeroVector);
}

bool FNativeLegReplay::Solve(USkeletalMeshComponent& Mesh, FContactSurface::FFrame& Frame,
	const TArray<FVector>& Crossings, EMode Mode, int32 Side, const FVector& Pole)
{
	const auto* Asset = Mesh.GetSkeletalMeshAsset();
	const FVector Scale = Frame.World.GetScale3D();
	if (!Asset || !Frame.World.IsValid() || Scale.X <= UE_SMALL_NUMBER || !Scale.Equals(FVector(Scale.X))) return false;
	const auto& Skeleton = Asset->GetRefSkeleton();
	const FName Names[] = { TEXT("pelvis"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"),
		TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r") };
	const int32 Parents[] = { -1, 0, 1, 2, 0, 4, 5 };
	constexpr int32 Count = UE_ARRAY_COUNT(Names);
	int32 Indices[Count];
	FTransform Input[Count], Output[Count];
	for (int32 I = 0; I < Count; ++I)
	{
		const int32 Id = Mesh.GetBoneIndex(Names[I]);
		if (!Frame.Matrices.IsValidIndex(Id) || !Asset->GetRefBasesInvMatrix().IsValidIndex(Id) ||
			(I && Skeleton.GetParentIndex(Id) != Indices[Parents[I]])) return false;
		Indices[I] = Id;
		const FMatrix44f Ref = Asset->GetRefBasesInvMatrix()[Id].Inverse();
		Input[I] = FTransform(FMatrix(Ref * Frame.Matrices[Id]));
		if (!Input[I].IsValid() || !Input[I].GetScale3D().Equals(FVector::OneVector, .001)) return false;
		Output[I] = Input[I];
	}

	int32 Joint = Side == 0 ? 2 : 5;
	FVector Goal = Pole;
	if (Side == INDEX_NONE)
	{
		FVector Center = FVector::ZeroVector;
		for (const FVector& Point : Crossings) Center += Frame.World.InverseTransformPosition(Point);
		Center /= Crossings.Num();
		Joint = FVector::DistSquared(Center, Input[2].GetLocation()) <
			FVector::DistSquared(Center, Input[5].GetLocation()) ? 2 : 5;
		const FVector Offset = (Input[0].GetLocation() - Center).GetSafeNormal2D() *
			FVector::Dist2D(Input[Joint].GetLocation(), Center);
		if (Offset.IsNearlyZero()) return false;
		Goal = Input[Joint].GetLocation() + Offset;
	}
	Knee = Names[Joint];
	// The pole chooses a bend plane. Use the resulting reachable knee as
	// the positional objective for the planted-foot comparison.
	AnimationCore::SolveTwoBoneIK(Output[Joint-1], Output[Joint], Output[Joint+1],
		Goal, Input[Joint+1].GetLocation(), false, 1., 1.);
	Output[Joint+1].SetRotation(Input[Joint+1].GetRotation());
	const FVector Reachable = Output[Joint].GetLocation();
	if (Mode != EMode::TwoBone)
	{
		FPBIKSolver Solver;
		for (int32 I = 0; I < Count; ++I)
			if (Solver.AddBone(Names[I], Parents[I], Input[I].GetLocation(), Input[I].GetRotation(), I == 0) != I) return false;
		const int32 Pins[] = {3, 6, Joint};
		int32 Goals[3];
		for (int32 I = 0; I < 3; ++I)
		{
			Goals[I] = Solver.AddEffector(Names[Pins[I]]);
			if (Goals[I] == INDEX_NONE) return false;
		}
		if (!Solver.Initialize()) return false;
		for (int32 I = 0; I < Count; ++I) Solver.SetBoneTransform(I, Input[I]);
		if (Mode == EMode::Guided)
		{
			auto* KneeSettings = Solver.GetBoneSettings(Joint);
			if (!KneeSettings) return false;
			const auto Before = Input[Joint].GetRelativeTransform(Input[Joint-1]).GetRotation();
			const auto After = Output[Joint].GetRelativeTransform(Output[Joint-1]).GetRotation();
			KneeSettings->bUsePreferredAngles = true;
			KneeSettings->PreferredAngles = (After * Before.Inverse()).Rotator();
		}
		for (int32 I = 0; I < 3; ++I)
		{
			const int32 Id = Pins[I];
			PBIK::FEffectorSettings Settings;
			FVector Target = Input[Id].GetLocation();
			if (Id == Joint)
			{
				Settings.PinRotation = Settings.RotationAlpha = 0.f;
				Target = Goal;
				if (Mode == EMode::Guided)
				{
					Target = Reachable;
					Settings.StrengthAlpha = .25f;
					Settings.PullChainAlpha = 0.f;
				}
			}
			Solver.SetEffectorGoal(Goals[I], Target, Input[Id].GetRotation(), Settings);
		}
		FPBIKSolverSettings Settings;
		Settings.RootBehavior = Mode == EMode::PrePull ? EPBIKRootBehavior::PrePull : EPBIKRootBehavior::PinToInput;
		Settings.bAllowStretch = false;
		Solver.Solve(Settings);
		for (int32 I = 0; I < Count; ++I) Solver.GetBoneGlobalTransform(I, Output[I]);
	}

	FMatrix44f Deltas[Count];
	for (int32 I = 0; I < Count; ++I)
	{
		if (!Output[I].IsValid()) return false;
		Deltas[I] = FMatrix44f(Input[I].ToInverseMatrixWithScale() * Output[I].ToMatrixWithScale());
		if (I)
		{
			const double Before = FVector::Dist(Input[I].GetLocation(), Input[Parents[I]].GetLocation());
			const double After = FVector::Dist(Output[I].GetLocation(), Output[Parents[I]].GetLocation());
			LengthError = FMath::Max(LengthError, Scale.X * FMath::Abs(Before - After));
		}
	}
	for (int32 I : {3, 6})
	{
		FootDrift = FMath::Max(FootDrift, Scale.X * FVector::Dist(Input[I].GetLocation(), Output[I].GetLocation()));
		FootAngle = FMath::Max(FootAngle, FMath::RadiansToDegrees(Input[I].GetRotation().AngularDistance(Output[I].GetRotation())));
	}
	TargetError = Scale.X * FVector::Dist(Reachable, Output[Joint].GetLocation());
	PelvisDrift = Scale.X * FVector::Dist(Input[0].GetLocation(), Output[0].GetLocation());
	KneeError = Scale.X * FVector::Dist(Goal, Output[Joint].GetLocation());

	// Carry non-solver descendants with their nearest solved parent, keeping
	// their existing local pose. Reskin through UE with the original weights.
	if (Frame.Matrices.Num() > Skeleton.GetNum()) return false;
	for (int32 Bone = 0; Bone < Frame.Matrices.Num(); ++Bone)
	{
		for (int32 I = Count-1; I >= 0; --I)
		{
			if (Bone != Indices[I] && !Skeleton.BoneIsChildOf(Bone, Indices[I])) continue;
			Frame.Matrices[Bone] *= Deltas[I];
			break;
		}
	}
	return true;
}
}
