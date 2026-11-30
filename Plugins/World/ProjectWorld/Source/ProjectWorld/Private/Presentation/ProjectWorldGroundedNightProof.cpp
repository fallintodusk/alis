// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#if UE_BUILD_DEVELOPMENT
#include "ProjectWorldGroundedNightProof.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/PostProcessVolume.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProperties.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Presentation/ProjectWorldScreenshotValidation.h"
#include "ProjectLightComponent.h"
#include "ProjectTimeSubsystem.h"
#include "Scalability.h"
#include "SceneView.h"
#include "UnrealClient.h"

bool ProjectWorldGroundedNightProof::WriteTourComparisonReceipt(const FString& Image, const FString& Report, FString& OutError)
{
	const bool bAccepted = ProjectWorldScreenshotValidation::ValidateFile(Image, OutError);
	const FString Result = FString::Printf(TEXT("accepted=%d\n%s\n"), bAccepted, *OutError);
	if (!FFileHelper::SaveStringToFile(Result, *Report))
	{
		OutError = TEXT("tour-comparison-write-failed");
		return false;
	}
	return bAccepted;
}

namespace
{
	struct FGroundedNightProof
	{
		enum class EExposureStep { Settle, Raise, HoldSky, Lower, SampleStreet };
		FString Root, Map;
		FDateTime Midnight;
		FVector RoadPose;
		double Started = FPlatformTime::Seconds();
		double PhaseStarted = 0;
		int32 Phase = 0;
		bool bRequested = false;
		bool bConfiguredViewport = false;
		float SkyIntensity = 0, FillIntensity = 0;
		TWeakObjectPtr<UProjectTimeSubsystem> Time;
		TWeakObjectPtr<UProjectLightComponent> Light;
		FString Support;
		TOptional<FVector> TourCamera;
		TWeakObjectPtr<ACameraActor> ElevatedView;
		bool bCompareExposure = false;
		bool bExposureConfigured = false;
		bool bOriginalSpeedOverride = false;
		float OriginalSpeed = 0;
		int32 ExposureArm = 0, ExposureSample = 0;
		EExposureStep ExposureStep = EExposureStep::Settle;
		FString PendingExposureImage;
		FString ExposureRows = TEXT("speed_down,checkpoint,seconds,exposure_scale,scene_luminance,fill_lux,pitch\n");

		const TCHAR* CaptureExposure(UWorld& World, APlayerController& Player, FViewport& Viewport,
			const TCHAR* Checkpoint, double Elapsed)
		{
			FSceneViewFamilyContext Family(FSceneViewFamily::ConstructionValues(&Viewport, World.Scene,
				GEngine->GameViewport->EngineShowFlags).SetRealtimeUpdate(true));
			FVector Location;
			FRotator Rotation;
			const auto* View = Player.GetLocalPlayer()->CalcSceneView(&Family, Location, Rotation, &Viewport);
			const float Speed = ExposureArm == 0 ? 1.0f : 4.0f;
			if (!View || View->FinalPostProcessSettings.AutoExposureMethod != AEM_Histogram ||
				!FMath::IsNearlyEqual(View->FinalPostProcessSettings.AutoExposureSpeedDown, Speed))
				return TEXT("unexpected-effective-exposure-policy");
			FProjectTimeSnapshot Clock;
			if (!Time->TryReadTime(Clock) || !Clock.bDemo || Clock.Rate != 0 || Clock.Utc != Midnight)
				return TEXT("exposure-clock-not-held");
			ExposureRows += FString::Printf(TEXT("%.0f,%s,%.3f,%.8f,%.8f,%.4f,%.3f\n"), Speed, Checkpoint, Elapsed,
				View->GetLastEyeAdaptationExposure(), View->GetLastAverageSceneLuminance(), Light->Bindings.NightFill->Intensity,
				Rotation.Pitch);
			PendingExposureImage = Root / FString::Printf(TEXT("speed-%.0f-%s.png"), Speed, Checkpoint);
			FScreenshotRequest::RequestScreenshot(PendingExposureImage, false, false);
			return nullptr;
		}

