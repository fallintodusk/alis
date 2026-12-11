#pragma once

#include "Components/ActorComponent.h"
#include "Interfaces/ProjectWorldBuildingSites.h"
#include "ProjectWorldBuildingSitesComponent.generated.h"

// A World-owned cell host carries the cooked site projection through streaming.
UCLASS()
class PROJECTWORLD_API UProjectWorldBuildingSitesComponent final : public UActorComponent
{
    GENERATED_BODY()

public:
    bool SetProjection(FProjectWorldBuildingCellSites InProjection);

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    UPROPERTY()
    FProjectWorldBuildingCellSites Projection;
};
