#pragma once

#include "CoreMinimal.h"

struct FProjectWorldCanonicalBundle;
struct FProjectWorldBuildingCellSites;

namespace ProjectWorldBuildingSiteProjection
{
    // Project the requested, fully terrain-supported sites from one canonical cell.
    PROJECTWORLDEDITOR_API bool Build(const FProjectWorldCanonicalBundle& Bundle, const FString& CellId,
        TConstArrayView<FString> FeatureIds, FProjectWorldBuildingCellSites& Out, FString& Error);
}