		bool CompareExposure(UWorld& World, APlayerController& Player, FViewport& Viewport, double Now)
		{
			constexpr float StreetPitch = -24.0f, SkyPitch = 65.0f;
			constexpr double PanSeconds = 0.55;
			constexpr double StreetSamples[] = {0.2, 0.7, 1.4, 2.5, 4.0, 6.0, 8.0};
			auto& Post = Light->Bindings.PostProcess->Settings;
			if (!bExposureConfigured)
			{
				if (Now - PhaseStarted < 18.0) return true;
				bExposureConfigured = true;
				bOriginalSpeedOverride = Post.bOverride_AutoExposureSpeedDown;
				OriginalSpeed = Post.AutoExposureSpeedDown;
				Post.bOverride_AutoExposureSpeedDown = true;
				Post.AutoExposureSpeedDown = 1.0f;
				Player.SetControlRotation(FRotator(StreetPitch, RoadPose.Z, 0));
				PhaseStarted = Now;
				return true;
			}
			if (!PendingExposureImage.IsEmpty())
			{
				if (FScreenshotRequest::IsScreenshotRequested()) return true;
				if (IFileManager::Get().FileSize(*PendingExposureImage) <= 0) return Finish(TEXT("missing-exposure-capture"));
				PendingExposureImage.Reset();
			}
			const double Elapsed = Now - PhaseStarted;
			if (ExposureStep == EExposureStep::Settle || ExposureStep == EExposureStep::HoldSky)
			{
				const bool bAtStreet = ExposureStep == EExposureStep::Settle;
				if (Elapsed < (bAtStreet ? 8.0 : 5.0)) return true;
				if (const TCHAR* Error = CaptureExposure(World, Player, Viewport, bAtStreet ? TEXT("street") : TEXT("sky"), Elapsed))
					return Finish(Error);
				ExposureStep = bAtStreet ? EExposureStep::Raise : EExposureStep::Lower;
				PhaseStarted = Now;
				return true;
			}
			if (ExposureStep == EExposureStep::Raise || ExposureStep == EExposureStep::Lower)
			{
				const bool bRaise = ExposureStep == EExposureStep::Raise;
				const double Alpha = FMath::Min(1.0, Elapsed / PanSeconds);
				Player.SetControlRotation(FRotator(
					FMath::Lerp(bRaise ? StreetPitch : SkyPitch, bRaise ? SkyPitch : StreetPitch, Alpha), RoadPose.Z, 0));
				if (Alpha < 1.0) return true;
				ExposureStep = bRaise ? EExposureStep::HoldSky : EExposureStep::SampleStreet;
				PhaseStarted = Now;
				return true;
			}
			if (ExposureSample < UE_ARRAY_COUNT(StreetSamples))
			{
				if (Elapsed < StreetSamples[ExposureSample]) return true;
				if (const TCHAR* Error = CaptureExposure(World, Player, Viewport,
					*FString::Printf(TEXT("return-%d"), ExposureSample++), Elapsed))
					return Finish(Error);
				return true;
			}
			if (++ExposureArm == 2) return Finish();
			Post.AutoExposureSpeedDown = 4.0f;
			ExposureStep = EExposureStep::Settle;
			ExposureSample = 0;
			PhaseStarted = Now;
			return true;
		}

		bool CompareTourCamera(UWorld& World, APlayerController& Player, double Now)
		{
			if (!ElevatedView.IsValid())
			{
				FActorSpawnParameters Parameters;
				Parameters.ObjectFlags |= RF_Transient;
				ElevatedView = World.SpawnActor<ACameraActor>(TourCamera.GetValue(), FRotator(-27.9383527296, 45, 0), Parameters);
				if (!ElevatedView.IsValid()) return Finish(TEXT("elevated-camera-unavailable"));
				ElevatedView->GetCameraComponent()->SetFieldOfView(70);
				Player.SetViewTarget(ElevatedView.Get());
				PhaseStarted = Now;
				return true;
			}
			const FString Image = Root / TEXT("tour-main-viewport.png");
			if (!bRequested)
			{
				FVector Location;
				FRotator Rotation;
				Player.GetPlayerViewPoint(Location, Rotation);
				if (Player.GetViewTarget() != ElevatedView.Get() || !Location.Equals(TourCamera.GetValue(), 1))
					return Finish(TEXT("elevated-viewport-camera-mismatch"));
				FScreenshotRequest::RequestScreenshot(Image, false, false);
				bRequested = true;
				return true;
			}
			if (FScreenshotRequest::IsScreenshotRequested()) return true;
			Player.SetViewTarget(Player.GetPawn());
			ElevatedView->Destroy();
			if (IFileManager::Get().FileSize(*Image) <= 0) return Finish(TEXT("elevated-viewport-capture-missing"));
			FString Error;
			const bool bAccepted = ProjectWorldGroundedNightProof::WriteTourComparisonReceipt(
				Image, Root / TEXT("tour-main-viewport.txt"), Error);
			return Finish(bAccepted ? nullptr : *Error);
		}

