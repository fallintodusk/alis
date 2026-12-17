#pragma once

#include "ProjectWorldBuildingSelection.h"
#include "Interfaces/ProjectBuildingDetailHost.h"

namespace ProjectWorldBuildingSiteProjection
{
    struct FProjection
    {
        FProjectBuildingDetailSpec Site;
        FTransform FarTransform;
    };

    bool MatchPrism(const TArray<FVector>& Original, const TArray<FVector>& Emitted, double ToleranceCm, FBox& Bounds);
    bool Describe(const FProjectWorldLayerInputs& Inputs, const ProjectWorldBuildingSelection::FSet& Set,
        TMap<FString, FProjection>& Sites, FString& Error);
    bool Matches(const AActor& Actor, const ProjectWorldBuildingSelection::FSelected& Selected,
        const FProjection& Projection, UMaterialInterface* Material);
    bool Write(AActor& Actor, const ProjectWorldBuildingSelection::FSelected& Selected,
        const FProjection& Projection, UMaterialInterface* Material, FString& Error);
}
