#include "ProjectWorldBuildingSiteProjection.h"

#include "ConstrainedDelaunay2.h"
#include "Curve/GeneralPolygon2.h"
#include "Interfaces/ProjectWorldBuildingSites.h"
#include "ProjectWorldCanonicalBundle.h"
#include "ProjectWorldTerrainSurface.h"

namespace
{
    using namespace UE::Geometry;

    TConstArrayView<FVector2D> OpenRing(const TArray<FVector2D>& Ring)
    {
        const int32 Count = Ring.Num() > 1 && Ring[0] == Ring.Last() ? Ring.Num() - 1 : Ring.Num();
        return MakeArrayView(Ring.GetData(), Count);
    }

    FPolygon2d LocalRing(const TArray<FVector2D>& Ring, const FVector2D& Origin, bool bClockwise)
    {
        TArray<FVector2D> Points;
        for (const FVector2D& Point : OpenRing(Ring))
        {
            Points.Add(Point - Origin);
        }
        FPolygon2d Polygon(MoveTemp(Points));
        if (Polygon.IsClockwise() != bClockwise)
        {
            Polygon.Reverse();
        }
        return Polygon;
    }

    bool TriangulateFootprint(const FProjectWorldCanonicalPolygon& Source,
        TArray<FProjectWorldSurfaceTriangle>& Faces, double& FootprintArea, FString& Error)
    {
        if (OpenRing(Source.Outer).Num() < 3)
        {
            Error = TEXT("Building footprint has no outer polygon.");
            return false;
        }
        const FVector2D Origin = Source.Outer[0];
        FGeneralPolygon2d Polygon(LocalRing(Source.Outer, Origin, false));
        for (const TArray<FVector2D>& Hole : Source.Holes)
        {
            if (OpenRing(Hole).Num() < 3 || !Polygon.AddHole(LocalRing(Hole, Origin, true)))
            {
                Error = TEXT("Building footprint has an invalid hole.");
                return false;
            }
        }
        FootprintArea = Polygon.SignedArea();
        const double Tolerance = FMath::Max(1.e-7, FootprintArea * 1.e-8);
        if (!FMath::IsFinite(FootprintArea) || FootprintArea <= Tolerance)
        {
            Error = TEXT("Building footprint has no positive area.");
            return false;
        }

        TArray<FVector2d> Vertices;
        double TriangulatedArea = 0.0;
        for (const FIndex3i& Triangle : ConstrainedDelaunayTriangulateWithVertices(Polygon, Vertices))
        {
            const FVector2D Points[]{Vertices[Triangle.A] + Origin, Vertices[Triangle.B] + Origin,
                Vertices[Triangle.C] + Origin};
            Faces.Add(FProjectWorldSurfaceTriangle{{FVector(Points[0], 0), FVector(Points[1], 0), FVector(Points[2], 0)}});
            TriangulatedArea += FMath::Abs(FVector2D::CrossProduct(Points[1] - Points[0], Points[2] - Points[0])) * 0.5;
        }
        if (!FMath::IsNearlyEqual(TriangulatedArea, FootprintArea, Tolerance))
        {
            Error = TEXT("Building footprint triangulation does not cover its area.");
            return false;
        }
        return true;
    }

    bool AccumulateSupport(const FProjectWorldCanonicalCell& Cell, const FProjectWorldCanonicalPolygon& Source,
        double& Minimum, double& Maximum, FString& Error)
    {
        TArray<FProjectWorldSurfaceTriangle> Faces, Terrain;
        double FootprintArea;
        if (!TriangulateFootprint(Source, Faces, FootprintArea, Error))
        {
            return false;
        }
        double SupportedArea = 0.0;
        TArray<FVector2D> Overlap;
        for (const FProjectWorldSurfaceTriangle& Foot : Faces)
        {
            FBox2D Bounds(ForceInit);
            for (const FVector& Point : Foot.Points)
            {
                Bounds += FVector2D(Point);
            }
            if (!ProjectWorldTerrainSurface::Triangles(Cell, Bounds, Terrain, Error))
            {
                return false;
            }
            for (const FProjectWorldSurfaceTriangle& Ground : Terrain)
            {
                if (!ProjectWorldTerrainSurface::IntersectXY(Ground, Foot, Overlap, Error))
                {
                    return false;
                }
                const double Area = ProjectWorldTerrainSurface::Area(Overlap);
                if (Area <= UE_DOUBLE_SMALL_NUMBER)
                {
                    continue;
                }
                SupportedArea += Area;
                for (const FVector2D& Point : Overlap)
                {
                    double Height;
                    if (!ProjectWorldTerrainSurface::Height(Ground, Point, Height, Error))
                    {
                        return false;
                    }
                    Minimum = FMath::Min(Minimum, Height);
                    Maximum = FMath::Max(Maximum, Height);
                }
            }
        }
        if (!FMath::IsNearlyEqual(SupportedArea, FootprintArea, FMath::Max(1.e-7, FootprintArea * 1.e-8)))
        {
            Error = TEXT("Building footprint lacks complete terrain support from its owning cell.");
            return false;
        }
        return true;
    }

