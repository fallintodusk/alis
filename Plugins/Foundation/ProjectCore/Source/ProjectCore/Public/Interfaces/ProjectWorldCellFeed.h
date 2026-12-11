#pragma once

#include "CoreMinimal.h"
#include "Interfaces/ProjectWorldBuildingSites.h"
#include "ProjectWorldCellFeed.generated.h"

class UWorld;

USTRUCT()
struct PROJECTCORE_API FProjectWorldCellNotice
{
    GENERATED_BODY()

    UPROPERTY()
    bool bAvailable = false;

    static FName Topic() { return TEXT("Project.World.Cell.Changed"); }
};

struct FProjectWorldCellSnapshot
{
    int64 Revision = 0;
    TMap<FName, int64> AvailableCells;
    TMap<FName, TSharedPtr<const FProjectWorldBuildingCellSites>> BuildingSites;
};

class IProjectWorldCellFeed
{
public:
    virtual ~IProjectWorldCellFeed() = default;
    static FName ServiceKey() { return TEXT("ProjectWorldCellFeed"); }

    virtual bool ReadIfChanged(const UWorld& World, int64 PreviousRevision,
        FProjectWorldCellSnapshot& OutSnapshot) const = 0;
};
