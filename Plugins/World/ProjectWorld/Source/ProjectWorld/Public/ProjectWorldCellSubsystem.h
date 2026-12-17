#pragma once

#include "Interfaces/ProjectWorldCellFeed.h"
#include "Subsystems/WorldSubsystem.h"
#include "ProjectWorldCellSubsystem.generated.h"

enum class EProjectMessagePublishResult : uint8;
class UProjectWorldBuildingSitesComponent;

UCLASS()
class PROJECTWORLD_API UProjectWorldCellSubsystem final : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    // The result describes notification delivery. An accepted cell revision is committed before publication.
    EProjectMessagePublishResult CommitCellChange(FName CellId, bool bAvailable);
    bool ReadIfChanged(int64 PreviousRevision, FProjectWorldCellSnapshot& OutSnapshot) const;

protected:
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
    friend class UProjectWorldBuildingSitesComponent;
    friend class UProjectWorldBuildingFallback;

    bool SetDetailHost(class UProjectWorldBuildingFallback& Host, bool bRegister);
    EProjectMessagePublishResult PublishChange(FName CellId, bool bAvailable);

    bool RegisterBuildingSites(UProjectWorldBuildingSitesComponent& Owner, const FProjectWorldBuildingCellSites& Sites);
    void UnregisterBuildingSites(UProjectWorldBuildingSitesComponent& Owner, FName CellId);
    EProjectMessagePublishResult CommitCellRevision(FName CellId, bool bAvailable);

    FProjectWorldCellSnapshot Snapshot;
    TMap<FName, TWeakObjectPtr<UProjectWorldBuildingSitesComponent>> SiteOwners;
};
