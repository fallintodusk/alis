#include "ProjectTimeDemoUISubsystem.h"
#include "ProjectTimeDemoViewModel.h"
#include "ProjectTimeSubsystem.h"
#include "Subsystems/ProjectUILayerHostSubsystem.h"
#include "Widgets/ProjectUserWidget.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

namespace
{
	const FName PanelId(TEXT("ProjectTime.Demo"));
	const FName ReadoutId(TEXT("ProjectTime.Hint"));
}

void UProjectTimeDemoUISubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,
		&UProjectTimeDemoUISubsystem::Refresh), 1.0f);
}

void UProjectTimeDemoUISubsystem::UnbindInput()
{
	if (Input.IsValid()) Input->KeyBindings.RemoveAll([this](FInputKeyBinding& Binding)
	{
		return Binding.KeyDelegate.GetDelegateForManualSet().IsBoundToObject(this);
	});
	Input.Reset();
}

bool UProjectTimeDemoUISubsystem::Refresh(float)
{
	auto* World = GetWorld();
	auto* Controller = World ? GetLocalPlayer()->GetPlayerController(World) : nullptr;
	auto* Time = World ? World->GetSubsystem<UProjectTimeSubsystem>() : nullptr;
	const bool bAllowed = Time && Time->CanControlTime();
	auto* NewInput = Controller && bAllowed ? Controller->InputComponent.Get() : nullptr;
	if (Input.Get() != NewInput)
	{
		UnbindInput();
		if (NewInput)
		{
			Input = NewInput;
			Input->BindKey(EKeys::F6, IE_Pressed, this, &UProjectTimeDemoUISubsystem::Toggle);
		}
	}
	if (Model && (!bAllowed || Model->GetBoundWorld() != World)) ClearPresentation();
	if (!bAllowed) return true;
	if (!Model)
	{
		Model = NewObject<UProjectTimeDemoViewModel>(this);
		Model->Initialize(World);
		Model->CloseRequested.AddUObject(this, &UProjectTimeDemoUISubsystem::Close);
	}
	else Model->Refresh();
	if (auto* Host = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UProjectUILayerHostSubsystem>())
	{
		if (!Host->IsDefinitionVisible(PanelId) && !Host->IsDefinitionVisible(ReadoutId))
		{
			if (auto* Widget = Cast<UProjectUserWidget>(Host->ShowDefinition(ReadoutId)))
			{
				Widget->SetViewModel(Model);
				Widget->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
		}
	}
	return true;
}

void UProjectTimeDemoUISubsystem::Toggle()
{
	auto* Host = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UProjectUILayerHostSubsystem>();
	if (!Host) return;
	if (Host->IsDefinitionVisible(PanelId)) { Close(); return; }
	Refresh(0);
	if (!Model) return;
	if (auto* Widget = Cast<UProjectUserWidget>(Host->ShowDefinition(PanelId)))
	{
		Widget->SetViewModel(Model);
		if (Host->IsDefinitionVisible(ReadoutId)) Host->HideDefinition(ReadoutId);
		if (auto* Controller = GetLocalPlayer()->GetPlayerController(GetWorld())) Widget->SetUserFocus(Controller);
	}
}

void UProjectTimeDemoUISubsystem::Close()
{
	if (Model) Model->EndScrub();
	if (auto* Host = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UProjectUILayerHostSubsystem>();
		Host && Host->IsDefinitionVisible(PanelId)) Host->HideDefinition(PanelId);
	Refresh(0);
}

void UProjectTimeDemoUISubsystem::ClearPresentation()
{
	if (auto* Host = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UProjectUILayerHostSubsystem>())
	{
		if (Host->IsDefinitionVisible(PanelId)) Host->HideDefinition(PanelId);
		if (Host->IsDefinitionVisible(ReadoutId)) Host->HideDefinition(ReadoutId);
	}
	if (Model) Model->Shutdown();
	Model = nullptr;
}

void UProjectTimeDemoUISubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	UnbindInput();
	ClearPresentation();
	Super::Deinitialize();
}
