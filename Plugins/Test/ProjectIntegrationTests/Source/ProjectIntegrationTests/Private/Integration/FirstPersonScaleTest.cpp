// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "ClipMatrix/ClipMatrixHelpers.h"
#include "ClipMatrix/ClipMatrixPose.h"
#include "Support/CharacterTestRunContext.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "UnrealClient.h"

namespace
{
struct FViewSizeCase
{
	float Scale, Fov;
	bool bCrouch;
};

constexpr FViewSizeCase Cases[] = {
	{1, 90, false}, {.75f, 90, false}, {.75f, 105, false}, {.75f, 105, true},
	{1.25f, 90, false}, {1.25f, 90, true}, {.75f, 140, false}, {.75f, 140, true}, {.75f, 150, false}, {1, 90, false}
};

class FCheckCharacterScale final : public IAutomationLatentCommand
{
	FAutomationTestBase* Test;
	const FString Prefix = FPaths::ProjectSavedDir() / TEXT("Validation/ClipMatrix")
		/ (ProjectCharacterTest::ResolveCaptureRunId() + TEXT("_Scale_"));
	APlayerController* PC = nullptr;
	ACharacter* Pawn = nullptr;
	UCameraComponent* Camera = nullptr;
	FTransform Initial;
	FRotator Look;
	float OriginalLock = 0, Time = 0;
	uint64 Last = 0;
	int32 Index = 0;
	bool bPending = false;
	double Reach = 0;

	void Begin()
	{
		const auto& Shot = Cases[Index];
		Time = 0;
		// The saved player preference overrides the component lens.
		PC->PlayerCameraManager->SetFOV(Shot.Fov);
		const double Height = Pawn->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
		const double Lift = Height * (Shot.Scale - Pawn->GetActorScale3D().Z);
		Pawn->SetActorScale3D(FVector(Shot.Scale));
		Pawn->SetActorLocation(Pawn->GetActorLocation() + FVector::UpVector * Lift, false, nullptr, ETeleportType::TeleportPhysics);
		if (Shot.bCrouch) Pawn->Crouch();
		else Pawn->UnCrouch();
	}

	bool Finish()
	{
		Pawn->UnCrouch();
		Pawn->SetActorTransform(Initial, false, nullptr, ETeleportType::TeleportPhysics);
		PC->PlayerCameraManager->SetFOV(OriginalLock);
		PC->SetControlRotation(Look);
		return true;
	}

public:
	explicit FCheckCharacterScale(FAutomationTestBase* InTest) : Test(InTest) {}