		bool Finish(const TCHAR* Error = nullptr)
		{
			if (Light.IsValid())
			{
				if (bExposureConfigured)
				{
					auto& Post = Light->Bindings.PostProcess->Settings;
					Post.bOverride_AutoExposureSpeedDown = bOriginalSpeedOverride;
					Post.AutoExposureSpeedDown = OriginalSpeed;
					if (!FFileHelper::SaveStringToFile(ExposureRows, *(Root / TEXT("exposure.csv"))) && !Error)
						Error = TEXT("exposure-readback-write-failed");
				}
				Light->Bindings.SkyLight->SetIntensity(SkyIntensity);
				Light->Bindings.NightFill->SetIntensity(FillIntensity);
			}
			if (Time.IsValid()) Time->ResetToPcTime();
			const FString Result = Error ? FString::Printf(TEXT("status=rejected\nreason=%s\n"), Error) : TEXT("status=accepted\n");
			const bool bWrote = FFileHelper::SaveStringToFile(Result, *(Root / TEXT("result.txt")));
			FPlatformMisc::RequestExitWithStatus(false, Error || !bWrote ? 1 : 0);
			return false;
		}

		bool Tick(float)
		{
			const double Now = FPlatformTime::Seconds();
			if (Now - Started > 200) return Finish(TEXT("timeout"));
			auto* ViewportClient = GEngine ? GEngine->GameViewport.Get() : nullptr;
			auto* World = ViewportClient ? ViewportClient->GetWorld() : nullptr;
			if (!World || World->GetOutermost()->GetName() != Map || !World->HasBegunPlay()) return true;
			if (!FPlatformProperties::RequiresCookedData() || World->GetNetMode() != NM_Standalone ||
				FCString::Strcmp(World->URL.GetOption(TEXT("ProjectLoadingRoute="), TEXT("")), TEXT("1")) != 0)
				return Finish(TEXT("cooked-loading-route-required"));
			auto* Viewport = ViewportClient->Viewport;
			auto* Player = World->GetFirstPlayerController();
			auto* Character = Player ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
			if (!Viewport || !Character || !Player->GetLocalPlayer()) return true;
			if (!bConfiguredViewport)
			{
				Scalability::FQualityLevels High;
				High.SetFromSingleQualityLevel(2);
				Scalability::SetQualityLevels(High, true);
				FSystemResolution::RequestResolutionChange(2560, 1440, EWindowMode::Windowed);
				bConfiguredViewport = true;
				return true;
			}
			if (Viewport->GetSizeXY() != FIntPoint(2560, 1440)) return true;
			if (!Time.IsValid())
			{
				auto* Provider = World->GetSubsystem<UProjectTimeSubsystem>();
				if (!Provider || !Provider->CanControlTime()) return true;
				const FVector Start(RoadPose.X, RoadPose.Y, Character->GetActorLocation().Z + 100000);
				FHitResult Hit;
				const FCollisionQueryParams Query(SCENE_QUERY_STAT(GroundedNightProof), false, Character);
				if (!World->LineTraceSingleByChannel(Hit, Start, Start - FVector(0, 0, 200000), ECC_Pawn, Query) ||
					!Hit.GetActor() || !Hit.GetActor()->ActorHasTag(TEXT("ProjectWorld.Road.v1"))) return true;
				UProjectLightComponent* Controller = nullptr;
				for (TActorIterator<AActor> It(World); It; ++It)
					if (auto* Candidate = It->FindComponentByClass<UProjectLightComponent>())
					{
						if (Controller) return Finish(TEXT("ambiguous-light"));
						Controller = Candidate;
					}
				if (!Controller || !Controller->GetApplyCount() || !Controller->Bindings.SkyLight || !Controller->Bindings.NightFill)
					return Finish(TEXT("runtime-light-binding-missing"));
				const FVector Position = Hit.ImpactPoint + FVector(0, 0, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5);
				if (!Character->TeleportTo(Position, FRotator(0, RoadPose.Z, 0)) || !Provider->SeekUtc(Midnight))
					return Finish(TEXT("placement-or-midnight-refused"));
				Character->GetCharacterMovement()->StopMovementImmediately();
				Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
				Player->SetControlRotation(FRotator(-5, RoadPose.Z, 0));
				Support = Hit.GetActor()->GetPathName();
				SkyIntensity = Controller->Bindings.SkyLight->Intensity;
				FillIntensity = Controller->Settings.NightFillLux;
				Light = Controller;
				Time = Provider;
				PhaseStarted = Now;
				return true;
			}
			if (!Light.IsValid()) return Finish(TEXT("runtime-light-binding-lost"));
			if (TourCamera.IsSet()) return Now - PhaseStarted < 20 || CompareTourCamera(*World, *Player, Now);
			if (bCompareExposure) return CompareExposure(*World, *Player, *Viewport, Now);
			auto* Sky = Light->Bindings.SkyLight.Get();
			auto* Fill = Light->Bindings.NightFill.Get();
			const FString Image = Root / FString::Printf(TEXT("phase-%d.png"), Phase);
			if (bRequested)
			{
				if (FScreenshotRequest::IsScreenshotRequested()) return true;
				if (IFileManager::Get().FileSize(*Image) <= 0) return Finish(TEXT("missing-capture"));
				if (++Phase == 3) return Finish();
				Sky->SetIntensity(Phase == 1 ? 0 : SkyIntensity);
				Fill->SetIntensity(Phase == 2 ? 0 : FillIntensity);
				bRequested = false;
				PhaseStarted = Now;
				return true;
			}
			if (Now - PhaseStarted < 20) return true;
			FProjectTimeSnapshot Clock;
			const auto* Movement = Character->GetCharacterMovement();
			if (!Time->TryReadTime(Clock) || !Clock.bDemo || Clock.Rate != 0 || Clock.Utc != Midnight ||
				!Movement->IsMovingOnGround() || !Movement->CurrentFloor.HitResult.GetActor() ||
				!Movement->CurrentFloor.HitResult.GetActor()->ActorHasTag(TEXT("ProjectWorld.Road.v1")))
				return Finish(TEXT("midnight-or-road-contact-not-proven"));
			FSceneViewFamilyContext Family(FSceneViewFamily::ConstructionValues(Viewport, World->Scene,
				ViewportClient->EngineShowFlags).SetRealtimeUpdate(true));
			FVector Location;
			FRotator Rotation;
			const auto* View = Player->GetLocalPlayer()->CalcSceneView(&Family, Location, Rotation, Viewport);
			if (!View) return Finish(TEXT("player-view-settings-missing"));
			const auto& Exposure = View->FinalPostProcessSettings;
			const FString Readback = FString::Printf(TEXT("utc=%s\nframe=%llu\nposition=%s\nrotation=%s\nroad=%s\n")
				TEXT("sky_source=%d\nsky_mobility=%d\nreal_time_capture=%d\nsky_intensity=%g\nfill_intensity=%g\n")
				TEXT("exposure_method=%d\nexposure_min=%g\nexposure_max=%g\nexposure_bias=%g\n"),
				*Clock.Utc.ToIso8601(), GFrameCounter, *Location.ToString(), *Rotation.ToString(), *Support,
				static_cast<int32>(Sky->SourceType), static_cast<int32>(Sky->Mobility), Sky->IsRealTimeCaptureEnabled(),
				Sky->Intensity, Fill->Intensity, static_cast<int32>(Exposure.AutoExposureMethod),
				Exposure.AutoExposureMinBrightness, Exposure.AutoExposureMaxBrightness, Exposure.AutoExposureBias);
			if (!FFileHelper::SaveStringToFile(Readback, *(FPaths::ChangeExtension(Image, TEXT("txt")))))
				return Finish(TEXT("readback-write-failed"));
			FScreenshotRequest::RequestScreenshot(Image, false, false);
			bRequested = true;
			return true;
		}
	};
}

