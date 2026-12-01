// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "ProjectCinematicDaylightSetting.h"

#include "CinematicGameMode.h"
#include "Engine/World.h"
#include "MoviePipeline.h"
#include "MoviePipelineBlueprintLibrary.h"
#include "MoviePipelinePrimaryConfig.h"
#include "ProjectCinematic.h"
#include "ProjectTimeSubsystem.h"

double UProjectCinematicDaylightSetting::GetDaylightAdvance(int32 Frame, double Fps, double Rate, double Hold, double Duration)
{
	return FMath::Clamp(FMath::Max(Frame, 0) / Fps - Hold, 0.0, Duration) * Rate;
}

bool ACinematicGameMode::AllowsEnvironmentalTimeControl() const
{
	return (bRenderClockOwned && IsRenderSession()) || Super::AllowsEnvironmentalTimeControl();
}

void UProjectCinematicDaylightSetting::SetupForPipelineImpl(UMoviePipeline* Pipeline)
{
	UWorld* World = Pipeline->GetWorld();
	GameMode = World ? World->GetAuthGameMode<ACinematicGameMode>() : nullptr;
	FramesPerSecond = Pipeline->GetPipelinePrimaryConfig()->GetEffectiveFrameRate(Pipeline->GetTargetSequence()).AsDecimal();
	if (!GameMode.IsValid() || !GameMode->IsRenderSession() || !StartUtc.EndsWith(TEXT("Z")) ||
		!FDateTime::ParseIso8601(*StartUtc, Start) || !FMath::IsFinite(FramesPerSecond) || FramesPerSecond <= 0 ||
		!FMath::IsFinite(Rate) || Rate < 0 || Rate > FProjectTimeClock::MaxPreviewRate ||
		!FMath::IsFinite(AdvanceStartSeconds) || AdvanceStartSeconds < 0 ||
		!FMath::IsFinite(AdvanceDurationSeconds) || AdvanceDurationSeconds < 0 ||
		(Rate > 0 && AdvanceDurationSeconds <= 0) ||
		Rate * AdvanceDurationSeconds >= (FDateTime::MaxValue() - Start).GetTotalSeconds())
	{
		Reject(TEXT("invalid render session or daylight settings"));
		return;
	}
	GameMode->bRenderClockOwned = true;
	TickHandle = FWorldDelegates::OnWorldTickStart.AddUObject(this, &UProjectCinematicDaylightSetting::ApplyFrameTime);
}

void UProjectCinematicDaylightSetting::ApplyFrameTime(UWorld* World, ELevelTick, float)
{
	UMoviePipeline* Pipeline = GetPipeline();
	if (!Pipeline || World != Pipeline->GetWorld() ||
		UMoviePipelineBlueprintLibrary::GetPipelineState(Pipeline) != EMovieRenderPipelineState::ProducingFrames) return;

	const auto& Output = Pipeline->GetOutputState();
	const int32 Frame = Output.OutputFrameNumber;
	const bool bOutputSample = Frame >= 0 && Output.TemporalSampleIndex >= 0 &&
		!Output.bDiscardRenderResult && !Output.bSkipRendering;
	if (!bOutputSample && LastApplied.IsSet()) return;

	const auto Utc = Start + FTimespan::FromSeconds(GetDaylightAdvance(
		Frame, FramesPerSecond, Rate, AdvanceStartSeconds, AdvanceDurationSeconds));

	auto* Time = World->GetSubsystem<UProjectTimeSubsystem>();
	FProjectTimeSnapshot Applied;
	const bool bNeedsSeek = !LastApplied.IsSet() || LastApplied.GetValue() != Utc;
	if (!Time || (bNeedsSeek && !Time->SeekUtc(Utc)) || !Time->TryReadTime(Applied) ||
		!Applied.bDemo || Applied.Rate != 0.0 || Applied.Utc != Utc)
	{
		if (bOutputSample) Reject(TEXT("the render world did not admit its daylight clock"));
		return;
	}
	LastApplied = Applied.Utc;
	if (bOutputSample)
	{
		UE_LOG(LogProjectCinematic, Display, TEXT("[CaptureDaylight] frame=%d sample=%d count=%d ticks=%lld"),
			Frame, Output.TemporalSampleIndex, Output.TemporalSampleCount, Applied.Utc.GetTicks());
	}
	else
	{
		UE_LOG(LogProjectCinematic, Display, TEXT("[CaptureDaylight] warmup ticks=%lld"), Applied.Utc.GetTicks());
	}
}

void UProjectCinematicDaylightSetting::TeardownForPipelineImpl(UMoviePipeline*)
{
	FWorldDelegates::OnWorldTickStart.Remove(TickHandle);
	TickHandle.Reset();
	if (GameMode.IsValid() && GameMode->bRenderClockOwned)
	{
		if (UWorld* World = GameMode->GetWorld())
		{
			if (auto* Time = World->GetSubsystem<UProjectTimeSubsystem>()) Time->ResetToPcTime();
		}
		GameMode->bRenderClockOwned = false;
	}
	GameMode.Reset();
	LastApplied.Reset();
}

void UProjectCinematicDaylightSetting::Reject(const TCHAR* Reason)
{
	FWorldDelegates::OnWorldTickStart.Remove(TickHandle);
	TickHandle.Reset();
	UE_LOG(LogProjectCinematic, Error, TEXT("[CaptureDaylight] %s"), Reason);
	if (auto* Pipeline = GetPipeline()) Pipeline->RequestShutdown(true);
}