	bool Update() override
	{
		if (Last == GFrameCounter) return false;
		Last = GFrameCounter;
		// Loading the map can consume several seconds in a single frame.
		Time += FMath::Min(float(FApp::GetDeltaTime()), 1.f / 30.f);
		if (!Pawn)
		{
			for (const auto& Context : GEngine->GetWorldContexts())
			{
				if (Context.WorldType != EWorldType::Game || !Context.World()) continue;
				PC = Context.World()->GetFirstPlayerController();
				auto* Hero = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
				if (!Hero || !ClipMatrixHelpers::HasPoseInputs(Hero, ClipMatrixHelpers::FindOwnerVisibleMesh(Hero))) continue;
				Camera = Hero->FindComponentByClass<UCameraComponent>();
				if (!Camera || !PC->PlayerCameraManager) continue;
				Pawn = Hero;
				Initial = Hero->GetActorTransform();
				OriginalLock = PC->PlayerCameraManager->GetLockedFOV();
				Look = PC->GetControlRotation();
				PC->SetControlRotation(FRotator(-79, Look.Yaw, 0));
				Begin();
				return false;
			}
			if (Time < 10) return false;
			Test->AddError(TEXT("Missing possessed character or camera"));
			return true;
		}
		if (Time > 5)
		{
			Test->AddError(FString::Printf(TEXT("Scale case %d failed to settle (crouch=%d capture=%d)"),
				Index, int32(Pawn->bIsCrouched), int32(bPending)));
			return Finish();
		}
		if (bPending)
		{
			if (FScreenshotRequest::IsScreenshotRequested()) return false;
			Test->TestTrue(TEXT("Scale capture written"), IFileManager::Get().FileSize(*(Prefix + FString::FromInt(Index) + TEXT(".png"))) > 0);
			if (++Index == UE_ARRAY_COUNT(Cases)) return Finish();
			bPending = false;
			Begin();
			return false;
		}
		const auto& Shot = Cases[Index];
		if (Time < 1. || Pawn->bIsCrouched != Shot.bCrouch) return false;
		auto* Player = PC->GetLocalPlayer();
		auto* Local = ClipMatrixHelpers::FindOwnerVisibleMesh(Pawn);
		FSceneViewProjectionData View;
		double Gap = 0;
		if (!Test->TestTrue(TEXT("Current player view"), Player && Player->ViewportClient &&
			Player->GetProjectionData(Player->ViewportClient->Viewport, View) &&
			ClipMatrixHelpers::HasPoseInputs(Pawn, Local) &&
			ClipMatrixHelpers::CollectViewClearance(PC, Local, Camera->GetComponentLocation(), Gap))) return Finish();

		Test->TestTrue(TEXT("Requested scale"), Pawn->GetActorScale3D().Equals(FVector(Shot.Scale)));
		Test->TestTrue(TEXT("Requested lens"), FMath::IsNearlyEqual(PC->PlayerCameraManager->GetFOVAngle(), Shot.Fov, .1f));
		const auto& Lens = PC->PlayerCameraManager->GetCameraCacheView();
		Test->TestTrue(TEXT("Only the extreme views use the owner lens, with neutral scale"),
			Lens.bUseFirstPersonParameters == (Shot.Fov >= 140) && Lens.FirstPersonScale == 1.f
			&& (!Lens.bUseFirstPersonParameters || (Lens.FirstPersonFOV > 0 && Lens.FirstPersonFOV < Shot.Fov)));
		const auto* Capsule = Pawn->GetCapsuleComponent();
		const FVector Eye = Pawn->GetActorTransform().InverseTransformPosition(View.ViewOrigin);
		const double Radius = Capsule->GetScaledCapsuleRadius();
		const double Axis = Capsule->GetScaledCapsuleHalfHeight() - Radius;
		const FVector Center = Capsule->GetComponentLocation();
		const FVector Tip = Capsule->GetUpVector() * Axis;
		const FMatrix Inv = View.ComputeViewProjectionMatrix().Inverse();
		for (double X : {-1., 1.})
		{
			for (double Y : {-1., 1.})
			{
				const FVector4 P = Inv.TransformFVector4(FVector4(X, Y, 1, 1));
				if (!Test->TestTrue(TEXT("Finite projection"), FMath::IsFinite(P.W) && P.W > UE_SMALL_NUMBER)) return Finish();
				const FVector Corner = FVector(P) / P.W;
				const double Near = (Corner - View.ViewOrigin) | Camera->GetForwardVector();
				Test->TestTrue(TEXT("Only oversized lenses reduce the per-view near plane"),
					Shot.Fov >= 140 ? Near > 0 && Near < GNearClippingPlane : FMath::IsNearlyEqual(Near, double(GNearClippingPlane), .01));
				Test->TestTrue(TEXT("Projected near corner in capsule"),
					FMath::PointDistToSegment(Corner, Center - Tip, Center + Tip) <= Radius);
			}
		}
		Test->TestTrue(TEXT("Calibrated crown inset"), FMath::IsNearlyEqual(Eye.Z, Shot.bCrouch ? 45. : 73., .1));
		Test->TestTrue(TEXT("Scaled neckline clearance"), Gap >= 6. * Shot.Scale);
		if (Index == 2) Test->TestTrue(TEXT("A wider lens refits a settled eye"), Eye.X < Reach);
		Reach = Eye.X;
		const auto Joint = [Local](const TCHAR* Name) { return Local->GetSocketLocation(FName(Name)); };
		const double Length = FVector::Dist(Joint(TEXT("upperarm_l")), Joint(TEXT("lowerarm_l"))) +
			FVector::Dist(Joint(TEXT("lowerarm_l")), Joint(TEXT("hand_l")));
		Test->TestTrue(TEXT("Arm length tracks scale"), FMath::IsNearlyEqual(Length, 49.217 * Shot.Scale, .1));
		Test->AddInfo(FString::Printf(TEXT("ViewScale %d scale=%.2f fov=%.1f crouch=%d eye=%s opening=%.3f arm=%.3f"),
			Index, Shot.Scale, Shot.Fov, int32(Shot.bCrouch), *Eye.ToString(), Gap, Length));
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Prefix), true);
		FScreenshotRequest::RequestScreenshot(Prefix + FString::FromInt(Index) + TEXT(".png"), false, false);
		bPending = true;
		return false;
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectCharacterScaleTest, "ProjectIntegrationTests.Character.Evidence.ViewScale",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)
bool FProjectCharacterScaleTest::RunTest(const FString&)
{
	AutomationOpenMap(TEXT("/Game/Project/Maps/Test/ClipMatrix_CleanMap"));
	ADD_LATENT_AUTOMATION_COMMAND(FCheckCharacterScale(this));
	return true;
}