FTSTicker::FDelegateHandle StartProjectWorldGroundedNightProof()
{
	auto Proof = MakeShared<FGroundedNightProof>();
	const TCHAR* Command = FCommandLine::Get();
	if (!FParse::Value(Command, TEXT("ProjectWorldNightProofRoot="), Proof->Root)) return {};
	FString Utc, Pose;
	if (FPaths::IsRelative(Proof->Root) || IFileManager::Get().DirectoryExists(*Proof->Root) ||
		!FParse::Value(Command, TEXT("ProjectWorldNightProofMap="), Proof->Map) ||
		!FParse::Value(Command, TEXT("ProjectWorldNightProofUtc="), Utc) || !FDateTime::ParseIso8601(*Utc, Proof->Midnight) ||
		!FParse::Value(Command, TEXT("ProjectWorldNightProofPose="), Pose) || !Proof->RoadPose.InitFromString(Pose) ||
		Proof->RoadPose.ContainsNaN() || !IFileManager::Get().MakeDirectory(*Proof->Root, true))
	{
		FPlatformMisc::RequestExitWithStatus(false, 1);
		return {};
	}
	FString Camera;
	Proof->bCompareExposure = FParse::Param(Command, TEXT("ProjectWorldNightProofCompareExposure"));
	if (FParse::Value(Command, TEXT("ProjectWorldNightProofTourCamera="), Camera))
	{
		FVector Position;
		if (Proof->bCompareExposure || !Position.InitFromString(Camera) || Position.ContainsNaN())
		{
			FPlatformMisc::RequestExitWithStatus(false, 1);
			return {};
		}
		Proof->TourCamera = Position;
	}
	return FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Proof](float Delta) { return Proof->Tick(Delta); }));
}
#endif
