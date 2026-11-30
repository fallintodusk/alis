// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "Presentation/ProjectWorldProductPerformanceGate.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Presentation/ProjectWorldRuntimeScreenshotCapture.h"
#include "Presentation/ProjectWorldScreenshotValidation.h"
#include "ProjectTimeSubsystem.h"
#include "UnrealClient.h"
#include "Utilities/ProjectSha256.h"

DEFINE_LOG_CATEGORY_STATIC(LogProjectWorldTourCapture, Log, All);

bool FProjectWorldProductPerformanceGate::RequestPlayableTourScreenshot(FString& OutError)
{
	auto* World = ProductWorld.Get();
	auto* Player = PlayerController.Get();
	if (!World || !Player || !PlayerCharacter.IsValid() || FScreenshotRequest::IsScreenshotRequested())
	{
		OutError = TEXT("The playable-tour viewport or screenshot queue is unavailable.");
		return false;
	}
	IFileManager& Files = IFileManager::Get();
	Files.MakeDirectory(*FPaths::GetPath(ScreenshotPath), true);
	for (const FString& Path : {ScreenshotPath, FPaths::ChangeExtension(ScreenshotPath, TEXT("pending.png")),
		FPaths::ChangeExtension(ScreenshotPath, TEXT("rejected.png"))})
	{
		if ((!CorrectnessScreenshotPath.IsEmpty() && FPaths::IsSamePath(Path, CorrectnessScreenshotPath)) ||
			!Files.Delete(*Path, false, false, true))
		{
			OutError = TEXT("The playable-tour screenshot would overwrite evidence or retain a stale output.");
			return false;
		}
	}
	const auto Spec = ProjectWorldRuntimeScreenshotCapture::MakePlayerContextSpec(*PlayerCharacter.Get());
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	TourView = World->SpawnActor<ACameraActor>(Spec.CameraLocation, Spec.CameraRotation, Parameters);
	if (!TourView.IsValid())
	{
		OutError = TEXT("The elevated playable-tour camera could not be created.");
		return false;
	}
	TourView->GetCameraComponent()->SetFieldOfView(Spec.FieldOfViewDegrees);
	PriorViewTarget = Player->GetViewTarget();
	Player->SetViewTarget(TourView.Get());
	SetPhase(EPhase::WaitingForScreenshot);
	return true;
}

void FProjectWorldProductPerformanceGate::TickScreenshot()
{
	const double Elapsed = FPlatformTime::Seconds() - PhaseStartedSeconds;
	if (Elapsed > 45 || !TourView.IsValid() || !PlayerController.IsValid() || !ProductWorld.IsValid())
	{
		Finish(TEXT("rejected"), TEXT("playable_tour_screenshot_timeout"),
			TEXT("The elevated viewport did not settle and capture within the bounded timeout."));
		return;
	}
	const FString PendingPath = FPaths::ChangeExtension(ScreenshotPath, TEXT("pending.png"));
	if (TourCaptureIdentity.IsEmpty())
	{
		if (Elapsed < 20 || !IsStreamingCompleted() || FScreenshotRequest::IsScreenshotRequested()) return;
		FVector Location;
		FRotator Rotation;
		PlayerController->GetPlayerViewPoint(Location, Rotation);
		if (PlayerController->GetViewTarget() != TourView.Get() || !Location.Equals(TourView->GetActorLocation(), 1) ||
			!Rotation.Equals(TourView->GetActorRotation(), 0.1))
		{
			Finish(TEXT("rejected"), TEXT("playable_tour_screenshot_failed"), TEXT("Elevated viewport camera mismatch."));
			return;
		}
		FProjectTimeSnapshot Clock;
		auto* Time = ProductWorld->GetSubsystem<UProjectTimeSubsystem>();
		const FString RequestedUtc = Time && Time->TryReadTime(Clock) ? Clock.Utc.ToIso8601() : TEXT("unavailable");
		TourCaptureIdentity = FString::Printf(TEXT(" Camera=%s rotation=%s source=elevated_main_viewport. Capture frame=%llu environment UTC at request=%s."),
			*Location.ToCompactString(), *Rotation.ToCompactString(), GFrameCounter, *RequestedUtc);
		UE_LOG(LogProjectWorldTourCapture, Display, TEXT("Requesting operation=%s.%s"), *OperationId, *TourCaptureIdentity);
		FScreenshotRequest::RequestScreenshot(PendingPath, false, false);
		return;
	}
	if (FScreenshotRequest::IsScreenshotRequested() || IFileManager::Get().FileSize(*PendingPath) <= 0) return;
	FString Error;
	const bool bAccepted = ProjectWorldScreenshotValidation::ValidateFile(PendingPath, Error);
	const FString Destination = bAccepted ? ScreenshotPath : FPaths::ChangeExtension(ScreenshotPath, TEXT("rejected.png"));
	if (!IFileManager::Get().Move(*Destination, *PendingPath, false, false))
	{
		Finish(TEXT("rejected"), TEXT("playable_tour_screenshot_failed"), TEXT("The playable-tour image could not be moved to its evidence path."));
		return;
	}
	if (bAccepted)
	{
		FinishFromMetrics();
		return;
	}
	FString Digest;
	Error += FProjectSha256::HashFile(Destination, Digest)
		? FString::Printf(TEXT(" Rejected image=\"%s\" SHA-256=%s."), *Destination, *Digest)
		: TEXT(" Rejected image could not be hashed.");
	Finish(TEXT("rejected"), TEXT("playable_tour_screenshot_invalid"), Error + TourCaptureIdentity);
}

void FProjectWorldProductPerformanceGate::RestoreTourView()
{
	if (!TourView.IsValid()) return;
	if (auto* Player = PlayerController.Get(); Player && Player->GetViewTarget() == TourView.Get())
	{
		Player->SetViewTarget(PriorViewTarget.IsValid() ? PriorViewTarget.Get() : Player->GetPawn());
	}
	TourView->Destroy();
	TourView.Reset();
}
