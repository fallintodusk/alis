#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Sound/AmbientSound.h"
#include "ProjectProceduralAmbience.generated.h"

UCLASS()
class PROJECTSOUNDSYSTEM_API UProjectProceduralAmbienceRecipe : public UDataAsset
{
	GENERATED_BODY()

public:
	bool HasValidParameters() const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

	UPROPERTY(VisibleAnywhere, Category = "Generator", AssetRegistrySearchable)
	FName Id;

	UPROPERTY(VisibleAnywhere, Category = "Generator", AssetRegistrySearchable)
	bool bGenerated = false;

	UPROPERTY(VisibleAnywhere, Category = "Generator", AssetRegistrySearchable)
	int32 GeneratorVersion = 0;

	UPROPERTY(VisibleAnywhere, Category = "Generator", AssetRegistrySearchable)
	FString SourceJsonPath;

	UPROPERTY(VisibleAnywhere, Category = "Generator", AssetRegistrySearchable)
	FString SourceJsonHash;

	UPROPERTY(VisibleAnywhere, Category = "Mix")
	float OutputGainDb = 0.0f;

	UPROPERTY(VisibleAnywhere, Category = "Wind")
	float WindGain = 0.0f;

	UPROPERTY(VisibleAnywhere, Category = "Wind")
	float WindHighPassHz = 0.0f;

	UPROPERTY(VisibleAnywhere, Category = "Wind")
	float WindLowPassHz = 0.0f;

	UPROPERTY(VisibleAnywhere, Category = "Wind")
	float WindVariationHz = 0.0f;

	UPROPERTY(VisibleAnywhere, Category = "Birds")
	float BirdGain = 0.0f;

	UPROPERTY(VisibleAnywhere, Category = "Birds")
	float RavenGain = 0.0f;

	UPROPERTY(VisibleAnywhere, Category = "Birds")
	float BirdMinIntervalSeconds = 0.0f;

	UPROPERTY(VisibleAnywhere, Category = "Birds")
	float BirdMaxIntervalSeconds = 0.0f;

};

UCLASS()
class PROJECTSOUNDSYSTEM_API AProjectProceduralAmbience : public AAmbientSound
{
	GENERATED_BODY()

public:
	AProjectProceduralAmbience();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditInstanceOnly, Category = "Ambience")
	TObjectPtr<UProjectProceduralAmbienceRecipe> Recipe;
};
