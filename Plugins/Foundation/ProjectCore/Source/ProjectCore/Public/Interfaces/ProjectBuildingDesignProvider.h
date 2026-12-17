#pragma once

#include "CoreMinimal.h"
#include "UObject/PrimaryAssetId.h"
#include "UObject/SoftObjectPath.h"

struct FProjectBuildingDesign
{
    double FloorHeightMeters = 0;
    int32 EntranceBay = INDEX_NONE;
    TMap<FName, FSoftObjectPath> Modules;
};

class PROJECTCORE_API IProjectBuildingDesignProvider
{
public:
    static FName ServiceKey();
    virtual ~IProjectBuildingDesignProvider() = default;
    virtual bool ReadDesign(const FPrimaryAssetId& Id, FProjectBuildingDesign& Out, FString& Error) const = 0;
};
