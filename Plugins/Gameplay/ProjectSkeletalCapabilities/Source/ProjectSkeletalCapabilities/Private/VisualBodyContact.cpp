// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "LocalFirstPersonCapability.h"
#include "ProjectSkeletalCapabilitiesModule.h"
#include "VisualArmContact.h"
#include "VisualStanceContact.h"
#include "LocalBody/LocalBodyAnimInstance.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Misc/ScopeExit.h"

namespace ProjectVisualArmContact
{
EResult Resolve(const FVector& Shoulder, const FVector& Elbow, const FVector& Wrist, float Radius,
	TFunctionRef<bool(const FVector&, FHitResult&)> Sweep, FQuat& OutTurn)
{
	struct FLimit
	{
		FVector Offset;
		FVector Normal;
		double Minimum;
	};
	constexpr int32 MaxPasses = 4;
	TArray<FLimit, TInlineAllocator<2 * (MaxPasses - 1)>> Limits;
	OutTurn = FQuat::Identity;
	FQuat Turn = FQuat::Identity;
	for (int32 Pass = 0; Pass < MaxPasses; ++Pass)
	{
		bool bBlocked = false;
		for (const FVector& Joint : { Elbow, Wrist })
		{
			const FVector Offset = Joint - Shoulder;
			FHitResult Hit;
			if (!Sweep(Shoulder + Turn.RotateVector(Offset), Hit)) continue;
			if (Hit.bStartPenetrating) return EResult::InitialOverlap;
			if (Pass == MaxPasses - 1 || !Hit.ImpactNormal.IsNormalized()) return EResult::Unresolved;

			// Leave a millimeter beyond tangency for the confirming sweep.
			const double Minimum = Radius + .1 - ((Shoulder - Hit.ImpactPoint) | Hit.ImpactNormal);
			Limits.Add(FLimit{Offset, Hit.ImpactNormal, Minimum});
			bBlocked = true;
		}
		if (!bBlocked)
		{
			OutTurn = Turn;
			return Pass == 0 ? EResult::Clear : EResult::Corrected;
		}

		// Reapply earlier contact planes without more scene queries. A wrist
		// adjustment can carry the elbow back through its original wall.
		for (int32 Iteration = 0; Iteration < 8; ++Iteration)
		{
			bool bMoved = false;
			for (const FLimit& Limit : Limits)
			{
				const FVector Offset = Turn.RotateVector(Limit.Offset);
				const double Projection = Offset | Limit.Normal;
				if (Projection >= Limit.Minimum - .001) continue;
				const double Length = Offset.Size();
				if (Length < UE_KINDA_SMALL_NUMBER || Limit.Minimum > Length) return EResult::Unresolved;
				FVector Axis = Offset ^ Limit.Normal;
				if (!Axis.Normalize())
				{
					FVector Other;
					Limit.Normal.FindBestAxisVectors(Axis, Other);
				}
				const double Angle = FMath::Asin(Limit.Minimum / Length) - FMath::Asin(Projection / Length);
				Turn = (FQuat(Axis, Angle) * Turn).GetNormalized();
				bMoved = true;
			}
			if (!bMoved) break;
		}
	}
	return EResult::Unresolved;
}
}

void ULocalFirstPersonCapability::AdjustVisualPose(USkeletalMeshComponent& Mesh, TArray<FTransform>& Pose)
{
#if WITH_DEV_AUTOMATION_TESTS
	FProjectContactSample Sample;
	double StanceUs = 0.;
	if (ContactProfile && &Mesh == LocalBodyMesh.Get())
	{
		if (const auto* Anim = Cast<ULocalBodyAnimInstance>(Mesh.GetAnimInstance()))
		{
			const auto& Fit = Anim->GetPoseDiagnostics().Consumed;
			Sample.StanceSweeps = Fit.StanceSweeps;
			Sample.bTurnShift = !Fit.StanceOffsetWorld.IsNearlyZero();
			StanceUs = Fit.StanceUs;
			if (Fit.bStanceFailed) ++Sample.Unresolved;
		}
	}
	const uint64 Start = ContactProfile ? FPlatformTime::Cycles64() : 0;
	ON_SCOPE_EXIT
	{
		if (ContactProfile)
		{
			const double Us = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Start) * 1000.;
			auto& Totals = &Mesh == LocalBodyMesh.Get() ? ContactProfile->Owner : ContactProfile->World;
			Totals.Add(Sample, Us + StanceUs);
		}
	};
