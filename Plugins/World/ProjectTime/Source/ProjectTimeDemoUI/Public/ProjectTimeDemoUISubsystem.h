#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "Containers/Ticker.h"
#include "ProjectTimeDemoUISubsystem.generated.h"

class UInputComponent;
class UProjectTimeDemoViewModel;

/** Local-player daylight readout and preview session for the admitted world. */
UCLASS()
class PROJECTTIMEDEMOUI_API UProjectTimeDemoUISubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	void Toggle();
	void Close();
private:
	bool Refresh(float Delta);
	void ClearPresentation();
	void UnbindInput();
	TWeakObjectPtr<UInputComponent> Input;
	UPROPERTY(Transient) TObjectPtr<UProjectTimeDemoViewModel> Model;
	FTSTicker::FDelegateHandle Ticker;
};
