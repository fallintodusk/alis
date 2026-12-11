#include "ProjectWorldBuildingSitesComponent.h"

#include "Engine/World.h"
#include "ProjectWorldCellSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogProjectWorldBuildingSites, Log, All);

namespace
{
    bool IsValidRing(const FProjectWorldSiteRing& Ring)
    {
        return Ring.Vertices.Num() >= 3 && !Ring.Vertices.ContainsByPredicate(
            [](const FVector2D& Vertex) { return Vertex.ContainsNaN(); });
    }

    bool IsValidFootprint(const TArray<FProjectWorldSitePolygon>& Footprint)
    {
        return !Footprint.IsEmpty() && !Footprint.ContainsByPredicate([](const FProjectWorldSitePolygon& Polygon)
        {
            return !IsValidRing(Polygon.Outer) || Polygon.Holes.ContainsByPredicate(
                [](const FProjectWorldSiteRing& Hole) { return !IsValidRing(Hole); });
        });
    }

    bool IsValidProjection(const FProjectWorldBuildingCellSites& Cell)
    {
        if (Cell.CellId.IsNone() || Cell.CanonicalResultHash.Len() != 64 || Cell.TerrainArtifactHash.Len() != 64)
        {
            return false;
        }
        TSet<FString> SiteIds;
        for (const FProjectWorldBuildingSite& Site : Cell.Sites)
        {
            if (Site.FeatureId.IsEmpty() || SiteIds.Contains(Site.FeatureId) || !IsValidFootprint(Site.Footprint) ||
                Site.ReferencePosition.ContainsNaN() || !FMath::IsFinite(Site.MaximumTerrainZ) ||
                Site.ReferencePosition.Z > Site.MaximumTerrainZ || Site.Volumes.IsEmpty())
            {
                return false;
            }
            SiteIds.Add(Site.FeatureId);
            for (const FProjectWorldSiteVolume& Volume : Site.Volumes)
            {
                if (Volume.VolumeId.IsEmpty() || Volume.SourceFeatureId.IsEmpty() || !IsValidFootprint(Volume.Footprint) ||
                    !FMath::IsFinite(Volume.MinimumHeightCm) || !FMath::IsFinite(Volume.TopHeightCm) ||
                    Volume.MinimumHeightCm < 0.0 || Volume.MinimumHeightCm >= Volume.TopHeightCm)
                {
                    return false;
                }
            }
        }
        return true;
    }
}

bool UProjectWorldBuildingSitesComponent::SetProjection(FProjectWorldBuildingCellSites InProjection)
{
    if (HasBegunPlay() || !IsValidProjection(InProjection))
    {
        return false;
    }
    Projection = MoveTemp(InProjection);
    return true;
}

void UProjectWorldBuildingSitesComponent::BeginPlay()
{
    Super::BeginPlay();
    UProjectWorldCellSubsystem* Cells = GetWorld()->GetSubsystem<UProjectWorldCellSubsystem>();
    if (Cells && (!IsValidProjection(Projection) || !Cells->RegisterBuildingSites(*this, Projection)))
    {
        UE_LOG(LogProjectWorldBuildingSites, Error, TEXT("World %s refused building site projection for cell %s"),
            *GetNameSafe(GetWorld()), *Projection.CellId.ToString());
    }
}

void UProjectWorldBuildingSitesComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UProjectWorldCellSubsystem* Cells = GetWorld()->GetSubsystem<UProjectWorldCellSubsystem>())
    {
        Cells->UnregisterBuildingSites(*this, Projection.CellId);
    }
    Super::EndPlay(EndPlayReason);
}