#endif
	const auto* Character = Cast<ACharacter>(Mesh.GetOwner());
	if (!Character || !Mesh.GetSkeletalMeshAsset() || !Mesh.GetWorld() || Pose.IsEmpty()) return;
	// An unchanged copy has already received the world contact adjustment.
	const auto* Source = &Mesh == LocalBodyMesh.Get() ? WorldBodyMesh.Get() : nullptr;
	const auto* Capsule = Character->GetCapsuleComponent();
	const FTransform Frame = Mesh.GetComponentTransform();
	const auto& Skeleton = Mesh.GetSkeletalMeshAsset()->GetRefSkeleton();
	const int32 Spine = Mesh.GetBoneIndex(TEXT("spine_03"));
	auto Available = [&](int32 Index)
	{
		return Pose.IsValidIndex(Index) && Mesh.RequiredBones.Contains(Index) && Pose[Index].IsValid();
	};
	if (!Available(Spine)) return;
	const FVector Origin = Frame.TransformPosition(Pose[Spine].GetLocation());
	FCollisionQueryParams Query(SCENE_QUERY_STAT(VisualBodyArmContact), false, Character);
	const FCollisionResponseParams Response(Capsule->GetCollisionResponseToChannels());

	auto Protect = [&](FName ArmName, FName ElbowName, FName HandName)
	{
		const int32 Arm = Mesh.GetBoneIndex(ArmName);
		const int32 Elbow = Mesh.GetBoneIndex(ElbowName);
		const int32 Hand = Mesh.GetBoneIndex(HandName);
		if (!Available(Hand) || !Available(Elbow) || !Available(Arm)) return;
#if WITH_DEV_AUTOMATION_TESTS
		--Sample.MissingArms;
#endif

		if (Source && Source->GetSkeletalMeshAsset() == Mesh.GetSkeletalMeshAsset())
		{
			const auto& WorldPose = Source->GetComponentSpaceTransforms();
			if (WorldPose.IsValidIndex(Elbow) && WorldPose.IsValidIndex(Hand)
				&& Pose[Elbow].GetLocation().Equals(WorldPose[Elbow].GetLocation(), .01)
				&& Pose[Hand].GetLocation().Equals(WorldPose[Hand].GetLocation(), .01))
			{
#if WITH_DEV_AUTOMATION_TESTS
				++Sample.SkippedArms;
#endif
				return;
			}
		}

		// Rotate the entire swing about the shoulder. This preserves bone lengths,
		// elbow flexion and wrist orientation relative to the forearm.
		const FVector Pivot = Pose[Arm].GetLocation();
		const FVector Shoulder = Frame.TransformPosition(Pivot);
		const FVector ElbowWorld = Frame.TransformPosition(Pose[Elbow].GetLocation());
		const FVector HandWorld = Frame.TransformPosition(Pose[Hand].GetLocation());
		const float Radius = ProjectVisualArmContact::JointRadius(Shoulder, ElbowWorld, HandWorld);
		if (!FMath::IsFinite(Radius) || Radius <= UE_SMALL_NUMBER)
		{
#if WITH_DEV_AUTOMATION_TESTS
			++Sample.MissingArms;
#endif
			return;
		}
		auto Sweep = [&](const FVector& End, FHitResult& Hit)
		{
#if WITH_DEV_AUTOMATION_TESTS
			++Sample.Sweeps;
#endif
			return Mesh.GetWorld()->SweepSingleByChannel(Hit, Origin, End, FQuat::Identity,
				Capsule->GetCollisionObjectType(), FCollisionShape::MakeSphere(Radius),
				Query, Response);
		};
		FQuat Delta;
		using ProjectVisualArmContact::EResult;
		const EResult Result = ProjectVisualArmContact::Resolve(Shoulder, ElbowWorld, HandWorld, Radius, Sweep, Delta);
		if (Result != EResult::Corrected)
		{
			if (Result != EResult::Clear)
			{
#if WITH_DEV_AUTOMATION_TESTS
				if (Result == EResult::InitialOverlap) ++Sample.InitialOverlaps;
				else ++Sample.Unresolved;
#endif
				UE_LOG(LogProjectSkeletalCapabilities, Verbose,
					TEXT("Keeping input arm pose on %s/%s: %s"), *Mesh.GetName(), *ArmName.ToString(),
					Result == EResult::InitialOverlap ? TEXT("torso sweep starts blocked") : TEXT("contact unresolved"));
			}
			return;
		}
		const FQuat Turn = Frame.GetRotation().Inverse() * Delta * Frame.GetRotation();
#if WITH_DEV_AUTOMATION_TESTS
		Sample.VisitedBones += Mesh.RequiredBones.Num();
#endif
		for (int32 I : Mesh.RequiredBones)
		{
			if (I < Arm || !Pose.IsValidIndex(I) || I >= Skeleton.GetNum()) continue;
			if (I != Arm && !Skeleton.BoneIsChildOf(I, Arm)) continue;
			FTransform& Bone = Pose[I];
			Bone.SetLocation(Pivot + Turn.RotateVector(Bone.GetLocation() - Pivot));
			Bone.SetRotation((Turn * Bone.GetRotation()).GetNormalized());
		}
	};
	Protect(TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"));
	Protect(TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"));

	// The turned stance is already fitted. Moving the copy after
	// AngleClamp would invalidate the eye fit and the copied foot positions.
	if (Source) return;
	const auto Fit = ProjectVisualStance::Fit(Mesh, *Capsule, Pose);
#if WITH_DEV_AUTOMATION_TESTS
	Sample.StanceSweeps = Fit.Sweeps;
	if (!Fit.bResolved) ++Sample.Unresolved;
#endif
	if (!Fit.bResolved)
	{
		UE_LOG(LogProjectSkeletalCapabilities, Verbose, TEXT("Unresolved visual stance on %s"), *Mesh.GetName());
		return;
	}
	if (!Fit.Offset.IsNearlyZero())
	{
		for (const int32 Index : Mesh.RequiredBones)
			if (Pose.IsValidIndex(Index)) Pose[Index].AddToTranslation(Fit.Offset);
#if WITH_DEV_AUTOMATION_TESTS
		Sample.VisitedBones += Mesh.RequiredBones.Num();
#endif
	}
}
