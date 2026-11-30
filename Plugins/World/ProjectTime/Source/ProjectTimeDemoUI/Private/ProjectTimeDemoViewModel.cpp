#include "ProjectTimeDemoViewModel.h"
#include "ProjectTimeSubsystem.h"
#include "Engine/World.h"

void UProjectTimeDemoViewModel::Initialize(UObject* Context)
{
	Super::Initialize(Context);
	Time = Context && Context->GetWorld() ? Context->GetWorld()->GetSubsystem<UProjectTimeSubsystem>() : nullptr;
	Refresh();
}

bool UProjectTimeDemoViewModel::CanControl() const
{
	return Time.IsValid() && Time->CanControlTime();
}

UWorld* UProjectTimeDemoViewModel::GetBoundWorld() const
{
	return Time.IsValid() ? Time->GetWorld() : nullptr;
}

void UProjectTimeDemoViewModel::Refresh()
{
	FProjectTimeSnapshot Value;
	if (Time.IsValid() && Time->TryReadTime(Value))
	{
		RateValue = Value.Rate;
		DateText = Time->GetLocalTimeText();
		if (!Value.bDemo)
		{
			OffsetHours = 0;
			EndScrub();
			SpeedText = NSLOCTEXT("ProjectTime", "ReadoutLive", "PC clock  1\u00d7");
		}
		else if (Value.Rate == 0) SpeedText = NSLOCTEXT("ProjectTime", "ReadoutPaused", "Paused  0\u00d7");
		else
		{
			FNumberFormattingOptions Precision;
			Precision.SetMaximumFractionalDigits(Value.Rate < 1.0 ? 2 : 1);
			SpeedText = FText::Format(NSLOCTEXT("ProjectTime", "ReadoutPreview", "Preview  {0}\u00d7"),
				FText::AsNumber(Value.Rate, &Precision));
		}
	}
	else
	{
		DateText = NSLOCTEXT("ProjectTime", "Unavailable", "Time unavailable");
		SpeedText = FText::GetEmpty();
	}
	LocationText = FText::GetEmpty();
	if (Time.IsValid())
	{
		if (const auto Reference = Time->GetSolarReference(); Reference.IsSet())
		{
			FNumberFormattingOptions Precision;
			Precision.SetUseGrouping(false).SetMinimumFractionalDigits(4).SetMaximumFractionalDigits(4);
			LocationText = FText::Format(NSLOCTEXT("ProjectTime", "ReadoutCoordinates", "{0}\u00b0 {1}, {2}\u00b0 {3}"),
				FText::AsNumber(FMath::Abs(Reference->X), &Precision),
				Reference->X < 0 ? NSLOCTEXT("ProjectTime", "South", "S") : NSLOCTEXT("ProjectTime", "North", "N"),
				FText::AsNumber(FMath::Abs(Reference->Y), &Precision),
				Reference->Y < 0 ? NSLOCTEXT("ProjectTime", "West", "W") : NSLOCTEXT("ProjectTime", "East", "E"));
		}
	}
	NotifyPropertyChanged(TEXT("Time"));
}

FText UProjectTimeDemoViewModel::GetOffsetText() const
{
	if (OffsetHours == 0) return NSLOCTEXT("ProjectTime", "PreviewOffsetZeroHours", "0 h");
	FNumberFormattingOptions Precision;
	Precision.SetMaximumFractionalDigits(1);
	const FText Hours = FText::AsNumber(FMath::Abs(OffsetHours), &Precision);
	return FText::Format(OffsetHours < 0
		? NSLOCTEXT("ProjectTime", "PreviewOffsetEarlierHours", "-{0} h")
		: NSLOCTEXT("ProjectTime", "PreviewOffsetLaterHours", "+{0} h"), Hours);
}

void UProjectTimeDemoViewModel::BeginScrub()
{
	FProjectTimeSnapshot Value;
	EndScrub();
	if (CanControl() && Time->TryReadTime(Value)) ScrubAnchor = Value.Utc - FTimespan::FromHours(OffsetHours);
}

void UProjectTimeDemoViewModel::SeekHours(float Hours)
{
	if (!FMath::IsFinite(Hours) || Hours < -12 || Hours > 12 || !CanControl()) return;
	const bool bSingleStep = !ScrubAnchor.IsSet();
	if (bSingleStep) BeginScrub();
	const auto Anchor = ScrubAnchor;
	if (bSingleStep) EndScrub();
	if (!Anchor.IsSet()) return;
	const int64 Delta = FTimespan::FromHours(Hours).GetTicks();
	const int64 Target = Anchor->GetTicks() + Delta;
	if (Target < 0 || Target > FDateTime::MaxValue().GetTicks()) return;
	if (Time->SeekUtc(FDateTime(Target))) OffsetHours = Hours;
	Refresh();
}

void UProjectTimeDemoViewModel::ChangeRate(double Rate)
{
	if (CanControl()) Time->SetRate(Rate);
	Refresh();
}

void UProjectTimeDemoViewModel::Reset()
{
	if (CanControl()) Time->ResetToPcTime();
	Refresh();
}

void UProjectTimeDemoViewModel::Shutdown()
{
	CloseRequested.Clear();
	Time.Reset();
	Super::Shutdown();
}
