#pragma once

#include "Interfaces/ProjectWorldCellFeed.h"
#include "Subsystems/WorldSubsystem.h"
#include "ProjectBuildingCellSubsystem.generated.h"

UCLASS()
class PROJECTBUILDINGASSEMBLY_API UProjectBuildingCellSubsystem final : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;

    const FProjectWorldCellSnapshot& GetCells() const { return Cells; }

protected:
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
    void Reconcile();

    FDelegateHandle Subscription;
    FProjectWorldCellSnapshot Cells;
    float TimeToReconcile = 0.0f;
};
