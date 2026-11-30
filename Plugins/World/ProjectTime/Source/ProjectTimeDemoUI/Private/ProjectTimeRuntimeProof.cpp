#include "ProjectTimeRuntimeProof.h"

#if !UE_BUILD_SHIPPING
#include "ProjectTimeSubsystem.h"
#include "ProjectTimeWorldContextComponent.h"
#include "ProjectTimeDemoUISubsystem.h"
#include "ProjectTimeDemoWidget.h"
#include "ProjectTimeDemoViewModel.h"
#include "ProjectServiceLocator.h"
#include "Services/ILoadingService.h"
#include "Experience/ProjectExperienceRegistry.h"
#include "Experience/ProjectExperienceDescriptorBase.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "ChartCreation.h"
#include "ContentStreaming.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformProperties.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogProjectTimeRuntimeProof, Log, All);

namespace
{
	enum class ERefusal { None, NormalMode, CorruptContext, AbsentContext, DuplicateContext, MissingUi };
	const double MaxPreviewCycleSeconds = FTimespan::FromDays(1).GetTotalSeconds() / FProjectTimeClock::MaxPreviewRate;
	constexpr int32 TransitionCaptureCount = 6;

	template<typename WidgetType>
	WidgetType* FindVisibleWidget(UWorld& World)
	{
		TArray<UUserWidget*> Widgets;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&World, Widgets, WidgetType::StaticClass(), false);
		for (UUserWidget* Widget : Widgets)
			if (Widget->GetClass() == WidgetType::StaticClass() && Widget->IsInViewport() && Widget->IsVisible())
				return Cast<WidgetType>(Widget);
		return nullptr;
	}

	class FProof final : public IPerformanceDataConsumer, public TSharedFromThis<FProof>
	{
	public:
		FString Root;
		FDateTime Noon, Dusk;
		TOptional<FDateTime> PreviewNight;
		int32 Phase = -1;
		double Started = FPlatformTime::Seconds(), PhaseStarted = 0;
		bool bCapturePending = false;
		bool bCaptureResolutionRequested = false;
		bool bHudCaptureRequested = false;
		double TourRate = -1;
		ERefusal Refusal = ERefusal::None;
		bool bSkyView = false;
		bool bLiveTour = false;
		bool bContextFaultApplied = false;
		FString ExpectedMap;
		uint64 ResetFrame = 0;
		int32 TransitionCaptures = 0;
		int32 PreviewSeekCaptures = 0;
		FString Samples = TEXT("phase,frame,frame_ms,game_ms,render_ms,gpu_ms,rhi_ms\n");
		TWeakObjectPtr<UProjectTimeSubsystem> Time;
		TWeakObjectPtr<UProjectTimeDemoUISubsystem> Controls;

		bool ExpectsContextRefusal() const
		{
			return Refusal == ERefusal::CorruptContext || Refusal == ERefusal::AbsentContext ||
				Refusal == ERefusal::DuplicateContext;
		}

		void ChangeLoadedContext(const FActorsInitializedParams& Params)
		{
			UWorld* World = Params.World;
			if (!World || World->GetOutermost()->GetName() != ExpectedMap) return;
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (auto* Context = It->FindComponentByClass<UProjectTimeWorldContextComponent>();
					Context && Context->IsValidContext())
				{
					AActor* Owner = *It;
					if (Refusal == ERefusal::AbsentContext)
					{
						Context->DestroyComponent();
						bContextFaultApplied = !Owner->FindComponentByClass<UProjectTimeWorldContextComponent>();
					}
					else if (Refusal == ERefusal::DuplicateContext)
					{
						auto* Duplicate = DuplicateObject<UProjectTimeWorldContextComponent>(Context, Owner);
						Owner->AddInstanceComponent(Duplicate);
						Duplicate->RegisterComponent();
						bContextFaultApplied = Duplicate->IsRegistered() && Duplicate->IsValidContext();
					}
					else
					{
						Context->ProfileHash.Reset();
						bContextFaultApplied = !Context->IsValidContext();
					}
					break;
				}
			}
		}

		bool CheckRefusal(UWorld& World, UProjectTimeSubsystem& Provider, APlayerController& Player)
		{
			const auto Loading = FProjectServiceLocator::Resolve<ILoadingService>();
			FName Name;
			const UWorld* Arrived = nullptr;
			if (!Loading || Loading->IsLoadInProgress() || !Loading->TryGetLoadedExperienceContext(Name, Arrived) || Arrived != &World)
				return true;
			FProjectTimeSnapshot Snapshot;
			const bool bLive = Provider.TryReadTime(Snapshot) && !Snapshot.bDemo;
			if (!FPlatformProperties::RequiresCookedData() || bLive == ExpectsContextRefusal() ||
				(ExpectsContextRefusal() && !bContextFaultApplied))
				return Finish(TEXT("negative-control-precondition-failed"));

			auto* Descriptor = UProjectExperienceRegistry::Get()->FindDescriptor(Name);
			if (!Descriptor || !Descriptor->AllowEnvironmentalTimeControls)
				return Finish(TEXT("negative-control-experience-not-admitted"));
			if (Refusal == ERefusal::NormalMode) Descriptor->AllowEnvironmentalTimeControls = false;

			Controls = Player.GetLocalPlayer()->GetSubsystem<UProjectTimeDemoUISubsystem>();
			if (!Controls.IsValid()) return Finish(TEXT("client-ui-subsystem-absent"));
			Controls->Toggle();
			const bool bUiVisible = FindVisibleWidget<UProjectTimeDemoWidget>(World) ||
				FindVisibleWidget<UProjectTimeDemoHintWidget>(World);
			const bool bDenied = !Provider.CanControlTime() && !Provider.SeekUtc(Noon) && !Provider.SetRate(60);
			const bool bExpected = Refusal == ERefusal::MissingUi ? Provider.CanControlTime() : bDenied;
			FProjectTimeSnapshot After;
			const bool bStillLive = Provider.TryReadTime(After) && !After.bDemo;
			if (Refusal == ERefusal::NormalMode) Descriptor->AllowEnvironmentalTimeControls = true;
			if (bUiVisible || !bExpected || bStillLive != bLive || World.IsPaused())
				return Finish(TEXT("cooked-refusal-contract-failed"));
			return Finish();
		}

		const TCHAR* CheckReopen(UWorld& World, UProjectTimeSubsystem& Provider)
		{
			Controls->Toggle();
			auto* Panel = FindVisibleWidget<UProjectTimeDemoWidget>(World);
			if (!Panel || FindVisibleWidget<UProjectTimeDemoHintWidget>(World)) return TEXT("cooked-panel-visibility-invalid");
			auto* Model = Cast<UProjectTimeDemoViewModel>(Panel->GetViewModel());
			auto* Offset = Cast<USlider>(Panel->GetWidgetFromName(TEXT("OffsetSlider")));
			auto* Rate = Cast<USlider>(Panel->GetWidgetFromName(TEXT("RateSlider")));
			if (!Model || !Offset || !Rate)
				return TEXT("cooked-widget-contract-incomplete");
			constexpr float PreviewOffset = -3.5f;
			Offset->OnMouseCaptureBegin.Broadcast();
			Offset->OnValueChanged.Broadcast(PreviewOffset);
			Offset->OnMouseCaptureEnd.Broadcast();
			FProjectTimeSnapshot Paused;
			if (!Provider.TryReadTime(Paused) || !Paused.bDemo || Paused.Rate != 0.0)
				return TEXT("cooked-ui-scrub-failed");
			Controls->Close();
			auto* Hud = FindVisibleWidget<UProjectTimeDemoHintWidget>(World);
			auto* HudClock = Hud ? Cast<UTextBlock>(Hud->GetWidgetFromName(TEXT("TimeLabel"))) : nullptr;
			auto* HudSpeed = Hud ? Cast<UTextBlock>(Hud->GetWidgetFromName(TEXT("SpeedLabel"))) : nullptr;
			if (!HudClock || !HudSpeed || FindVisibleWidget<UProjectTimeDemoWidget>(World) ||
				!HudClock->GetText().EqualTo(Model->GetDateText()) || !HudSpeed->GetText().EqualTo(Model->GetSpeedText()))
				return TEXT("cooked-hud-preview-state-missing");

			Controls->Toggle();
			Panel = FindVisibleWidget<UProjectTimeDemoWidget>(World);
			Offset = Panel ? Cast<USlider>(Panel->GetWidgetFromName(TEXT("OffsetSlider"))) : nullptr;
			Rate = Panel ? Cast<USlider>(Panel->GetWidgetFromName(TEXT("RateSlider"))) : nullptr;
			FProjectTimeSnapshot Reopened;
			if (!Offset || !Rate || Offset->GetValue() != PreviewOffset || Rate->GetValue() != 0 ||
				!Provider.TryReadTime(Reopened) || Reopened.Utc != Paused.Utc)
				return TEXT("cooked-preview-state-lost-on-reopen");
			Rate->OnValueChanged.Broadcast(Rate->GetMaxValue());
			if (!Provider.TryReadTime(Reopened) || Reopened.Rate != FProjectTimeClock::MaxPreviewRate || World.IsPaused())
				return TEXT("cooked-ui-rate-command-failed");
			Controls->Close();
			Controls->Toggle();
			Panel = FindVisibleWidget<UProjectTimeDemoWidget>(World);
			Offset = Panel ? Cast<USlider>(Panel->GetWidgetFromName(TEXT("OffsetSlider"))) : nullptr;
			Rate = Panel ? Cast<USlider>(Panel->GetWidgetFromName(TEXT("RateSlider"))) : nullptr;
			auto* Reset = Panel ? Cast<UButton>(Panel->GetWidgetFromName(TEXT("ResetButton"))) : nullptr;
			if (!Offset || !Rate || !Reset || Offset->GetValue() != PreviewOffset ||
				Rate->GetValue() != Rate->GetMaxValue())
				return TEXT("cooked-running-preview-state-lost-on-reopen");
			Rate->OnValueChanged.Broadcast(0.5f);
			if (!Provider.TryReadTime(Reopened) || Reopened.Rate <= 1.0 || Reopened.Rate >= 240.0 ||
				!FMath::IsNearlyEqual(Rate->GetValue(), 0.5f))
				return TEXT("cooked-ui-slower-preview-failed");
			Reset->OnClicked.Broadcast();
			if (Offset->GetValue() != 0 || !Provider.TryReadTime(Reopened) || Reopened.bDemo || Reopened.Rate != 1.0)
				return TEXT("cooked-pc-sync-did-not-reset-preview");
			return nullptr;
		}

		virtual void StartCharting() override {}
		virtual void StopCharting() override {}
		virtual void ProcessFrame(const FFrameData& Frame) override
		{
			Samples += FString::Printf(TEXT("%d,%llu,%.6f,%.6f,%.6f,%.6f,%.6f\n"), Phase, GFrameCounter,
				Frame.TrueDeltaSeconds * 1000, Frame.GameThreadTimeSeconds * 1000,
				Frame.RenderThreadTimeSeconds * 1000, Frame.GPUTimeSeconds * 1000, Frame.RHIThreadTimeSeconds * 1000);
		}
		bool Finish(const TCHAR* Error = nullptr)
		{
			if (Controls.IsValid()) Controls->Close();
			if (Time.IsValid()) Time->ResetToPcTime();
			FFileHelper::SaveStringToFile(Samples, *(Root / TEXT("timings.csv")));
			const FString Result = Error ? FString::Printf(TEXT("status=rejected\nreason=%s\n"), Error) : TEXT("status=accepted\n");
			FFileHelper::SaveStringToFile(Result, *(Root / TEXT("result.txt")));
			FPlatformMisc::RequestExitWithStatus(false, Error ? 1 : 0);
			return false;
		}
		bool SeekPhase()
		{
			const int32 Hours[] = {-6, 0, 6, 12};
			PhaseStarted = FPlatformTime::Seconds();
			FDateTime Target = Phase == 2 ? Dusk : Noon + FTimespan::FromHours(Phase < 4 ? Hours[Phase] : 0);
			if (Phase == 2 && PreviewNight.IsSet()) Target = Noon;
			if (Phase == 3 && PreviewNight.IsSet()) Target = PreviewNight.GetValue();
			if (!Time->SeekUtc(Target)) return false;
			if (Phase == 3 && PreviewNight.IsSet())
			{
				FProjectTimeSnapshot Applied;
				return Time->TryReadTime(Applied) && Applied.Utc == Target && Applied.Rate == 0;
			}
			const TCHAR* CivilHours[] = {TEXT("06:00:00"), TEXT("12:00:00"), TEXT("18:00:00"), TEXT("00:00:00")};
			return Phase == 2 || Time->GetLocalTimeText().ToString().Contains(CivilHours[Phase < 4 ? Phase : 1]);
		}
		bool Tick(float)
		{
			// The existing product-route gate owns traversal completion and timeout.
			if (Phase == 99) return true;
			const double Now = FPlatformTime::Seconds();
			if (Now - Started > 300) return Finish(TEXT("ready-or-capture-timeout"));
			UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
			if (!World) return true;
			if (Phase < 0)
			{
				auto* Provider = World->GetSubsystem<UProjectTimeSubsystem>();
				auto* Player = World->GetFirstPlayerController();
				if (Refusal != ERefusal::None)
				{
					if (World->GetOutermost()->GetName() != ExpectedMap || !Provider || !Player ||
						!Player->GetPawn() || !Player->GetLocalPlayer()) return true;
					return CheckRefusal(*World, *Provider, *Player);
				}
				if (!Provider || !Provider->CanControlTime() || !Player || !Player->GetPawn() || !Player->GetLocalPlayer()) return true;
				FProjectTimeSnapshot Snapshot;
				if (!Provider->TryReadTime(Snapshot) || Snapshot.bDemo ||
					FMath::Abs((Snapshot.Utc - FDateTime::UtcNow()).GetTotalSeconds()) > 5) return Finish(TEXT("default-not-pc-live"));
				Time = Provider;
				if (bSkyView)
				{
					FRotator Look = Player->GetControlRotation();
					Look.Pitch = 55;
					Player->SetControlRotation(Look);
				}
				if (TourRate >= 0 || bLiveTour)
				{
					if (!bLiveTour && (!Provider->SeekUtc(Noon) || !Provider->SetRate(TourRate)))
						return Finish(TEXT("tour-time-refused"));
					FFileHelper::SaveStringToFile(FString::Printf(TEXT("utc=%s\nrate=%.3f\n"),
						*(bLiveTour ? Snapshot.Utc : Noon).ToIso8601(), bLiveTour ? Snapshot.Rate : TourRate), *(Root / TEXT("tour-clock.txt")));
					Phase = 99;
					return true;
				}
				// Traversal has its own envelope owner; UI capture waits for realized size.
				if (!GEngine->GameViewport->Viewport) return true;
				if (!bCaptureResolutionRequested)
				{
					// Save-load graphics settings can override the startup command line.
					bCaptureResolutionRequested = true;
					FSystemResolution::RequestResolutionChange(2560, 1440, EWindowMode::Windowed);
					return true;
				}
				const auto Size = GEngine->GameViewport->Viewport->GetSizeXY();
				if (Size != FIntPoint(2560, 1440)) return true;
				if (!bHudCaptureRequested)
				{
					auto* Hud = FindVisibleWidget<UProjectTimeDemoHintWidget>(*World);
					if (!Hud) return true;
					auto* Clock = Cast<UTextBlock>(Hud->GetWidgetFromName(TEXT("TimeLabel")));
					auto* Position = Cast<UTextBlock>(Hud->GetWidgetFromName(TEXT("LocationLabel")));
					auto* Speed = Cast<UTextBlock>(Hud->GetWidgetFromName(TEXT("SpeedLabel")));
					auto* Hint = Hud->GetWidgetFromName(TEXT("OpenHint"));
					auto* Editor = Hud->GetWidgetFromName(TEXT("EditorControls"));
					if (!Clock || Clock->GetText().IsEmpty() || !Position || Position->GetText().IsEmpty() ||
						!Speed || !Speed->GetText().ToString().Contains(TEXT("1")) ||
						!Hint || !Hint->IsVisible() || !Editor || Editor->IsVisible())
						return Finish(TEXT("cooked-live-readout-incomplete"));
					FFileHelper::SaveStringToFile(Clock->GetText().ToString(), *(Root / TEXT("civil-label.txt")));
					FScreenshotRequest::RequestScreenshot(Root / TEXT("daylight-hud.png"), true, false);
					bHudCaptureRequested = true;
					return true;
				}
				if (FScreenshotRequest::IsScreenshotRequested()) return true;
				if (IFileManager::Get().FileSize(*(Root / TEXT("daylight-hud.png"))) <= 0)
					return Finish(TEXT("cooked-live-readout-not-written"));
				FFileHelper::SaveStringToFile(FString::Printf(TEXT("world=%s\nwidth=%d\nheight=%d\n"),
					*World->GetOutermost()->GetName(), Size.X, Size.Y), *(Root / TEXT("envelope.txt")));
				GEngine->AddPerformanceDataConsumer(AsShared());
				Controls = Player->GetLocalPlayer()->GetSubsystem<UProjectTimeDemoUISubsystem>();
				if (!Controls.IsValid()) return Finish(TEXT("client-ui-subsystem-absent"));
				if (const TCHAR* Error = CheckReopen(*World, *Provider)) return Finish(Error);
				Phase = 0;
				if (!SeekPhase()) return Finish(TEXT("initial-seek-refused"));
				return true;
			}
			if (Time->GetWorld() != World) return Finish(TEXT("world-changed-during-proof"));
			if (bCapturePending)
			{
				if (FScreenshotRequest::IsScreenshotRequested()) return true;
				if (IFileManager::Get().FileSize(*(Root / FString::Printf(TEXT("phase-%d.png"), Phase))) <= 0)
					return Finish(TEXT("screenshot-not-written"));
				Controls->Close();
				bCapturePending = false;
				++Phase;
				if (!SeekPhase()) return Finish(TEXT("phase-seek-refused"));
				return true;
			}
			if (Phase == 7)
			{
				if (GFrameCounter - ResetFrame < 10) return true;
				const auto Loading = FProjectServiceLocator::Resolve<ILoadingService>();
				FName Name; const UWorld* Loaded = nullptr;
				if (!Loading || !Loading->TryGetLoadedExperienceContext(Name, Loaded) || Loaded != World)
					return Finish(TEXT("confirmed-cooked-experience-absent"));
				auto* Descriptor = UProjectExperienceRegistry::Get()->FindDescriptor(Name);
				if (!Descriptor) return Finish(TEXT("resolved-experience-absent"));
				const bool Previous = Descriptor->AllowEnvironmentalTimeControls;
				Descriptor->AllowEnvironmentalTimeControls = false;
				const bool bRefused = !Time->SeekUtc(Noon) && !Time->SetRate(60);
				FProjectTimeSnapshot Value;
				const bool bLive = Time->TryReadTime(Value) && !Value.bDemo;
				Descriptor->AllowEnvironmentalTimeControls = Previous;
				if (!bRefused || !bLive) return Finish(TEXT("cooked-policy-revocation-failed"));
				return Finish();
			}
			if (FScreenshotRequest::IsScreenshotRequested()) return true;
			constexpr double PreviewCaptureSeconds[] = {1.0, 3.0, 7.0};
			if (Phase == 3 && PreviewNight.IsSet() && PreviewSeekCaptures < UE_ARRAY_COUNT(PreviewCaptureSeconds) &&
				Now - PhaseStarted >= PreviewCaptureSeconds[PreviewSeekCaptures])
			{
				UE_LOG(LogProjectTimeRuntimeProof, Display, TEXT("Preview seek capture=%d elapsed=%.3f frame=%llu"),
					PreviewSeekCaptures, Now - PhaseStarted, GFrameCounter);
				FScreenshotRequest::RequestScreenshot(Root / FString::Printf(TEXT("preview-seek-%d.png"), PreviewSeekCaptures++), false, false);
				return true;
			}
			if (Phase == 6 && TransitionCaptures < TransitionCaptureCount &&
				Now - PhaseStarted >= MaxPreviewCycleSeconds * (TransitionCaptures + 1) / TransitionCaptureCount)
			{
				UE_LOG(LogProjectTimeRuntimeProof, Display, TEXT("Transition capture=%d frame=%llu"), TransitionCaptures, GFrameCounter);
				FScreenshotRequest::RequestScreenshot(Root / FString::Printf(TEXT("transition-%d.png"), TransitionCaptures++), false, false);
				return true;
			}
			if (Now - PhaseStarted < (Phase == 6 ? MaxPreviewCycleSeconds : 20.0)) return true;
			if (Phase < 4)
			{
				if (IStreamingManager::Get().GetNumWantingResources() > 0 || IsAsyncLoading()) return true;
				FScreenshotRequest::RequestScreenshot(Root / FString::Printf(TEXT("phase-%d.png"), Phase), Phase == 0, false);
				bCapturePending = true;
				return true;
			}
			if (Phase < 6)
			{
				++Phase;
				if (Phase == 6 && !Time->SeekUtc(Dusk - FTimespan::FromMinutes(10))) return Finish(TEXT("sunset-seek-refused"));
				if (!Time->SetRate(Phase == 5 ? 1 : FProjectTimeClock::MaxPreviewRate)) return Finish(TEXT("cadence-resume-failed"));
				PhaseStarted = FPlatformTime::Seconds();
				return true;
			}
			FProjectTimeSnapshot CycleEnd;
			const FDateTime CycleStart = Dusk - FTimespan::FromMinutes(10);
			if (!Time->TryReadTime(CycleEnd) || CycleEnd.Rate != FProjectTimeClock::MaxPreviewRate ||
				CycleEnd.Utc - CycleStart < FTimespan::FromDays(1))
				return Finish(TEXT("max-preview-cycle-incomplete"));
			UE_LOG(LogProjectTimeRuntimeProof, Display, TEXT("Full daylight cycle elapsed=%.3fs start=%s end=%s rate=%.0f"),
				Now - PhaseStarted, *CycleStart.ToIso8601(), *CycleEnd.Utc.ToIso8601(), CycleEnd.Rate);
			if (!Time->ResetToPcTime()) return Finish(TEXT("reset-refused"));
			FProjectTimeSnapshot Value;
			if (!Time->TryReadTime(Value) || Value.bDemo) return Finish(TEXT("reset-not-live"));
			Phase = 7; ResetFrame = GFrameCounter;
			return true;
		}
	};
	TSharedPtr<FProof> Proof;
	FTSTicker::FDelegateHandle ProofTicker;
	FDelegateHandle ContextFault;
}
#endif

