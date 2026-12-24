// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "VisualStanceContact.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "VisualArmContact.h"
#include "ProjectSkeletalCapabilitiesModule.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace ProjectVisualStance
{
// A coplanar seam can span several components.
bool IsFloorContact(const UCharacterMovementComponent& Movement, const FHitResult& Hit)
{
	const auto& Floor = Movement.CurrentFloor;
	if (!Floor.IsWalkableFloor() || !Movement.IsWalkable(Hit)) return false;
	const auto& Support = Floor.HitResult;
	return Support.ImpactNormal.IsNormalized()
		&& FMath::IsNearlyZero((Hit.ImpactPoint - Support.ImpactPoint) | Support.ImpactNormal, UE_KINDA_SMALL_NUMBER);
}

// A horizontal limb sweep can strike the riser of a second valid tread.
// Require depth and width on the struck shape, scaled by the ankle-to-ball span.
// Ordinary rails, overhangs and tall walls must still take the obstacle path.
bool IsStepSupport(const UCharacterMovementComponent& Movement, const FHitResult& Hit,
	double Span, const FCollisionQueryParams& Query, FContact& Result)
{
	const auto& Floor = Movement.CurrentFloor;
	if (!Hit.bBlockingHit || !Hit.GetComponent() || !Floor.IsWalkableFloor() || Movement.MaxStepHeight <= 0.) return false;
	const double Base = Floor.HitResult.ImpactPoint.Z;
	const double Reach = Movement.MaxStepHeight + UCharacterMovementComponent::MAX_FLOOR_DIST;
	if (FMath::Abs(Hit.ImpactPoint.Z - Base) > Reach) return false;

	const FVector Inward = Hit.ImpactNormal.SizeSquared2D() > UE_KINDA_SMALL_NUMBER
		? -Hit.ImpactNormal.GetSafeNormal2D() : (Hit.ImpactPoint - Hit.TraceStart).GetSafeNormal2D();
	if (Inward.IsZero() || !FMath::IsFinite(Span) || Span <= UCharacterMovementComponent::MIN_FLOOR_DIST) return false;
	TRACE_CPUPROFILER_EVENT_SCOPE(ProjectVisualStanceSupport);
	const FVector Along = Span * Inward;
	const FVector Across = FVector::UpVector ^ Along;
	for (const FVector& Offset : {Inward * UCharacterMovementComponent::MIN_FLOOR_DIST, Along,
		(Along + Across) * .5, (Along - Across) * .5})
	{
		if (Result.SupportQueries >= MaxSupportQueries) return false;
		++Result.SupportQueries;
		const FVector P = Hit.ImpactPoint + Offset;
		FHitResult Top;
		if (!Hit.GetComponent()->LineTraceComponent(Top, FVector(P.X, P.Y, Base + Reach),
			FVector(P.X, P.Y, Base - Reach), Query) || Top.GetComponent() != Hit.GetComponent() ||
			Top.Item != Hit.Item || Top.ElementIndex != Hit.ElementIndex || Top.BoneName != Hit.BoneName) return false;
		// Chaos LineTrace_Geom uses BuildOverlapAll. The original sweep already
		// checked this component against the character's blocking responses.
		Top.bBlockingHit = true;
		if (!Movement.IsWalkable(Top) || !Movement.CanStepUp(Top)
			|| FMath::Abs(Top.ImpactPoint.Z - Base) > Movement.MaxStepHeight
			|| Top.ImpactPoint.Z + UCharacterMovementComponent::MAX_FLOOR_DIST < Hit.ImpactPoint.Z)
			return false;
	}
	return true;
}

// The collision capsule does not enclose a stride, a bent knee or the fingers.
// Translate the published pose as one unit so feet stay at their animated height.
FContact Fit(const USkeletalMeshComponent& Mesh, const UCapsuleComponent& Capsule,
	const TArray<FTransform>& Pose)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(ProjectVisualStanceFit);
	struct FPoint : FProjectContactSegment
	{
		bool bLeg = false;
	};
	TArray<FPoint, TInlineAllocator<11>> Points;
	const FTransform Frame = Mesh.GetComponentTransform();
	auto Joint = [&](FName Bone, FVector& Position)
	{
		const int32 Id = Mesh.GetBoneIndex(Bone);
		if (!Pose.IsValidIndex(Id) || !Mesh.RequiredBones.Contains(Id) || !Pose[Id].IsValid()) return false;
		Position = Frame.TransformPosition(Pose[Id].GetLocation());
		return true;
	};
	auto Side = [&](FName Hip, FName Knee, FName Ankle, FName Toe, FName Shoulder, FName Elbow, FName Wrist, FName Finger)
	{
		FVector H, K, A, T, S, E, W, F;
		if (Joint(Ankle, A) && Joint(Toe, T) && Joint(Knee, K))
		{
			// The ankle-to-ball span covers the toe box and the bent knee.
			const double Span = FVector::Distance(A, T);
			Points.Add({{A, T, Span}, true});
			Points.Add({{K, A, Span}, true});
			if (Joint(Hip, H)) Points.Add({{H, K, Span}, true});
		}
		if (Joint(Shoulder, S) && Joint(Elbow, E) && Joint(Wrist, W))
		{
			const double Radius = ProjectVisualArmContact::JointRadius(S, E, W);
			Points.Add({{W, Joint(Finger, F) ? F : W, Radius}});
			Points.Add({{E, E, Radius}});
		}
	};
	Side(TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("middle_03_l"));
	Side(TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("middle_03_r"));
	FVector Head, Neck;
	if (Joint(TEXT("head"), Head) && Joint(TEXT("neck_01"), Neck))
		Points.Add({{Head, Head, FVector::Distance(Head, Neck)}});

	const FVector Center = Capsule.GetComponentLocation();
	const double Radius = Capsule.GetScaledCapsuleRadius();
	const double Height = Capsule.GetScaledCapsuleHalfHeight();
	const auto* Character = Cast<ACharacter>(Mesh.GetOwner());
	const auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	// At a ledge the capsule can descend before its floor hit changes tread.
	// Keep the horizontal probe above that plane. Vertical separation belongs to the shoe.
	double Bottom = Center.Z - Height;
	if (Movement && Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor())
	{
		const auto& Base = Movement->CurrentFloor.HitResult;
		if (Base.ImpactNormal.Equals(FVector::UpVector))
			Bottom = FMath::Max(Bottom, Base.ImpactPoint.Z + UE_THRESH_POINT_ON_PLANE);
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(VisualStanceContact), false, Mesh.GetOwner());
	FCollisionResponseParams Response;
	Capsule.InitSweepCollisionParams(Query, Response);
	FContact Result;
	// In open space one overlap can rule out every horizontal sweep. Include
	// the axis starts as well as the endpoints so a thin wall cannot be missed.
	FBox Bounds(ForceInit);
	auto Inside = [&](const FProjectContactSegment& Segment, const FVector& Offset)
	{
		const auto OnAxis = [&](FVector P)
		{
			const double Axis = Height - Radius;
			const FVector Nearest(Center.X, Center.Y, FMath::Clamp(P.Z, Center.Z - Axis, Center.Z + Axis));
			return FVector::Dist(Nearest, P + Offset) + Segment.Radius <= Radius;
		};
		return OnAxis(Segment.A) && OnAxis(Segment.B);
	};
	for (auto& Point : Points)
	{
		if (Point.Radius <= UE_SMALL_NUMBER) continue;
		const double Floor = Bottom + Point.Radius;
		Point.A.Z = FMath::Max(Point.A.Z, Floor);
		Point.B.Z = FMath::Max(Point.B.Z, Floor);
		if (Inside(Point, FVector::ZeroVector)) continue;
		FVector Travel = Point.Center() - Center;
		Travel.Z = 0.;
		for (const FVector& End : {Point.A, Point.B})
		{
			Bounds += FBox::BuildAABB(End - Travel, FVector(Point.Radius));
			Bounds += FBox::BuildAABB(End, FVector(Point.Radius));
		}
	}
	if (!Bounds.IsValid) return Result;
#if WITH_DEV_AUTOMATION_TESTS
	++Result.Overlaps;
#endif
	if (!Mesh.GetWorld()->OverlapBlockingTestByChannel(Bounds.GetCenter(), FQuat::Identity,
		Capsule.GetCollisionObjectType(), FCollisionShape::MakeBox(Bounds.GetExtent()), Query, Response)) return Result;

	// Collect touches so that passing over the floor cannot truncate a sweep at
	// the first block. Recheck the real response before using any hit.
	FCollisionResponseParams Touches = Response;
	Touches.CollisionResponse.ReplaceChannels(ECR_Block, ECR_Overlap);
	TArray<FHitResult> Hits;
	FVector Offset = FVector::ZeroVector;
	auto Reject = [&](const TCHAR* Reason)
	{
		UE_LOG(LogProjectSkeletalCapabilities, Verbose,
			TEXT("Stance rejected frame=%llu mesh=%s sweeps=%d shift=%s reason=%s"),
			GFrameCounter, *Mesh.GetName(),
			Result.Sweeps, *Offset.ToString(), Reason);
		Result.bResolved = false;
		return Result;
	};
	// Confirm against all supports after each displacement, including the opposite wall.
	for (int32 Pass = 0; Pass < MaxPasses; ++Pass)
	{
		bool bBlocked = false;
		for (const auto& Point : Points)
		{
			if (Point.Radius <= UE_SMALL_NUMBER || Inside(Point, Offset)) continue;
			const FVector End = Point.Center() + Offset;
			const FVector Start(Center.X, Center.Y, End.Z);
			++Result.Sweeps;
			Mesh.GetWorld()->SweepMultiByChannel(Hits, Start, End, Point.Rotation(),
				Capsule.GetCollisionObjectType(), Point.Shape(), Query, Touches);
			for (FHitResult& Hit : Hits)
			{
				if (!Hit.GetComponent() || Capsule.GetCollisionResponseToComponent(Hit.GetComponent()) != ECR_Block) continue;
				Hit.bBlockingHit = true;
				if (Movement && Movement->IsMovingOnGround() && (IsFloorContact(*Movement, Hit)
					|| (Point.bLeg && IsStepSupport(*Movement, Hit, Point.Radius, Query, Result))))
					continue;
				UE_LOG(LogProjectSkeletalCapabilities, VeryVerbose,
					TEXT("Obstacle frame=%llu index=%d blocker=%s base=%.3f impact=%s normal=%s initial=%d start=%s end=%s sweeps=%d queries=%d"),
					GFrameCounter, int32(&Point - Points.GetData()),
					*GetNameSafe(Hit.GetComponent()), Movement ? Movement->CurrentFloor.HitResult.ImpactPoint.Z : 0.,
					*Hit.ImpactPoint.ToString(), *Hit.ImpactNormal.ToString(), Hit.bStartPenetrating,
					*Start.ToString(), *End.ToString(), Result.Sweeps, Result.SupportQueries);
				// Unlike a sphere, a rotated limb can extend outside the movement
				// capsule even with its center on the axis. Recover its start plane.
				FMTDResult Plane;
				Plane.Direction = Hit.Normal;
				if (Hit.bStartPenetrating)
				{
					Plane.Distance = Hit.PenetrationDepth;
					if (Plane.Distance <= 0.)
					{
#if WITH_DEV_AUTOMATION_TESTS
						++Result.PenetrationQueries;
#endif
						TRACE_CPUPROFILER_EVENT_SCOPE(ProjectVisualStancePenetration);
						if (!Hit.GetComponent()->ComputePenetration(Plane, Point.Shape(), Start, Point.Rotation())
							|| Plane.Distance <= 0.) return Reject(TEXT("missing penetration depth"));
					}
				}
				FVector Adjustment;
				if (!PlanarAdjustment(Plane.Direction, (Hit.bStartPenetrating ? Start : Hit.Location) - End,
					Plane.Distance, Adjustment))
				{
					return Reject(TEXT("no planar separation"));
				}
				if (Adjustment.IsZero()) continue;
				Offset += Adjustment;
				// A nearly vertical contact normal can project far outside the
				// character. Never issue follow-up queries at a detached pose.
				if (!FootprintsOverlap(Offset, Radius)) return Reject(TEXT("disjoint footprint"));
				bBlocked = true;
				break;
			}
		}
		if (!bBlocked)
		{
			FVector Chest;
			if (!Offset.IsNearlyZero() && (!Joint(TEXT("spine_05"), Chest)
				|| !CanShift(Offset, Chest - Center, Capsule.GetForwardVector(), Radius)))
			{
				return Reject(TEXT("unsafe shift"));
			}
			Result.Offset = Frame.InverseTransformVector(Offset);
			return Result;
		}
	}
	return Reject(TEXT("unconfirmed"));
}
}
