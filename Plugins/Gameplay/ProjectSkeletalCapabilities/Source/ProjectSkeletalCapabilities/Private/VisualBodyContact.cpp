// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "VisualBodyContactCapability.h"
#include "ProjectVisualBodyMeshComponent.h"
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
#include "TwoBoneIK.h"
#include "BoneControllers/AnimNode_FootPlacement.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimInstance.h"
#include "Algo/MaxElement.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace ProjectVisualArmContact
{
EResult Resolve(const FVector& Shoulder, const FVector& Elbow, const FVector& Wrist, const FVector& Finger, float Radius,
	TFunctionRef<bool(const FProjectContactSegment&, FHitResult&)> Sweep, FQuat& OutTurn)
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
		for (const bool bHand : {false, true})
		{
			const FVector A = (bHand ? Wrist : Elbow) - Shoulder;
			const FVector B = bHand ? Finger - Shoulder : A;
			const FProjectContactSegment Segment{Shoulder + Turn.RotateVector(A), Shoulder + Turn.RotateVector(B), Radius};
			FHitResult Hit;
			if (!Sweep(Segment, Hit)) continue;
			if (Hit.bStartPenetrating) return EResult::InitialOverlap;
			if (Pass == MaxPasses - 1 || !Hit.ImpactNormal.IsNormalized()) return EResult::Unresolved;

			// Leave a millimeter beyond tangency for the confirming sweep.
			const double Minimum = Radius + .1 - ((Shoulder - Hit.ImpactPoint) | Hit.ImpactNormal);
			const bool bTip = ((Segment.B - Segment.A) | Hit.ImpactNormal) < 0;
			Limits.Add(FLimit{bTip ? B : A, Hit.ImpactNormal, Minimum});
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

// Owner copies inherit the entire shared stance. Only displaced arms need another query.
void UVisualBodyContactCapability::ApplyBodyContact(USkeletalMeshComponent& Mesh, TArray<FTransform>& Pose,
	const USkeletalMeshComponent* Source)
{
#if WITH_DEV_AUTOMATION_TESTS
	auto* Stages = !Source && ContactProfile && ContactProfile->Stages.IsSet()
		? &ContactProfile->Stages.GetValue() : nullptr;
	if (Stages)
	{
		Stages->Frame = MAX_uint64;
		Stages->Retarget = Pose;
	}
	FProjectContactSample Sample;
	const uint64 Start = ContactProfile ? FPlatformTime::Cycles64() : 0;
	ON_SCOPE_EXIT
	{
		if (ContactProfile)
		{
			const double Us = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Start) * 1000.;
			auto& Totals = Source ? ContactProfile->Owner : ContactProfile->World;
			Totals.Add(Sample, Us);
		}
	};
#endif
	const auto* Character = Cast<ACharacter>(Mesh.GetOwner());
	if (!Character || !Mesh.GetSkeletalMeshAsset() || !Mesh.GetWorld() || Pose.IsEmpty()) return;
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
	FCollisionResponseParams Response;
	Capsule->InitSweepCollisionParams(Query, Response);

	auto Protect = [&](FName ArmName, FName ElbowName, FName HandName, FName FingerName)
	{
		const int32 Arm = Mesh.GetBoneIndex(ArmName);
		const int32 Elbow = Mesh.GetBoneIndex(ElbowName);
		const int32 Hand = Mesh.GetBoneIndex(HandName);
		const int32 Finger = Mesh.GetBoneIndex(FingerName);
		const int32 Tip = Available(Finger) ? Finger : Hand;
		if (!Available(Hand) || !Available(Elbow) || !Available(Arm)) return;
#if WITH_DEV_AUTOMATION_TESTS
		--Sample.MissingArms;
#endif

		if (Source && Source->GetSkeletalMeshAsset() == Mesh.GetSkeletalMeshAsset())
		{
			const auto& WorldPose = Source->GetComponentSpaceTransforms();
			if (WorldPose.IsValidIndex(Elbow) && WorldPose.IsValidIndex(Hand) && WorldPose.IsValidIndex(Tip)
				&& Pose[Tip].GetLocation().Equals(WorldPose[Tip].GetLocation(), .01)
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
		const FVector FingerWorld = Frame.TransformPosition(Pose[Tip].GetLocation());
		auto Sweep = [&](const FProjectContactSegment& Segment, FHitResult& Hit)
		{
#if WITH_DEV_AUTOMATION_TESTS
			++Sample.Sweeps;
#endif
			return Mesh.GetWorld()->SweepSingleByChannel(Hit, Origin, Segment.Center(), Segment.Rotation(),
				Capsule->GetCollisionObjectType(), Segment.Shape(),
				Query, Response);
		};
		FQuat Delta;
		using ProjectVisualArmContact::EResult;
		const EResult Result = ProjectVisualArmContact::Resolve(Shoulder, ElbowWorld, HandWorld, FingerWorld, Radius, Sweep, Delta);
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
	Protect(TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("middle_03_l"));
	Protect(TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("middle_03_r"));

	// A second stance fit would move the copied feet and invalidate the eye fit.
	if (Source) return;
	const auto Fit = ProjectVisualStance::Fit(Mesh, *Capsule, Pose);
#if WITH_DEV_AUTOMATION_TESTS
	if (Stages)
	{
		Stages->Arms = Pose;
		Stages->Frame = GFrameCounter;
		Stages->Offset = Frame.TransformVector(Fit.Offset);
		Stages->bResolved = Fit.bResolved;
	}
	Sample.StanceSweeps = Fit.Sweeps;
	Sample.StanceOverlaps = Fit.Overlaps;
	Sample.StancePenetrations = Fit.PenetrationQueries;
	Sample.SupportQueries = Fit.SupportQueries;
	if (!Fit.bResolved) ++Sample.Unresolved;
#endif
	if (Fit.bResolved && Fit.Offset.IsNearlyZero())
	{
		FitShoes(Mesh, Pose);
		return;
	}
	for (auto& Foot : Shoes) Foot.Anchor.Reset();
	if (Fit.bResolved)
	{
		for (const int32 Index : Mesh.RequiredBones)
			if (Pose.IsValidIndex(Index)) Pose[Index].AddToTranslation(Fit.Offset);
#if WITH_DEV_AUTOMATION_TESTS
		Sample.VisitedBones += Mesh.RequiredBones.Num();
#endif
	}
}

bool UVisualBodyContactCapability::BuildShoes(const USkeletalMesh& Mesh)
{
	const auto* Render = Mesh.GetResourceForRendering();
	const int32 Lod = Render ? Render->GetPendingFirstLODIdx(0) : INDEX_NONE;
	if (!Render || !Render->LODRenderData.IsValidIndex(Lod)) return false;
	const auto& Data = Render->LODRenderData[Lod];
	const auto& Positions = Data.StaticVertexBuffers.PositionVertexBuffer;
	const auto& Weights = Data.SkinWeightVertexBuffer;
	if (!Positions.GetAllowCPUAccess() || !Positions.GetVertexData() || !Weights.GetNeedsCPUAccess()
		|| !Weights.GetDataVertexBuffer()->GetWeightData() || Positions.GetNumVertices() != Weights.GetNumVertices()) return false;
	const auto& Bones = Mesh.GetRefSkeleton();
	// Use the dominant joint just as UE's CalcBoneVertInfos does, without a developer module in the game.
	TMap<int32, FBox> Bounds;
	TMap<int32, FQuat> Axes;
	for (int32 I : {0, 1})
	{
		auto& Foot = Shoes[I];
		Foot = {};
		Foot.Hip = Bones.FindBoneIndex(I ? TEXT("thigh_r") : TEXT("thigh_l"));
		Foot.Knee = Bones.FindBoneIndex(I ? TEXT("calf_r") : TEXT("calf_l"));
		Foot.Ankle = Bones.FindBoneIndex(I ? TEXT("foot_r") : TEXT("foot_l"));
		Foot.Toe = Bones.FindBoneIndex(I ? TEXT("ball_r") : TEXT("ball_l"));
		if (Foot.Hip < 0 || Foot.Knee < 0 || Foot.Ankle < 0 || Foot.Toe < 0) return false;
		const FVector Axis = (Bones.GetBoneAbsoluteTransform(Foot.Toe).GetLocation() -
			Bones.GetBoneAbsoluteTransform(Foot.Ankle).GetLocation()).GetSafeNormal2D();
		if (Axis.IsNearlyZero() || !Bones.BoneIsChildOf(Foot.Knee, Foot.Hip)
			|| !Bones.BoneIsChildOf(Foot.Ankle, Foot.Knee) || !Bones.BoneIsChildOf(Foot.Toe, Foot.Ankle)) return false;
		for (int32 Id : {Foot.Ankle, Foot.Toe})
		{
			Bounds.Add(Id, FBox(ForceInit));
			Axes.Add(Id, Axis.ToOrientationQuat());
		}
	}
	for (const auto& Section : Data.RenderSections)
	{
		if (!Section.BoneMap.ContainsByPredicate([&](int32 Id) { return Bounds.Contains(Id); })) continue;
		for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices; ++V)
		{
			if (V >= Weights.GetNumVertices()) return false;
			const auto Skin = Weights.GetVertexSkinWeights(V);
			const int32 Best = Algo::MaxElement(Skin.InfluenceWeights) - Skin.InfluenceWeights;
			if (!Skin.InfluenceWeights[Best] || !Section.BoneMap.IsValidIndex(Skin.InfluenceBones[Best])) return false;
			const int32 Id = Section.BoneMap[Skin.InfluenceBones[Best]];
			if (auto* Box = Bounds.Find(Id))
				*Box += Axes[Id].UnrotateVector(FVector(Positions.VertexPosition(V)));
		}
	}
	for (auto& Foot : Shoes)
	{
		for (int32 J : {0, 1})
		{
			const int32 Id = J ? Foot.Toe : Foot.Ankle;
			const FBox& Box = Bounds[Id];
			if (!Box.IsValid || !FMath::IsFinite(Box.GetVolume()) || Box.GetExtent().GetMin() <= UE_SMALL_NUMBER) return false;
			const FTransform Ref = Bones.GetBoneAbsoluteTransform(Id);
			auto& Part = Foot.Part[J];
			Part.Center = Ref.InverseTransformPosition(Axes[Id].RotateVector(Box.GetCenter()));
			Part.Orientation = Ref.GetRotation().Inverse() * Axes[Id];
			Part.Extent = Box.GetExtent();
		}
	}
	return true;
}

void UVisualBodyContactCapability::FitShoes(USkeletalMeshComponent& Mesh, TArray<FTransform>& Pose)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(ProjectVisualShoeContact);
	auto* Character = CastChecked<ACharacter>(Mesh.GetOwner());
	const auto& Movement = *Character->GetCharacterMovement();
	auto* Asset = Mesh.GetSkeletalMeshAsset();
	const auto& Bones = Asset->GetRefSkeleton();
	if (!Movement.IsMovingOnGround() || !Movement.CurrentFloor.IsWalkableFloor() || Movement.MaxStepHeight <= 0.)
	{
		for (auto& Foot : Shoes) Foot.Anchor.Reset();
		return;
	}
	if (ShoeMesh.Get() != Asset)
	{
		ShoeMesh = Asset;
		bHaveShoes = BuildShoes(*Asset);
		if (!bHaveShoes)
			UE_LOG(LogProjectSkeletalCapabilities, Warning, TEXT("Missing shoe skin data on %s"), *GetNameSafe(Asset));
	}
	if (!bHaveShoes) return;
	const FTransform Frame = Mesh.GetComponentTransform();
	const auto& Capsule = *Character->GetCapsuleComponent();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(VisualShoe), false, Character);
	FCollisionResponseParams Response;
	Capsule.InitSweepCollisionParams(Query, Response);
	const FVector Up = FVector::UpVector * Movement.MaxStepHeight;
	const auto* Parent = Cast<USkeletalMeshComponent>(Mesh.GetAttachParent());
	const auto* Primary = Parent ? Parent->GetAnimInstance() : nullptr;
	for (int32 I : {0, 1})
	{
		auto& Foot = Shoes[I];
		if (!Mesh.RequiredBones.Contains(Foot.Hip) || !Mesh.RequiredBones.Contains(Foot.Knee)
			|| !Mesh.RequiredBones.Contains(Foot.Ankle) || !Mesh.RequiredBones.Contains(Foot.Toe))
		{
			Foot.Anchor.Reset();
			continue;
		}
		float Speed;
		const bool bStill = Movement.Velocity.IsNearlyZero() && Primary &&
			Primary->GetCurveValue(I ? TEXT("contact_r") : TEXT("contact_l"), Speed) && FMath::IsNearlyZero(Speed);
		const FVector Ball = Frame.TransformPosition(Pose[Foot.Toe].GetLocation());
		if (!bStill || (Foot.Anchor.IsSet() && !ProjectVisualStance::FootprintsOverlap(Ball - *Foot.Anchor, Capsule.GetScaledCapsuleRadius())))
			Foot.Anchor.Reset();
		if (Foot.Anchor.IsSet() && Foot.bReleasing)
		{
			// The contact curve can stay zero through a turn. Use the horizontal
			// gap before interpolation to decide when the anchor has caught up.
			const double Dt = Mesh.GetWorld()->GetDeltaSeconds();
			const double AnchorGapXY = FVector::Dist2D(*Foot.Anchor, Ball);
			Foot.Anchor = FMath::VInterpConstantTo(*Foot.Anchor, Ball, Dt, Movement.GetMaxSpeed());
			if (AnchorGapXY <= FFootPlacementPlantSettings().SpeedThreshold * Dt) Foot.Anchor.Reset();
		}
		FVector Shift = Foot.Anchor.IsSet() ? (*Foot.Anchor - Ball) : FVector::ZeroVector;
		Shift.Z = 0.;
		// Preserve authored swing. Only a stationary plant on a different level may follow support down.
		const double Room = FMath::Max(0., Frame.TransformVector(Pose[Foot.Knee].GetLocation()
			- Pose[Foot.Ankle].GetLocation()).Z * .5);
		FVector Retreat = FVector::ZeroVector;
		double Rise = -MAX_dbl;
		bool bStep = false;
		for (int32 J : {0, 1})
		{
			const auto& Part = Foot.Part[J];
			const FTransform T = Pose[J ? Foot.Toe : Foot.Ankle] * Frame;
			const FVector Site = T.TransformPosition(Part.Center) + Shift;
			const FQuat Rotation = T.GetRotation() * Part.Orientation;
			// Keep the sweep base horizontal so a pitched toe cannot miss the edge of a tread.
			const FQuat Heading = Rotation.GetAxisX().GetSafeNormal2D().ToOrientationQuat();
			const FBox LocalBox(-Part.Extent, Part.Extent);
			const FVector Extent = LocalBox.TransformBy(FTransform(Heading.Inverse() * Rotation, FVector::ZeroVector, T.GetScale3D())).GetExtent();
			const auto Shape = FCollisionShape::MakeBox(Extent);
			FHitResult Hit;
			if (!Mesh.GetWorld()->SweepSingleByChannel(Hit, Site + Up, Site - Up, Heading,
				Capsule.GetCollisionObjectType(), Shape, Query, Response) || !Movement.IsWalkable(Hit)
				|| !Movement.CanStepUp(Hit) || Hit.Location.Z - Site.Z <= Rise) continue;

			Rise = Hit.Location.Z - Site.Z;
			const auto& Base = Movement.CurrentFloor.HitResult;
			bStep = FMath::Abs((Hit.ImpactPoint - Base.ImpactPoint) | Base.ImpactNormal) > UCharacterMovementComponent::MAX_FLOOR_DIST;

			// At a corner Chaos can prefer a vertical exit the knee cannot take.
			// Extrude only the penetration query so it finds the nearest side
			// within the shoe span. Keep the actual shoe for floor sweeps.
			Retreat = FVector::ZeroVector;
			if (bStill || Rise <= Room || !Hit.GetComponent()) continue;
			FMTDResult Plane;
			FVector Out;
			const double Span = FVector::Dist(Ball, Frame.TransformPosition(Pose[Foot.Ankle].GetLocation()));
			const auto Column = FCollisionShape::MakeBox(Extent + FVector::UpVector * Span);
			if (Hit.GetComponent()->ComputePenetration(Plane, Column, Site, Heading)
				&& FMath::IsNearlyZero(Plane.Direction.Z) && Plane.Distance > 0.
				&& ProjectVisualStance::PlanarAdjustment(Plane.Direction, FVector::ZeroVector, Plane.Distance, Out)
				&& Out.SizeSquared() < FMath::Square(Span))
				Retreat = Out;
		}
		if (Rise == -MAX_dbl)
		{
			Foot.Anchor.Reset();
			continue;
		}
		if (bStill && bStep && !Foot.Anchor.IsSet())
		{
			Foot.Anchor = Ball;
			Foot.bReleasing = false;
		}
		const double ToePad = Foot.Part[1].Extent.Z * Frame.GetScale3D().GetAbs().Z;
		if (Foot.Anchor.IsSet() && Foot.bReleasing) Rise += ToePad;
		Shift.Z = Foot.Anchor.IsSet() && !Foot.bReleasing ? Rise : FMath::Max(0., Rise);
		if (!Foot.Anchor.IsSet() && Shift.Z > Room)
		{
			Shift = Retreat;
			Shift.Z = FMath::Min(Room, ToePad);
		}
		if (Shift.IsNearlyZero()) continue;
		FVector Effector = Pose[Foot.Ankle].GetLocation() + Frame.InverseTransformVector(Shift);
		FTransform H = Pose[Foot.Hip], K = Pose[Foot.Knee], A = Pose[Foot.Ankle];
		const FVector Pole = K.GetLocation();
		if (Foot.Anchor.IsSet())
		{
			// A planted toe can pivot. Preserve its horizontal position as the leg reaches full extension.
			const double Length = FVector::Dist(H.GetLocation(), Pole) + FVector::Dist(Pole, A.GetLocation());
			const double HeightSq = FMath::Square(Length) - FVector::DistSquared2D(H.GetLocation(), Effector);
			const double Lift = H.GetLocation().Z - FMath::Sqrt(FMath::Max(HeightSq, 0.)) - Effector.Z;
			if (Lift > 0.) Effector.Z += Lift;
			// A lifted foot can follow the animation to its next support.
			if (Lift > UCharacterMovementComponent::MAX_FLOOR_DIST)
				Foot.bReleasing = true;
		}
		AnimationCore::SolveTwoBoneIK(H, K, A, Pole, Effector, false, 1., 1.);
		A.SetRotation(Pose[Foot.Ankle].GetRotation());
		for (int32 Id : Mesh.RequiredBones)
		{
			if (!Bones.BoneIsChildOf(Id, Foot.Hip)) continue;
			if (Id == Foot.Knee || Id == Foot.Ankle) continue;
			if (Bones.BoneIsChildOf(Id, Foot.Ankle)) Pose[Id] = Pose[Id].GetRelativeTransform(Pose[Foot.Ankle]) * A;
			else if (Bones.BoneIsChildOf(Id, Foot.Knee)) Pose[Id] = Pose[Id].GetRelativeTransform(Pose[Foot.Knee]) * K;
			else Pose[Id] = Pose[Id].GetRelativeTransform(Pose[Foot.Hip]) * H;
		}
		Pose[Foot.Hip] = H;
		Pose[Foot.Knee] = K;
		Pose[Foot.Ankle] = A;
	}
}

void UVisualBodyContactCapability::AdjustWorldPose(USkeletalMeshComponent& Mesh, TArray<FTransform>& Pose)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(ProjectVisualWorldContact);
	ApplyBodyContact(Mesh, Pose, nullptr);
}

void UVisualBodyContactCapability::AdjustOwnerPose(USkeletalMeshComponent& Mesh, TArray<FTransform>& Pose)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(ProjectVisualOwnerArmContact);
	if (auto* Source = WorldBody.Get(); Source && Cast<ULocalBodyAnimInstance>(Mesh.GetAnimInstance()))
	{
		ApplyBodyContact(Mesh, Pose, Source);
	}
}