void ProjectTimeRuntimeProof::Start()
{
#if !UE_BUILD_SHIPPING
	if (GIsEditor || IsRunningDedicatedServer() || IsRunningCommandlet()) return;
	FString Root, Utc;
	if (!FParse::Value(FCommandLine::Get(), TEXT("ProjectTimeRuntimeProofRoot="), Root)) return;
	FPaths::NormalizeDirectoryName(Root);
	Root = FPaths::ConvertRelativePathToFull(Root);
	if (!Root.Contains(TEXT("/tmp/world/")) || Root.Contains(TEXT("/../")) ||
		!FParse::Value(FCommandLine::Get(), TEXT("ProjectTimeRuntimeProofNoonUtc="), Utc)) return;
	FDateTime Noon;
	if (!FDateTime::ParseIso8601(*Utc, Noon)) return;
	if (Noon.GetTicks() < FTimespan::FromHours(6).GetTicks() ||
		FDateTime::MaxValue().GetTicks() - Noon.GetTicks() < FTimespan::FromHours(12).GetTicks()) return;
	FDateTime Dusk = Noon + FTimespan::FromHours(6);
	FDateTime PreviewNight;
	FString PreviewNightText;
	const bool bPreviewSeek = FParse::Value(FCommandLine::Get(), TEXT("ProjectTimeRuntimeProofPreviewNightUtc="), PreviewNightText);
	if (bPreviewSeek && !FDateTime::ParseIso8601(*PreviewNightText, PreviewNight)) return;
	FString DuskText;
	if (FParse::Value(FCommandLine::Get(), TEXT("ProjectTimeRuntimeProofDuskUtc="), DuskText) &&
		!FDateTime::ParseIso8601(*DuskText, Dusk)) return;
	IFileManager::Get().MakeDirectory(*Root, true);
	Proof = MakeShared<FProof>();
	Proof->Root = Root; Proof->Noon = Noon; Proof->Dusk = Dusk;
	if (bPreviewSeek) Proof->PreviewNight = PreviewNight;
	Proof->bSkyView = FParse::Param(FCommandLine::Get(), TEXT("ProjectTimeRuntimeProofSkyView"));
	Proof->bLiveTour = FParse::Param(FCommandLine::Get(), TEXT("ProjectTimeRuntimeProofLiveTour"));
	FString Refusal;
	if (FParse::Value(FCommandLine::Get(), TEXT("ProjectTimeRuntimeProofCase="), Refusal))
	{
		if (Refusal == TEXT("normal")) Proof->Refusal = ERefusal::NormalMode;
		else if (Refusal == TEXT("corrupt")) Proof->Refusal = ERefusal::CorruptContext;
		else if (Refusal == TEXT("absent")) Proof->Refusal = ERefusal::AbsentContext;
		else if (Refusal == TEXT("duplicate")) Proof->Refusal = ERefusal::DuplicateContext;
		else if (Refusal == TEXT("missing-ui")) Proof->Refusal = ERefusal::MissingUi;
		else return;
		if (!FParse::Value(FCommandLine::Get(), TEXT("ProjectTimeRuntimeProofMap="), Proof->ExpectedMap) ||
			!Proof->ExpectedMap.StartsWith(TEXT("/ProjectWorldData/Generated/"))) return;
		if (Proof->ExpectsContextRefusal())
			ContextFault = FWorldDelegates::OnWorldInitializedActors.AddSP(Proof.ToSharedRef(), &FProof::ChangeLoadedContext);
	}
	FParse::Value(FCommandLine::Get(), TEXT("ProjectTimeRuntimeTourRate="), Proof->TourRate);
	ProofTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateSP(Proof.ToSharedRef(), &FProof::Tick));
#endif
}

void ProjectTimeRuntimeProof::Stop()
{
#if !UE_BUILD_SHIPPING
	FTSTicker::GetCoreTicker().RemoveTicker(ProofTicker);
	FWorldDelegates::OnWorldInitializedActors.Remove(ContextFault);
	if (Proof && GEngine) GEngine->RemovePerformanceDataConsumer(Proof);
	Proof.Reset();
#endif
}
