#pragma once

#include "CoreMinimal.h"
#include "MVVM/ProjectViewModel.h"
#include "ProjectTimeDemoViewModel.generated.h"

class UProjectTimeSubsystem;

UCLASS()
class PROJECTTIMEDEMOUI_API UProjectTimeDemoViewModel : public UProjectViewModel
{
	GENERATED_BODY()
public:
	virtual void Initialize(UObject* Context) override;
	virtual void Shutdown() override;
	void Refresh();
	void BeginScrub();
	void EndScrub() { ScrubAnchor.Reset(); }
	void SeekHours(float Hours);
	void ChangeRate(double Rate);
	void Reset();
	void Close() { CloseRequested.Broadcast(); }
	const FText& GetDateText() const { return DateText; }
	const FText& GetLocationText() const { return LocationText; }
	const FText& GetSpeedText() const { return SpeedText; }
	FText GetOffsetText() const;
	double GetRate() const { return RateValue; }
	float GetOffset() const { return OffsetHours; }
	bool CanControl() const;
	UWorld* GetBoundWorld() const;
	FSimpleMulticastDelegate CloseRequested;

private:
	TWeakObjectPtr<UProjectTimeSubsystem> Time;
	TOptional<FDateTime> ScrubAnchor;
	FText DateText;
	FText LocationText;
	FText SpeedText;
	double RateValue = 1.0;
	float OffsetHours = 0;
};
