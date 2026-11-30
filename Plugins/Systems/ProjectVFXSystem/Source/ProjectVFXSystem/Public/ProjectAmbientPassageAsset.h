#pragma once

#include "Engine/DataAsset.h"
#include "ProjectAmbientPassageAsset.generated.h"

class UNiagaraSystem;

USTRUCT()
struct FProjectAmbientPassageBand
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Count = 0;

	UPROPERTY()
	float Distance = 0;

	UPROPERTY()
	float Speed = 0;

	UPROPERTY()
	FVector Spread = FVector::ZeroVector;

	UPROPERTY()
	FVector2D Interval = FVector2D::ZeroVector;

	UPROPERTY()
	float FirstDelay = 0;

	UPROPERTY()
	float MaxPlayerSpeed = 0;

	UPROPERTY()
	float MaxLead = 0;
};

UCLASS()
class PROJECTVFXSYSTEM_API UProjectAmbientPassageAsset final : public UDataAsset
{
	GENERATED_BODY()

public:
	static constexpr int32 MaxBands = 2;

	UPROPERTY(VisibleAnywhere, Category = "Passage")
	TObjectPtr<UNiagaraSystem> Effect;

	UPROPERTY()
	float Lifetime = 0;

	UPROPERTY()
	TArray<FProjectAmbientPassageBand> Bands;
};
