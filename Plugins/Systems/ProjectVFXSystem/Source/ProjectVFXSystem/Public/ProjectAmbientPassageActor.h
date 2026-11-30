#pragma once

#include "GameFramework/Actor.h"
#include "ProjectAmbientPassageActor.generated.h"

class UNiagaraComponent;
class UProjectAmbientPassageAsset;

UCLASS()
class PROJECTVFXSYSTEM_API AProjectAmbientPassageActor final : public AActor
{
	GENERATED_BODY()

public:
	AProjectAmbientPassageActor();

	UPROPERTY(EditAnywhere, Category = "Passage")
	TObjectPtr<UProjectAmbientPassageAsset> Passage;

protected:
	void BeginPlay() override;
	void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FActiveBand
	{
		FTimerHandle Timer;
		TWeakObjectPtr<UNiagaraComponent> Component;
	};

	void Launch(int32 Index);
	void Schedule(int32 Index, float Delay);
	TArray<FActiveBand> ActiveBands;
};
