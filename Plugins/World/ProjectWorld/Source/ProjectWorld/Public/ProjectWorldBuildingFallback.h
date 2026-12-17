#pragma once

#include "Components/StaticMeshComponent.h"
#include "Interfaces/ProjectBuildingDetailHost.h"
#include "ProjectWorldBuildingFallback.generated.h"

UCLASS()
class PROJECTWORLD_API UProjectWorldBuildingFallback final : public UStaticMeshComponent, public IProjectBuildingDetailHost
{
    GENERATED_BODY()

public:
    UPROPERTY() FName CellId;
    UPROPERTY() FProjectBuildingDetailSpec Site;

    EProjectBuildingDetailState GetDetailState() const { return DetailState; }
    virtual const FProjectBuildingDetailSpec& GetDetailSpec() const override { return Site; }
    virtual UMaterialInterface* GetDetailMaterial() const override { return GetMaterial(0); }
    virtual bool SetDetailState(const FString& Revision, EProjectBuildingDetailState State) override;

protected:
    virtual void OnRegister() override;
    virtual void OnUnregister() override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    void AllowExistingPawnsToExit();
    void PawnMoved(USceneComponent* Component, EUpdateTransformFlags, ETeleportType);
    void ClearExitPermissions();

    TArray<TWeakObjectPtr<UPrimitiveComponent>> Exiting;
    EProjectBuildingDetailState DetailState = EProjectBuildingDetailState::Distant;
};
