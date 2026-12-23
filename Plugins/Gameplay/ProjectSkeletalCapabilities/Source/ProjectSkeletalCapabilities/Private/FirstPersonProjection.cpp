// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "FirstPersonProjection.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"
#include "FirstPersonLens.h"

FProjectFirstPersonProjection FProjectFirstPersonProjection::Resolve(const APawn& Pawn, const UCameraComponent& Camera)
{
	FMinimalViewInfo Lens;
	Lens.AspectRatio = Camera.AspectRatio;
	Lens.bConstrainAspectRatio = Camera.bConstrainAspectRatio;
	if (Camera.bOverrideAspectRatioAxisConstraint) Lens.AspectRatioAxisConstraint = Camera.AspectRatioAxisConstraint;
	const auto* Controller = Cast<APlayerController>(Pawn.GetController());
	// ULocalPlayer honors the manager lock from gameplay settings before the component FOV.
	const auto* Manager = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
	const float LockedFov = Manager ? Manager->GetLockedFOV() : 0.f;
	Lens.FOV = LockedFov > 0.f ? LockedFov : Camera.FieldOfView;
	const auto* Player = Controller ? Controller->GetLocalPlayer() : nullptr;
	FIntPoint Size = FIntPoint::ZeroValue;
	if (Player && Player->ViewportClient && Player->ViewportClient->Viewport)
	{
		const FIntPoint Full = Player->ViewportClient->Viewport->GetSizeXY();
		Size = FIntPoint(int32(Full.X * Player->Size.X), int32(Full.Y * Player->Size.Y));
	}
	auto Projection = ProjectFirstPerson::Measure(Lens, Size, Player ? Player->AspectRatioAxisConstraint.GetValue() : AspectRatio_MaintainYFOV);
	// A full-body owner can see through the collar when the lower edge exceeds
	// the authored square view. Use UE's first-person projection for that excess.
	const float Limit = FMath::DegreesToRadians(Camera.FieldOfView * .5f);
	if (Projection.VerticalHalfFov > Limit && Limit > 0.f)
	{
		const float Ratio = FMath::Tan(Limit) / FMath::Tan(Projection.VerticalHalfFov);
		Projection.OwnerFov = 2.f * FMath::RadiansToDegrees(FMath::Atan(
			Ratio * FMath::Tan(FMath::DegreesToRadians(Lens.FOV * .5f))));
		Projection.VerticalHalfFov = Limit;
	}
	return Projection;
}
