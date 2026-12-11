#include "DefinitionAcceptanceLibrary.h"
#include "Camera/CameraActor.h"
#include "Data/ObjectDefinition.h"
#include "Engine/World.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Interfaces/IInventoryReadOnly.h"
#include "Spawning/ObjectSpawnUtility.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/W_ItemTooltip.h"

namespace
{
void FindNotificationButton(const TSharedRef<SWidget>& Widget, const FString& Label,
	TSharedPtr<SButton> ParentButton, TArray<TSharedPtr<SButton>>& Matches)
{
	if (!Widget->GetVisibility().IsVisible() || !Widget->IsEnabled()) return;
	if (Widget->GetType() == TEXT("SButton")) ParentButton = StaticCastSharedRef<SButton>(Widget);
	if (ParentButton && Widget->GetType() == TEXT("STextBlock")
		&& StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString() == Label)
	{
		Matches.AddUnique(ParentButton);
	}
	FChildren* Children = Widget->GetChildren();
	for (int32 Index = 0; Index < Children->Num(); ++Index)
	{
		FindNotificationButton(Children->GetChildAt(Index), Label, ParentButton, Matches);
	}
}
}

bool UProjectDefinitionAcceptanceLibrary::ClickNotificationButton(const FString& Label)
{
	TArray<TSharedRef<SWindow>> Windows;
	FSlateNotificationManager::Get().GetWindows(Windows);
	TArray<TSharedPtr<SButton>> Matches;
	for (const TSharedRef<SWindow>& Window : Windows)
	{
		FindNotificationButton(Window, Label, nullptr, Matches);
	}
	if (Matches.Num() != 1) return false;
	Matches[0]->SimulateClick();
	return true;
}

AActor* UProjectDefinitionAcceptanceLibrary::SpawnPIEFixture(AActor* Player, UObjectDefinition* Definition, FVector Location)
{
	if (!IsValid(Player) || !Player->GetWorld() || Player->GetWorld()->WorldType != EWorldType::PIE) return nullptr;
	return ProjectObjectSpawn::SpawnFromDefinition(Player->GetWorld(), Definition, FTransform(Location), FActorSpawnParameters());
}

AActor* UProjectDefinitionAcceptanceLibrary::SpawnPIECamera(AActor* Subject, const FTransform& Transform)
{
	if (!IsValid(Subject) || !Subject->GetWorld() || Subject->GetWorld()->WorldType != EWorldType::PIE) return nullptr;
	return Subject->GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Transform);
}

UUserWidget* UProjectDefinitionAcceptanceLibrary::CreatePIEItemTooltip(APlayerController* Player)
{
	if (!IsValid(Player) || !Player->GetWorld() || Player->GetWorld()->WorldType != EWorldType::PIE) return nullptr;
	return CreateWidget<UW_ItemTooltip>(Player);
}

bool UProjectDefinitionAcceptanceLibrary::BindPIEItemTooltip(UUserWidget* Widget, UActorComponent* Inventory, FPrimaryAssetId ItemId)
{
	auto* Tooltip = Cast<UW_ItemTooltip>(Widget);
	const auto* Source = Cast<IInventoryReadOnly>(Inventory);
	if (!Tooltip || !Tooltip->GetWorld() || Tooltip->GetWorld()->WorldType != EWorldType::PIE || !Source) return false;
	TArray<FInventoryEntryView> Entries;
	Source->GetEntriesView(Entries);
	const auto* Entry = Entries.FindByPredicate([ItemId](const FInventoryEntryView& View) { return View.ItemId == ItemId; });
	if (!Entry || Entry->Quantity != 1) return false;
	Tooltip->SetItemData(*Entry);
	return true;
}
