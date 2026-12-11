#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "UObject/PrimaryAssetId.h"
#include "DefinitionAcceptanceLibrary.generated.h"

class UObjectDefinition;
class UUserWidget;

/** Editor integration fixture entry points for the rendered definition acceptance scenarios. */
UCLASS()
class UProjectDefinitionAcceptanceLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable)
	static bool ClickNotificationButton(const FString& Label);

	UFUNCTION(BlueprintCallable)
	static AActor* SpawnPIEFixture(AActor* Player, UObjectDefinition* Definition, FVector Location);

	UFUNCTION(BlueprintCallable)
	static AActor* SpawnPIECamera(AActor* Subject, const FTransform& Transform);

	UFUNCTION(BlueprintCallable)
	static UUserWidget* CreatePIEItemTooltip(APlayerController* Player);

	UFUNCTION(BlueprintCallable)
	static bool BindPIEItemTooltip(UUserWidget* Widget, UActorComponent* Inventory, FPrimaryAssetId ItemId);
};
