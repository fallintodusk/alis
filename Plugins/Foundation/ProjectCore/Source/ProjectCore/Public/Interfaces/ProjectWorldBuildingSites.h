#pragma once

#include "CoreMinimal.h"
#include "ProjectWorldBuildingSites.generated.h"

USTRUCT()
struct PROJECTCORE_API FProjectWorldSiteRing
{
    GENERATED_BODY()

    UPROPERTY()
    TArray<FVector2D> Vertices;
};

// Open rings in Unreal world XY, in centimeters.
USTRUCT()
struct PROJECTCORE_API FProjectWorldSitePolygon
{
    GENERATED_BODY()

    UPROPERTY()
    FProjectWorldSiteRing Outer;

    UPROPERTY()
    TArray<FProjectWorldSiteRing> Holes;
};

USTRUCT()
struct PROJECTCORE_API FProjectWorldSiteVolume
{
    GENERATED_BODY()

    UPROPERTY()
    FString VolumeId;

    UPROPERTY()
    FString SourceFeatureId;

    UPROPERTY()
    TArray<FProjectWorldSitePolygon> Footprint;

    // Both heights are offsets from the eventual building base, in centimeters.
    UPROPERTY()
    double MinimumHeightCm = 0.0;

    UPROPERTY()
    double TopHeightCm = 0.0;
};

USTRUCT()
struct PROJECTCORE_API FProjectWorldBuildingSite
{
    GENERATED_BODY()

    UPROPERTY()
    FString FeatureId;

    UPROPERTY()
    TArray<FProjectWorldSitePolygon> Footprint;

    UPROPERTY()
    TArray<FProjectWorldSiteVolume> Volumes;

    // First footprint vertex in Unreal world XY, at the lowest supported Z.
    UPROPERTY()
    FVector ReferencePosition = FVector::ZeroVector;

    UPROPERTY()
    double MaximumTerrainZ = 0.0;
};

USTRUCT()
struct PROJECTCORE_API FProjectWorldBuildingCellSites
{
    GENERATED_BODY()

    UPROPERTY()
    FName CellId;

    UPROPERTY()
    FString CanonicalResultHash;

    UPROPERTY()
    FString TerrainArtifactHash;

    UPROPERTY()
    TArray<FProjectWorldBuildingSite> Sites;
};