    TArray<FProjectWorldSitePolygon> ToWorldFootprint(const FProjectWorldCanonicalBundle& Bundle,
        const TArray<FProjectWorldCanonicalPolygon>& Polygons)
    {
        const auto ToWorldRing = [&Bundle](const TArray<FVector2D>& Source)
        {
            FProjectWorldSiteRing Ring;
            for (const FVector2D& Point : OpenRing(Source))
            {
                Ring.Vertices.Emplace(FProjectWorldCanonicalLoader::CanonicalToUnreal(Bundle, FVector(Point, 0)));
            }
            return Ring;
        };
        TArray<FProjectWorldSitePolygon> Result;
        for (const FProjectWorldCanonicalPolygon& Source : Polygons)
        {
            FProjectWorldSitePolygon& Polygon = Result.AddDefaulted_GetRef();
            Polygon.Outer = ToWorldRing(Source.Outer);
            for (const TArray<FVector2D>& Hole : Source.Holes)
            {
                Polygon.Holes.Add(ToWorldRing(Hole));
            }
        }
        return Result;
    }
}

bool ProjectWorldBuildingSiteProjection::Build(const FProjectWorldCanonicalBundle& Bundle, const FString& CellId,
    TConstArrayView<FString> FeatureIds, FProjectWorldBuildingCellSites& Out, FString& Error)
{
    Error.Reset();
    const FProjectWorldCanonicalCell* Cell = Bundle.Cells.FindByPredicate(
        [&CellId](const FProjectWorldCanonicalCell& Candidate) { return Candidate.CellId == CellId; });
    if (!Cell || Bundle.CompileResultHash.Len() != 64 || Cell->Terrain.ArtifactHash.Len() != 64)
    {
        Error = TEXT("Building site projection requires an accepted canonical cell and terrain.");
        return false;
    }
    FProjectWorldBuildingCellSites Result;
    Result.CellId = FName(*CellId);
    Result.CanonicalResultHash = Bundle.CompileResultHash;
    Result.TerrainArtifactHash = Cell->Terrain.ArtifactHash;

    TArray<FString> SortedIds(FeatureIds);
    SortedIds.Sort();
    for (int32 Index = 0; Index < SortedIds.Num(); ++Index)
    {
        const FString& FeatureId = SortedIds[Index];
        const FProjectWorldCanonicalFeature* Feature = Bundle.Features.Find(FeatureId);
        if ((Index > 0 && FeatureId == SortedIds[Index - 1]) || !Feature || Feature->FeatureClass != TEXT("building") ||
            Feature->OwnerCellId != CellId || !Cell->OwnedFeatureIds.Contains(FeatureId) ||
            Feature->GeometryPolygons.IsEmpty() || Feature->BuildingVolumes.IsEmpty())
        {
            Error = FString::Printf(TEXT("Duplicate or non-authoritative building site %s in cell %s."), *FeatureId, *CellId);
            return false;
        }
        double Minimum = TNumericLimits<double>::Max();
        double Maximum = -TNumericLimits<double>::Max();
        FProjectWorldBuildingSite& Site = Result.Sites.AddDefaulted_GetRef();
        Site.FeatureId = FeatureId;
        int32 PhysicalPolygonCount = 0;
        bool bSameOutline = true;
        for (const FProjectWorldCanonicalBuildingVolume& Source : Feature->BuildingVolumes)
        {
            if (Source.GeometryPolygons.IsEmpty())
            {
                Error = FString::Printf(TEXT("Building %s volume %s has no footprint."), *FeatureId, *Source.VolumeId);
                return false;
            }
            for (const FProjectWorldCanonicalPolygon& Polygon : Source.GeometryPolygons)
            {
                if (!AccumulateSupport(*Cell, Polygon, Minimum, Maximum, Error))
                {
                    Error = FString::Printf(TEXT("%s volume %s: %s"), *FeatureId, *Source.VolumeId, *Error);
                    return false;
                }
                bSameOutline = bSameOutline && Feature->GeometryPolygons.IsValidIndex(PhysicalPolygonCount) &&
                    Feature->GeometryPolygons[PhysicalPolygonCount].Outer == Polygon.Outer &&
                    Feature->GeometryPolygons[PhysicalPolygonCount].Holes == Polygon.Holes;
                ++PhysicalPolygonCount;
            }
            FProjectWorldSiteVolume& Volume = Site.Volumes.AddDefaulted_GetRef();
            Volume.VolumeId = Source.VolumeId;
            Volume.SourceFeatureId = Source.SourceFeatureId;
            Volume.MinimumHeightCm = Source.MinHeightMeters * 100.0;
            Volume.TopHeightCm = Source.HeightMeters * 100.0;
            Volume.Footprint = ToWorldFootprint(Bundle, Source.GeometryPolygons);
        }
        // The compiler normally concatenates the volume polygons to form the logical outline.
        if (!bSameOutline || PhysicalPolygonCount != Feature->GeometryPolygons.Num())
        {
            for (const FProjectWorldCanonicalPolygon& Polygon : Feature->GeometryPolygons)
            {
                TArray<FProjectWorldSurfaceTriangle> Faces;
                double Area;
                if (!TriangulateFootprint(Polygon, Faces, Area, Error))
                {
                    Error = FeatureId + TEXT(": ") + Error;
                    return false;
                }
            }
        }
        Site.Footprint = ToWorldFootprint(Bundle, Feature->GeometryPolygons);
        Site.ReferencePosition = FProjectWorldCanonicalLoader::CanonicalToUnreal(Bundle,
            FVector(Feature->GeometryPolygons[0].Outer[0], Minimum));
        Site.MaximumTerrainZ = FProjectWorldCanonicalLoader::CanonicalToUnreal(Bundle, FVector(0, 0, Maximum)).Z;
    }
    Out = MoveTemp(Result);
    return true;
}
