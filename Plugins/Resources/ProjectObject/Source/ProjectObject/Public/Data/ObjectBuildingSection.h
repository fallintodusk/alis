#pragma once

#include "CoreMinimal.h"
#include "ObjectBuildingSection.generated.h"

USTRUCT()
struct PROJECTOBJECT_API FObjectBuildingSection
{
    GENERATED_BODY()

    UPROPERTY()
    double FloorHeightMeters = 0;

    UPROPERTY()
    int32 EntranceBay = INDEX_NONE;

    bool IsValid() const
    {
        return FMath::IsFinite(FloorHeightMeters) && FloorHeightMeters > 0 && EntranceBay >= 0;
    }
};
