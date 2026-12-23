// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "DefinitionCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "FirstPersonProjection.h"
#include "StanceViewFit.h"

void ADefinitionCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (NearPlaneScale < 1.f && FirstPersonCamera && FirstPersonCamera->IsActive()
		&& OutResult.Location.Equals(FirstPersonCamera->GetComponentLocation())
		&& OutResult.ProjectionMode == ECameraProjectionMode::Perspective)
	{
		OutResult.PerspectiveNearClipPlane = OutResult.GetFinalPerspectiveNearClipPlane() * NearPlaneScale;
	}
}

void ADefinitionCharacter::UpdateStanceView(float DeltaSeconds, FVector, FVector)
{
	if (!FirstPersonCamera) return;

	const auto* Capsule = GetCapsuleComponent();
	const float HalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
	const auto* Reference = GetClass()->GetDefaultObject<ACharacter>()->GetCapsuleComponent();
	const float ShapeScale = Capsule->GetShapeScale();
	if (ShapeScale <= UE_SMALL_NUMBER || Reference->GetUnscaledCapsuleRadius() <= UE_SMALL_NUMBER) return;
	const auto Projection = FProjectFirstPersonProjection::Resolve(*this, *FirstPersonCamera);
	FirstPersonCamera->bEnableFirstPersonFieldOfView = Projection.OwnerFov > 0.f;
	if (Projection.OwnerFov > 0.f) FirstPersonCamera->FirstPersonFieldOfView = Projection.OwnerFov;
	const float Requested = Projection.NearRadius;
	// At the authored eye height the widest centered sphere is bounded by the crown inset.
	// Shorten this view's near plane only after horizontal reach has been exhausted.
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float Inset = (Reference->GetUnscaledCapsuleHalfHeight() - float(StandingViewOffset.Z))
		* Radius / Reference->GetUnscaledCapsuleRadius();
	const float NearEnvelope = FMath::Min(Requested, Inset > 0.f ? FMath::Min(Inset, Radius) : Radius);
	NearPlaneScale = NearEnvelope / Requested;
	FVector Desired = ProjectFirstPerson::FitStandingReference(StandingViewOffset, Reference->GetUnscaledCapsuleHalfHeight(),
		Reference->GetUnscaledCapsuleRadius(), HalfHeight, Capsule->GetUnscaledCapsuleRadius(), NearEnvelope / ShapeScale);
	const float TargetHeight = HalfHeight + float(Desired.Z);
	if (ViewHalfHeight == HalfHeight && EyeHeight == TargetHeight && FittedViewOffset.Equals(Desired)) return;

	// Interpolate in floor space. A failed stand does not change the live half-height.
	if (ViewHalfHeight == 0.f || !IsLocallyControlled())
	{
		EyeHeight = TargetHeight;
	}
	else
	{
		// A lens change can refit horizontal reach without changing the stance trajectory.
		const float PreviousTarget = ViewHalfHeight + float(FittedViewOffset.Z);
		EyeHeight = ProjectFirstPerson::AdvanceHeight(EyeHeight, PreviousTarget, TargetHeight, DeltaSeconds, EyeTravelSpeed);
	}
	ViewHalfHeight = HalfHeight;
	FittedViewOffset = Desired;

	// During descent only, the old eye may be above the resized capsule.
	// Use the pawn response so thin walls that ignore Camera still block the view.
	if (EyeHeight > TargetHeight)
	{
		const FTransform Frame = Capsule->GetComponentTransform();
		const FVector Start = Frame.TransformPosition(Desired);
		const FVector End = Frame.TransformPosition(Desired + FVector::UpVector * (EyeHeight - TargetHeight));
		FHitResult Hit;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(FirstPersonStance), false, this);
		if (GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, Capsule->GetCollisionObjectType(),
			FCollisionShape::MakeSphere(NearEnvelope), Query, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels())))
		{
#if WITH_DEV_AUTOMATION_TESTS
			LastStanceSweepHitFrame = GFrameCounter;
#endif
			EyeHeight = FMath::Lerp(TargetHeight, EyeHeight, Hit.bStartPenetrating ? 0.f : Hit.Time);
		}
	}
	Desired.Z = EyeHeight - HalfHeight;
	FirstPersonCamera->SetRelativeLocation(Desired);
}
