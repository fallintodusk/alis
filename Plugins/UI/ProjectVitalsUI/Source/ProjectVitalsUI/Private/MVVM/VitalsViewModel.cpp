// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "MVVM/VitalsViewModel.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/UserWidget.h"
#include "Attributes/HealthAttributeSet.h"
#include "Attributes/StaminaAttributeSet.h"
#include "Attributes/SurvivalAttributeSet.h"
#include "Attributes/StatusAttributeSet.h"
#include "ProjectGameplayTags.h"
#include "Subsystems/ProjectTagTextSubsystem.h"
#include "ProjectVitalsTuning.h"
#include "Engine/GameInstance.h"
#include "TimerManager.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogVitalsViewModel, Log, All);

static FText FormatConditionRate(bool bBleeding, TOptional<float> DrainPerSecond, float BaseRegenPerSecond)
{
	if (bBleeding)
	{
		return FText::FromString(TEXT("Draining (bleeding)"));
	}
	const float Rate = DrainPerSecond.IsSet() ? -DrainPerSecond.GetValue() : BaseRegenPerSecond;
	return FText::FromString(Rate == 0.f ? TEXT("0 HP/s") : FString::Printf(TEXT("%+.6f HP/s"), Rate));
}

// Notify-if-changed helper: assigns NewVal to Member and fires OnPropertyChanged if different
#define SET_VM_PROP(Member, NewVal) \
	if (Member != NewVal) { Member = NewVal; NotifyPropertyChanged(FName(TEXT(#Member))); }

void UVitalsViewModel::Initialize(UObject* Context)
{
	Super::Initialize(Context);

	if (UUserWidget* Widget = Cast<UUserWidget>(Context))
	{
		ObservePlayerController(Widget->GetOwningPlayer());
	}
	else if (APlayerController* Controller = Cast<APlayerController>(Context))
	{
		ObservePlayerController(Controller);
	}
	else if (UGameInstance* GameInstance = Cast<UGameInstance>(Context))
	{
		ObservePlayerController(GameInstance->GetFirstLocalPlayerController());
	}
	else if (APawn* Pawn = Cast<APawn>(Context))
	{
		SetAbilitySystemComponent(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn));
	}
	else
	{
		SetAbilitySystemComponent(Cast<UAbilitySystemComponent>(Context));
	}
}

void UVitalsViewModel::ObservePlayerController(APlayerController* Controller)
{
	if (ObservedController.Get() != Controller)
	{
		StopObservingController();
		ObservedController = Controller;
		if (Controller)
		{
			Controller->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePawnChanged);
		}
	}
	HandlePawnChanged(nullptr, Controller ? Controller->GetPawn() : nullptr);
}

void UVitalsViewModel::HandlePawnChanged(APawn* PreviousPawn, APawn* NewPawn)
{
	BindSource(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(NewPawn));
}

void UVitalsViewModel::StopObservingController()
{
	if (APlayerController* Controller = ObservedController.Get())
	{
		Controller->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePawnChanged);
	}
	ObservedController.Reset();
}

void UVitalsViewModel::Shutdown()
{
	SetAbilitySystemComponent(nullptr);
	Super::Shutdown();
}

void UVitalsViewModel::SetAbilitySystemComponent(UAbilitySystemComponent* InASC)
{
	StopObservingController();
	BindSource(InASC);
}

void UVitalsViewModel::BindSource(UAbilitySystemComponent* InASC)
{
	StopRefreshTimer();
	CachedASC = InASC;
	RefreshFromASC();
	StartRefreshTimer();
}

void UVitalsViewModel::StartRefreshTimer()
{
	UAbilitySystemComponent* ASC = CachedASC.Get();
	if (!ASC)
	{
		return;
	}

	if (UWorld* World = ASC->GetWorld())
	{
		RefreshTimerWorld = World;
		World->GetTimerManager().SetTimer(
			RefreshTimerHandle,
			FTimerDelegate::CreateUObject(this, &UVitalsViewModel::RefreshFromASC),
			1.0f,
			true
		);
	}
}

void UVitalsViewModel::StopRefreshTimer()
{
	if (UWorld* World = RefreshTimerWorld.Get())
	{
		World->GetTimerManager().ClearTimer(RefreshTimerHandle);
	}
	RefreshTimerHandle.Invalidate();
	RefreshTimerWorld.Reset();
}

void UVitalsViewModel::RefreshFromASC()
{
	UAbilitySystemComponent* ASC = CachedASC.Get();
	if (!ASC)
	{
		StopRefreshTimer();
	}

	// Condition
	{
		const UHealthAttributeSet* HealthSet = ASC ? ASC->GetSet<UHealthAttributeSet>() : nullptr;
		float Current = HealthSet ? HealthSet->GetCondition() : 0.f;
		float Max = HealthSet ? HealthSet->GetMaxCondition() : 0.f;
		float Percent = (Max > 0.f) ? (Current / Max) : 0.f;
		EVitalState State = HealthSet ? ReadVitalStateFromTags(ASC, ProjectTags::State_Condition, Percent) : EVitalState::OK;
		SET_VM_PROP(ConditionCurrent, Current);
		SET_VM_PROP(ConditionMax, Max);
		SET_VM_PROP(ConditionPercent, Percent);
		SET_VM_PROP(ConditionState, State);
	}

	// Stamina
	{
		const UStaminaAttributeSet* StaminaSet = ASC ? ASC->GetSet<UStaminaAttributeSet>() : nullptr;
		float Current = StaminaSet ? StaminaSet->GetStamina() : 0.f;
		float Max = StaminaSet ? StaminaSet->GetMaxStamina() : 0.f;
		float Percent = (Max > 0.f) ? (Current / Max) : 0.f;
		EVitalState State = StaminaSet ? ReadVitalStateFromTags(ASC, ProjectTags::State_Stamina, Percent) : EVitalState::OK;
		SET_VM_PROP(StaminaCurrent, Current);
		SET_VM_PROP(StaminaMax, Max);
		SET_VM_PROP(StaminaPercent, Percent);
		SET_VM_PROP(StaminaState, State);
	}

	// Survival Vitals
	{
		const USurvivalAttributeSet* SurvivalSet = ASC ? ASC->GetSet<USurvivalAttributeSet>() : nullptr;
		// Calories
		{
			float Current = SurvivalSet ? SurvivalSet->GetCalories() : 0.f;
			float Max = SurvivalSet ? SurvivalSet->GetMaxCalories() : 0.f;
			float Percent = (Max > 0.f) ? (Current / Max) : 0.f;
			EVitalState State = SurvivalSet ? ReadVitalStateFromTags(ASC, ProjectTags::State_Calories, Percent) : EVitalState::OK;
			SET_VM_PROP(CaloriesCurrent, Current);
			SET_VM_PROP(CaloriesMax, Max);
			SET_VM_PROP(CaloriesPercent, Percent);
			SET_VM_PROP(CaloriesState, State);
		}
		// Hydration
		{
			float Current = SurvivalSet ? SurvivalSet->GetHydration() : 0.f;
			float Max = SurvivalSet ? SurvivalSet->GetMaxHydration() : 0.f;
			float Percent = (Max > 0.f) ? (Current / Max) : 0.f;
			EVitalState State = SurvivalSet ? ReadVitalStateFromTags(ASC, ProjectTags::State_Hydration, Percent) : EVitalState::OK;
			SET_VM_PROP(HydrationCurrent, Current);
			SET_VM_PROP(HydrationMax, Max);
			SET_VM_PROP(HydrationPercent, Percent);
			SET_VM_PROP(HydrationState, State);
		}
		// Fatigue (inverted: 0=good, 100=bad)
		{
			float Current = SurvivalSet ? SurvivalSet->GetFatigue() : 0.f;
			float Max = SurvivalSet ? SurvivalSet->GetMaxFatigue() : 0.f;
			float Percent = (Max > 0.f) ? (Current / Max) : 0.f;
			EFatigueState State = SurvivalSet ? ReadFatigueStateFromTags(ASC, Percent) : EFatigueState::Rested;
			SET_VM_PROP(FatigueCurrent, Current);
			SET_VM_PROP(FatigueMax, Max);
			SET_VM_PROP(FatiguePercent, Percent);
			SET_VM_PROP(FatigueState, State);
		}
	}

	// Status Effects
	{
		const UStatusAttributeSet* StatusSet = ASC ? ASC->GetSet<UStatusAttributeSet>() : nullptr;
		float BleedVal = StatusSet ? StatusSet->GetBleeding() : 0.f;
		float PoisonVal = StatusSet ? StatusSet->GetPoisoned() : 0.f;
		float Radiation = StatusSet ? StatusSet->GetRadiation() : 0.f;
		bool bBleeding = BleedVal > 0.f;
		bool bPoisoned = PoisonVal > 0.f;
		SET_VM_PROP(bIsBleeding, bBleeding);
		SET_VM_PROP(BleedingSeverity, BleedVal);
		SET_VM_PROP(bIsPoisoned, bPoisoned);
		SET_VM_PROP(PoisonedSeverity, PoisonVal);
		SET_VM_PROP(RadiationLevel, Radiation);

		bool bHasStatus = bBleeding || bPoisoned || (Radiation > 0.f);
		SET_VM_PROP(bHasStatusEffect, bHasStatus);
	}

	// =========================================================================
	// Update Warning Flags + Rate Texts
	// =========================================================================
	UpdateWarningFlags();
	UpdateRateTexts();
}

EVitalState UVitalsViewModel::ComputeVitalState(float Percent) const
{
	// Must match ProjectVitalsComponent thresholds
	if (Percent > THRESHOLD_OK)
	{
		return EVitalState::OK;
	}
	else if (Percent > THRESHOLD_LOW)
	{
		return EVitalState::Low;
	}
	else if (Percent > THRESHOLD_CRITICAL)
	{
		return EVitalState::Critical;
	}
	else
	{
		return EVitalState::Empty;
	}
}

EFatigueState UVitalsViewModel::ComputeFatigueState(float Percent) const
{
	// Fatigue is inverted: higher % = worse state
	if (Percent < FATIGUE_RESTED)
	{
		return EFatigueState::Rested;
	}
	else if (Percent < FATIGUE_TIRED)
	{
		return EFatigueState::Tired;
	}
	else if (Percent < FATIGUE_EXHAUSTED)
	{
		return EFatigueState::Exhausted;
	}
	else
	{
		return EFatigueState::Critical;
	}
}

EVitalState UVitalsViewModel::ReadVitalStateFromTags(UAbilitySystemComponent* ASC, const FGameplayTag& ParentTag, float Percent) const
{
	// SOT: Read state from gameplay tags (set by ProjectVitals with hysteresis)
	// Falls back to percent-based compute if tags are missing

	if (!ASC)
	{
		return ComputeVitalState(Percent);
	}

	// Check for child tags under the parent (e.g., State.Condition.OK)
	FGameplayTagContainer OwnedTags;
	ASC->GetOwnedGameplayTags(OwnedTags);

	// Build child tag names to check
	FString ParentTagStr = ParentTag.ToString();

	FGameplayTag OKTag = FGameplayTag::RequestGameplayTag(FName(*(ParentTagStr + TEXT(".OK"))), false);
	FGameplayTag LowTag = FGameplayTag::RequestGameplayTag(FName(*(ParentTagStr + TEXT(".Low"))), false);
	FGameplayTag CriticalTag = FGameplayTag::RequestGameplayTag(FName(*(ParentTagStr + TEXT(".Critical"))), false);
	FGameplayTag EmptyTag = FGameplayTag::RequestGameplayTag(FName(*(ParentTagStr + TEXT(".Empty"))), false);

	if (OwnedTags.HasTag(EmptyTag))
	{
		return EVitalState::Empty;
	}
	if (OwnedTags.HasTag(CriticalTag))
	{
		return EVitalState::Critical;
	}
	if (OwnedTags.HasTag(LowTag))
	{
		return EVitalState::Low;
	}
	if (OwnedTags.HasTag(OKTag))
	{
		return EVitalState::OK;
	}

	// No state tags found - fallback to percent-based computation
	UE_LOG(LogVitalsViewModel, Verbose, TEXT("ReadVitalStateFromTags: No %s.* tags found, using percent fallback (%.1f%%)"), *ParentTagStr, Percent * 100.f);
	return ComputeVitalState(Percent);
}

EFatigueState UVitalsViewModel::ReadFatigueStateFromTags(UAbilitySystemComponent* ASC, float Percent) const
{
	// SOT: Read fatigue state from gameplay tags (set by ProjectVitals with hysteresis)
	// Falls back to percent-based compute if tags are missing

	if (!ASC)
	{
		return ComputeFatigueState(Percent);
	}

	FGameplayTagContainer OwnedTags;
	ASC->GetOwnedGameplayTags(OwnedTags);

	if (OwnedTags.HasTag(ProjectTags::State_Fatigue_Critical))
	{
		return EFatigueState::Critical;
	}
	if (OwnedTags.HasTag(ProjectTags::State_Fatigue_Exhausted))
	{
		return EFatigueState::Exhausted;
	}
	if (OwnedTags.HasTag(ProjectTags::State_Fatigue_Tired))
	{
		return EFatigueState::Tired;
	}
	if (OwnedTags.HasTag(ProjectTags::State_Fatigue_Rested))
	{
		return EFatigueState::Rested;
	}

	// No state tags found - fallback to percent-based computation
	UE_LOG(LogVitalsViewModel, Verbose, TEXT("ReadFatigueStateFromTags: No State.Fatigue.* tags found, using percent fallback (%.1f%%)"), Percent * 100.f);
	return ComputeFatigueState(Percent);
}

void UVitalsViewModel::UpdateWarningFlags()
{
	// Check for any Low state
	bool bAnyLow =
		(ConditionState == EVitalState::Low) ||
		(StaminaState == EVitalState::Low) ||
		(CaloriesState == EVitalState::Low) ||
		(HydrationState == EVitalState::Low) ||
		(FatigueState == EFatigueState::Tired);

	// Check for any Critical/Empty state
	bool bAnyCritical =
		(ConditionState == EVitalState::Critical || ConditionState == EVitalState::Empty) ||
		(StaminaState == EVitalState::Critical || StaminaState == EVitalState::Empty) ||
		(CaloriesState == EVitalState::Critical || CaloriesState == EVitalState::Empty) ||
		(HydrationState == EVitalState::Critical || HydrationState == EVitalState::Empty) ||
		(FatigueState == EFatigueState::Exhausted || FatigueState == EFatigueState::Critical);

	SET_VM_PROP(bWarnAnyLow, bAnyLow);
	SET_VM_PROP(bWarnAnyCritical, bAnyCritical);
}

const FProjectVitalsTuning& UVitalsViewModel::GetTuning()
{
	return FProjectVitalsTuning::Get();
}

void UVitalsViewModel::UpdateRateTexts()
{
	// Helper: assign FText and notify if changed
	auto SetTextProp = [this](FText& Member, const FText& NewVal, const TCHAR* PropName)
	{
		if (!Member.EqualTo(NewVal))
		{
			Member = NewVal;
			NotifyPropertyChanged(FName(PropName));
		}
	};

	if (!CachedASC.IsValid() || !CachedASC->GetSet<USurvivalAttributeSet>())
	{
		SetTextProp(CaloriesRateText, FText::GetEmpty(), TEXT("CaloriesRateText"));
		SetTextProp(HydrationRateText, FText::GetEmpty(), TEXT("HydrationRateText"));
		SetTextProp(FatigueRateText, FText::GetEmpty(), TEXT("FatigueRateText"));
		SetTextProp(ConditionRateText, FText::GetEmpty(), TEXT("ConditionRateText"));
		SetTextProp(StaminaRateText, FText::GetEmpty(), TEXT("StaminaRateText"));
		return;
	}

	const FProjectVitalsTuning& Tuning = GetTuning();
	SetTextProp(CaloriesRateText,
		FText::FromString(FString::Printf(TEXT("-%.0f kcal/hr (Idle)"), Tuning.IdleCaloriesPerHour)),
		TEXT("CaloriesRateText"));

	SetTextProp(HydrationRateText,
		FText::FromString(FString::Printf(TEXT("-%.2f L/hr (Idle)"), Tuning.IdleHydrationPerHour)),
		TEXT("HydrationRateText"));

	SetTextProp(FatigueRateText,
		FText::FromString(FString::Printf(TEXT("+%.1f%%/hr"), Tuning.FatigueGainPerHour)),
		TEXT("FatigueRateText"));

	// Condition: depends on bleeding and critical needs
	const TOptional<float> Drain = Tuning.DrainRates.GetDrain(HydrationPercent, CaloriesPercent, FatiguePercent, 1.f);
	SetTextProp(ConditionRateText, FormatConditionRate(bIsBleeding, Drain, Tuning.BaseRegenPerSec), TEXT("ConditionRateText"));

	// Stamina: summarize debuff state affecting regen
	bool bCalLow = (CaloriesState == EVitalState::Low);
	bool bFatigueHigh = (FatigueState == EFatigueState::Exhausted || FatigueState == EFatigueState::Critical);
	FText NewStaRate;
	if (bCalLow && bFatigueHigh) { NewStaRate = FText::FromString(TEXT("Regen: -50%")); }
	else if (bCalLow) { NewStaRate = FText::FromString(TEXT("Regen: -20%")); }
	else if (bFatigueHigh) { NewStaRate = FText::FromString(TEXT("Regen: -30%")); }
	else { NewStaRate = FText::FromString(TEXT("Regen: OK")); }
	SetTextProp(StaminaRateText, NewStaRate, TEXT("StaminaRateText"));
}

void UVitalsViewModel::TogglePanel()
{
	UpdatebPanelVisible(!bPanelVisible);
}

void UVitalsViewModel::ShowPanel()
{
	UpdatebPanelVisible(true);
}

void UVitalsViewModel::HidePanel()
{
	UpdatebPanelVisible(false);
}

TArray<FText> UVitalsViewModel::GetActiveStateTexts() const
{
	TArray<FText> Result;

	UAbilitySystemComponent* ASC = CachedASC.Get();
	if (!ASC)
	{
		return Result;
	}

	// Get the TagText subsystem via the ASC's outer (typically the owning actor's world)
	UGameInstance* GI = nullptr;
	if (UWorld* World = ASC->GetWorld())
	{
		GI = World->GetGameInstance();
	}
	if (!GI)
	{
		return Result;
	}

	UProjectTagTextSubsystem* TagTextSub = GI->GetSubsystem<UProjectTagTextSubsystem>();
	if (!TagTextSub)
	{
		return Result;
	}

	// Get all owned tags and filter to State.* tags with registered text
	FGameplayTagContainer OwnedTags;
	ASC->GetOwnedGameplayTags(OwnedTags);

	Result = TagTextSub->GetTextsForTags(OwnedTags, ProjectTags::State);

	return Result;
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVitalsConditionRateTextTest, "ProjectIntegrationTests.UI.Vitals.ConditionRateText",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FVitalsConditionRateTextTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Healthy needs show base regeneration"), FormatConditionRate(false, {}, 2.f).ToString(), TEXT("+2.000000 HP/s"));
	TestEqual(TEXT("Critical need suppresses healing at zero drain"), FormatConditionRate(false, 0.f, 2.f).ToString(), TEXT("0 HP/s"));
	TestEqual(TEXT("Positive drain shows loss"), FormatConditionRate(false, 1.f, 2.f).ToString(), TEXT("-1.000000 HP/s"));
	TestEqual(TEXT("Bleeding takes priority"), FormatConditionRate(true, 0.f, 2.f).ToString(), TEXT("Draining (bleeding)"));
	return true;
}
#endif
