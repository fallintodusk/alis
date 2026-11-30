#include "ProjectTimeDemoWidget.h"
#include "ProjectTimeDemoViewModel.h"
#include "ProjectTimeClock.h"
#include "ProjectWidgetHelpers.h"
#include "Layout/ProjectWidgetLayoutLoader.h"
#include "Components/TextBlock.h"
#include "Components/Slider.h"
#include "Components/Button.h"
#include "InputCoreTypes.h"

namespace
{
	const double LogMaxRate = FMath::Loge(1.0 + FProjectTimeClock::MaxPreviewRate);
}

UProjectTimeDemoWidget::UProjectTimeDemoWidget(const FObjectInitializer& Initializer) : Super(Initializer)
{
	ConfigFilePath = UProjectWidgetLayoutLoader::GetPluginUIConfigPath(TEXT("ProjectTime"), TEXT("TimeDemo.json"));
	SetIsFocusable(true);
}

UProjectTimeDemoHintWidget::UProjectTimeDemoHintWidget(const FObjectInitializer& Initializer) : Super(Initializer)
{
	bReadoutOnly = true;
	SetIsFocusable(false);
}

void UProjectTimeDemoWidget::BindCallbacks()
{
	Super::BindCallbacks();
	TimeLabel = UProjectWidgetHelpers::FindWidgetByNameTyped<UTextBlock>(RootWidget, TEXT("TimeLabel"));
	LocationLabel = UProjectWidgetHelpers::FindWidgetByNameTyped<UTextBlock>(RootWidget, TEXT("LocationLabel"));
	SpeedLabel = UProjectWidgetHelpers::FindWidgetByNameTyped<UTextBlock>(RootWidget, TEXT("SpeedLabel"));
	if (auto* Hint = GetWidgetFromName(TEXT("OpenHint")))
		Hint->SetVisibility(bReadoutOnly ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (bReadoutOnly)
	{
		if (auto* Controls = GetWidgetFromName(TEXT("EditorControls"))) Controls->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	OffsetLabel = UProjectWidgetHelpers::FindWidgetByNameTyped<UTextBlock>(RootWidget, TEXT("OffsetLabel"));
	if (auto* RateLabel = UProjectWidgetHelpers::FindWidgetByNameTyped<UTextBlock>(RootWidget, TEXT("RateLabel")))
	{
		const double SecondsPerDayAtMax = FTimespan::FromDays(1).GetTotalSeconds() / FProjectTimeClock::MaxPreviewRate;
		RateLabel->SetText(FText::Format(NSLOCTEXT("ProjectTime", "TimeSpeedMaxDay", "Time speed (24h in {0}s at max)"),
			FText::AsNumber(SecondsPerDayAtMax)));
	}
	OffsetSlider = UProjectWidgetHelpers::FindWidgetByNameTyped<USlider>(RootWidget, TEXT("OffsetSlider"));
	RateSlider = UProjectWidgetHelpers::FindWidgetByNameTyped<USlider>(RootWidget, TEXT("RateSlider"));
	if (OffsetSlider)
	{
		OffsetSlider->OnValueChanged.AddUniqueDynamic(this, &UProjectTimeDemoWidget::OnOffset);
		OffsetSlider->OnMouseCaptureBegin.AddUniqueDynamic(this, &UProjectTimeDemoWidget::OnScrubBegin);
		OffsetSlider->OnControllerCaptureBegin.AddUniqueDynamic(this, &UProjectTimeDemoWidget::OnScrubBegin);
		OffsetSlider->OnMouseCaptureEnd.AddUniqueDynamic(this, &UProjectTimeDemoWidget::OnScrubEnd);
		OffsetSlider->OnControllerCaptureEnd.AddUniqueDynamic(this, &UProjectTimeDemoWidget::OnScrubEnd);
	}
	if (RateSlider) RateSlider->OnValueChanged.AddUniqueDynamic(this, &UProjectTimeDemoWidget::OnRate);
	if (auto* Reset = UProjectWidgetHelpers::FindWidgetByNameTyped<UButton>(RootWidget, TEXT("ResetButton")))
		Reset->OnClicked.AddUniqueDynamic(this, &UProjectTimeDemoWidget::OnReset);
	if (auto* Close = UProjectWidgetHelpers::FindWidgetByNameTyped<UButton>(RootWidget, TEXT("CloseButton")))
		Close->OnClicked.AddUniqueDynamic(this, &UProjectTimeDemoWidget::OnClose);
	RefreshFromViewModel();
}

void UProjectTimeDemoWidget::RefreshFromViewModel_Implementation()
{
	const auto* Model = Cast<UProjectTimeDemoViewModel>(GetViewModel());
	if (!Model) return;
	TGuardValue<bool> Guard(bRefreshing, true);
	if (TimeLabel) TimeLabel->SetText(Model->GetDateText());
	if (LocationLabel)
	{
		LocationLabel->SetText(Model->GetLocationText());
		LocationLabel->SetVisibility(Model->GetLocationText().IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
	if (SpeedLabel) SpeedLabel->SetText(Model->GetSpeedText());
	if (OffsetLabel) OffsetLabel->SetText(Model->GetOffsetText());
	if (OffsetSlider) { OffsetSlider->SetValue(Model->GetOffset()); OffsetSlider->SetIsEnabled(Model->CanControl()); }
	if (RateSlider)
	{
		RateSlider->SetValue(FMath::Loge(1.0 + Model->GetRate()) / LogMaxRate);
		RateSlider->SetIsEnabled(Model->CanControl());
	}
	if (auto* Note = GetWidgetFromName(TEXT("SolarNote")))
		Note->SetVisibility(Model->GetLocationText().IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void UProjectTimeDemoWidget::OnOffset(float Value)
{
	if (!bRefreshing) if (auto* Model = Cast<UProjectTimeDemoViewModel>(GetViewModel())) Model->SeekHours(Value);
}
void UProjectTimeDemoWidget::OnRate(float Value)
{
	if (bRefreshing || !FMath::IsWithinInclusive(Value, 0.0f, 1.0f)) return;
	if (auto* Model = Cast<UProjectTimeDemoViewModel>(GetViewModel()))
	{
		const double Rate = Value == 1.0f ? FProjectTimeClock::MaxPreviewRate : FMath::Exp(Value * LogMaxRate) - 1.0;
		Model->ChangeRate(Rate);
	}
}
void UProjectTimeDemoWidget::OnScrubBegin()
{
	if (auto* Model = Cast<UProjectTimeDemoViewModel>(GetViewModel())) Model->BeginScrub();
}
void UProjectTimeDemoWidget::OnScrubEnd()
{
	if (auto* Model = Cast<UProjectTimeDemoViewModel>(GetViewModel())) Model->EndScrub();
}
void UProjectTimeDemoWidget::OnReset()
{
	if (auto* Model = Cast<UProjectTimeDemoViewModel>(GetViewModel())) Model->Reset();
}
void UProjectTimeDemoWidget::OnClose()
{
	if (auto* Model = Cast<UProjectTimeDemoViewModel>(GetViewModel())) Model->Close();
}
FReply UProjectTimeDemoWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape || Event.GetKey() == EKeys::F6) { OnClose(); return FReply::Handled(); }
	return Super::NativeOnKeyDown(Geometry, Event);
}
