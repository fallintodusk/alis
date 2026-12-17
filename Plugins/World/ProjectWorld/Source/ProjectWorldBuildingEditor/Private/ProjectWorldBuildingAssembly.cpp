#include "ProjectWorldBuildingAssembly.h"
#include "ProjectWorldCanonicalBundle.h"
#include "ProjectWorldAuthoredOverlay.h"
#include "ProjectWorldGeneratedActors.h"
#include "Polygon2.h"
#include "LevelInstance/LevelInstanceSubsystem.h"

namespace ProjectWorldBuildingAssembly
{
    namespace
    {
        using namespace UE::Geometry;

        FPolygon2d OpenRing(const TArray<FVector2D>& Ring)
        {
            FPolygon2d Polygon(Ring);
            if (Polygon.VertexCount() > 1 && Ring[0] == Ring.Last())
                Polygon.RemoveVertex(Polygon.VertexCount() - 1);
            return Polygon;
        }

        bool RibbonTouches(const TArray<FVector2D>& Line, double Radius,
            const FPolygon2d& Footprint, const FBox2D& SearchBounds)
        {
            for (int32 I = 1; I < Line.Num(); ++I)
            {
                FBox2D SegmentBounds(ForceInit);
                SegmentBounds += Line[I - 1];
                SegmentBounds += Line[I];
                if (!SegmentBounds.Intersect(SearchBounds)) continue;

                const FSegment2d Axis(Line[I - 1], Line[I]);
                if (Footprint.Intersects(Axis)) return true;
                // Closest points on two disjoint segments include at least one endpoint.
                const double RadiusSq = Radius * Radius;
                if (Footprint.DistanceSquared(Line[I - 1]) <= RadiusSq ||
                    Footprint.DistanceSquared(Line[I]) <= RadiusSq) return true;
                for (const FVector2D& Corner : Footprint.GetVertices())
                    if (Axis.DistanceSquared(Corner) <= RadiusSq) return true;
            }
            return false;
        }

        bool ClearOfCellWater(const FProjectWorldCanonicalBundle& Bundle, const TArray<FString>& FeatureIds,
            const FPolygon2d& Footprint, const FBox2D& Bounds, FString& Error, bool* Contact = nullptr)
        {
            for (const FString& Id : FeatureIds)
            {
                const auto* Feature = Bundle.Features.Find(Id);
                if (!Feature) { Error = TEXT("Missing canonical cell feature for Water admission: ") + Id; return false; }
                if (Feature->FeatureClass != TEXT("water")) continue;
                if (!Feature->GeometryPolygons.IsEmpty())
                {
                    for (const auto& Polygon : Feature->GeometryPolygons)
                    {
                        if (!FBox2D(Polygon.Outer).Intersect(Bounds) || !OpenRing(Polygon.Outer).Overlaps(Footprint))
                            continue;
                        if (Polygon.Holes.ContainsByPredicate([&](const auto& Hole) { return OpenRing(Hole).Contains(Footprint); }))
                            continue;
                        if (Contact) *Contact = true;
                        Error = TEXT("Fitted foundation touches mapped Water.");
                        return false;
                    }
                    continue;
                }
                if (!FMath::IsFinite(Feature->WidthMeters) || Feature->WidthMeters <= 0)
                {
                    Error = TEXT("Water ribbon has unknown physical width.");
                    return false;
                }
                const double Radius = Feature->WidthMeters * 0.5;
                const FBox2D SearchBounds = Bounds.ExpandBy(Radius);
                bool bContact = false;
                if (Feature->GeometryType == TEXT("LineString") && Feature->GeometryPoints.Num() >= 2)
                    bContact = RibbonTouches(Feature->GeometryPoints, Radius, Footprint, SearchBounds);
                else if (Feature->GeometryType == TEXT("MultiLineString") && !Feature->GeometryParts.IsEmpty())
                    bContact = Feature->GeometryParts.ContainsByPredicate([&](const auto& Part) {
                        return RibbonTouches(Part, Radius, Footprint, SearchBounds);
                    });
                else
                {
                    Error = TEXT("Water has no supported canonical footprint.");
                    return false;
                }
                if (bContact) { if (Contact) *Contact = true; Error = TEXT("Fitted foundation touches mapped Water."); return false; }
            }
            return true;
        }
    }

    static bool RectangleSupport(const TArray<FProjectWorldSurfaceTriangle>& Surface, const TArray<FVector2D>& Quad,
        double ExpectedArea, double& Minimum, double& Maximum, double& Area, FString& Error, double* MaxGrade = nullptr)
    {
        const int Faces[2][3]={{0,2,1},{0,3,2}};
        Minimum = MAX_dbl;
        Maximum = -MAX_dbl;
        Area = 0;
        if (MaxGrade) *MaxGrade = 0;
        for (const auto& Face : Faces)
        {
            FProjectWorldSurfaceTriangle Foot;
            for (int I=0;I<3;++I) Foot.Points[I]=FVector(Quad[Face[I]],0);
            for (const auto& Ground : Surface)
            {
                TArray<FVector2D> Overlap;
                if (!ProjectWorldTerrainSurface::IntersectXY(Ground,Foot,Overlap,Error)) return false;
                const double PieceArea=ProjectWorldTerrainSurface::Area(Overlap);
                if (PieceArea<=0) continue;
                Area += PieceArea;
                if (MaxGrade)
                {
                    const FVector Normal = FVector::CrossProduct(Ground.Points[1] - Ground.Points[0], Ground.Points[2] - Ground.Points[0]);
                    const double Grade = Normal.Size2D() / FMath::Abs(Normal.Z);
                    if (!FMath::IsFinite(Grade)) { Error = TEXT("Unknown entrance approach grade."); return false; }
                    *MaxGrade = FMath::Max(*MaxGrade, Grade);
                }
                for (const auto& P : Overlap)
                {
                    double Z=0;
                    if (!ProjectWorldTerrainSurface::Height(Ground,P,Z,Error) || !FMath::IsFinite(Z))
                        { Error = TEXT("Unknown physical Terrain support."); return false; }
                    Minimum=FMath::Min(Minimum,Z);Maximum=FMath::Max(Maximum,Z);
                }
            }
        }
        if (!FMath::IsFinite(Minimum) || !FMath::IsFinite(Maximum) ||
            FMath::Abs(Area-ExpectedArea)>FMath::Max(1.e-7,ExpectedArea*1.e-8))
            { Error = TEXT("Terrain triangles do not completely cover the foundation."); return false; }
        return true;
    }

    EAccessResult FitEntranceAccess(const FProjectWorldCanonicalBundle& Bundle, const FProjectWorldCanonicalCell& Cell,
        const FProjectWorldAuthoredOverlaySet& Overlays, FPrepared& Fit, FString& Error)
    {
        using namespace UE::Geometry;
        const double Width = Fit.Plan.EntranceWidth;
        const double Depth = ProjectBuildingAssembly::EntranceApproachDepth;
        const double Left = Fit.Plan.EntranceCenter - Width / 2;
        TArray<FVector2D> Corners;
        FBox2D Bounds(ForceInit);
        for (const FVector2D Local : {FVector2D(Left, 0), FVector2D(Left + Width, 0),
            FVector2D(Left + Width, -Depth), FVector2D(Left, -Depth)})
        {
            const FVector2D Point(FProjectWorldCanonicalLoader::UnrealToCanonical(Bundle,
                Fit.Transform.TransformPosition(FVector(Local * 100, 0))));
            if (!(Point.X > Cell.Bounds.X && Point.X < Cell.Bounds.Z && Point.Y > Cell.Bounds.Y && Point.Y < Cell.Bounds.W))
            { Error = TEXT("Approach extends beyond the supported cell."); return EAccessResult::KeepMassing; }
            Corners.Add(Point);
            Bounds += Point;
        }
        if (!Bundle.MaximumRoadRadiusMeters.IsSet()) { Error = TEXT("Unknown road reach for approach clearance."); return EAccessResult::InvalidInput; }
        const FBox2D SearchCells = Bounds.ExpandBy(Bundle.MaximumRoadRadiusMeters.GetValue());
        if (SearchCells.Min.X <= Cell.Bounds.X || SearchCells.Min.Y <= Cell.Bounds.Y ||
            SearchCells.Max.X >= Cell.Bounds.Z || SearchCells.Max.Y >= Cell.Bounds.W)
        { Error = TEXT("Approach requires adjacent-cell road clearance."); return EAccessResult::KeepMassing; }
        const FPolygon2d Envelope(Corners);
        bool bWaterContact = false;
        if (!ClearOfCellWater(Bundle, Cell.OwnedFeatureIds, Envelope, Bounds, Error, &bWaterContact) ||
            !ClearOfCellWater(Bundle, Cell.ReferencedFeatureIds, Envelope, Bounds, Error, &bWaterContact)) return bWaterContact ? EAccessResult::KeepMassing : EAccessResult::InvalidInput;
        const auto Touches = [&](const auto& Polygon)
        {
            return FBox2D(Polygon.Outer).Intersect(Bounds) && OpenRing(Polygon.Outer).Overlaps(Envelope);
        };
        // Owned and referenced features together include geometry crossing into this canonical cell.
        TArray<FString> Obstacles = Cell.OwnedFeatureIds;
        Obstacles.Append(Cell.ReferencedFeatureIds);
        for (const FString& Id : Obstacles)
        {
            if (Id == Fit.FeatureId) continue;
            const auto* Found = Bundle.Features.Find(Id);
            if (!Found) { Error = TEXT("Missing mapped approach feature: ") + Id; return EAccessResult::InvalidInput; }
            const auto& Feature = *Found;
            bool bContact = false;
            if (Feature.FeatureClass == TEXT("building") || Feature.FeatureClass == TEXT("constructed_surface"))
            {
                bContact = Feature.GeometryPolygons.ContainsByPredicate(Touches);
                for (const auto& Volume : Feature.BuildingVolumes)
                    bContact |= Volume.GeometryPolygons.ContainsByPredicate(Touches);
                if (Feature.GeometryPolygons.IsEmpty()) { Error = TEXT("Missing mapped obstacle polygon: ") + Id; return EAccessResult::InvalidInput; }
            }
            else if (Feature.FeatureClass == TEXT("road"))
            {
                const double Radius = Feature.WidthMeters / 2;
                if (!FMath::IsFinite(Radius) || Radius <= 0) { Error = TEXT("Unknown road width: ") + Id; return EAccessResult::InvalidInput; }
                const FBox2D Search = Bounds.ExpandBy(Radius);
                if (Feature.GeometryType == TEXT("LineString")) bContact = RibbonTouches(Feature.GeometryPoints, Radius, Envelope, Search);
                else if (Feature.GeometryType == TEXT("MultiLineString")) bContact = Feature.GeometryParts.ContainsByPredicate(
                    [&](const auto& Part) { return RibbonTouches(Part, Radius, Envelope, Search); });
                else { Error = TEXT("Unknown road footprint: ") + Id; return EAccessResult::InvalidInput; }
            }
            if (bContact) { Error = TEXT("Entrance approach overlaps mapped geometry: ") + Id; return EAccessResult::KeepMassing; }
        }
        for (const auto& Overlay : Overlays.Overlays)
        {
            FBox2D Protected(ForceInit);
            if (Overlay.Anchor.Kind == EProjectWorldAnchorKind::Mask)
            {
                if (!Overlay.Anchor.Excludes.Contains(TEXT("buildings"))) continue;
                const auto& B = Overlay.Anchor.BoundsMeters;
                Protected = FBox2D(FVector2D(B.X, B.Y), FVector2D(B.Z, B.W));
            }
            else
            {
                FProjectWorldAnchorResolution Anchor;
                FBox Placed(ForceInit);
                if (!ProjectWorldAuthoredOverlay::Resolve(Bundle, Overlays, Overlay, Anchor, Error)) return EAccessResult::InvalidInput;
                if (!ULevelInstanceSubsystem::GetLevelInstanceBoundsFromPackage(FTransform(Anchor.WorldRotation, Anchor.WorldLocation),
                    FName(*Overlay.AuthoredPackage), Placed) || !Placed.IsValid || Placed.GetExtent().ContainsNaN())
                { Error = TEXT("Unknown protected level extent: ") + Overlay.OverlayId; return EAccessResult::InvalidInput; }
                Protected += FVector2D(FProjectWorldCanonicalLoader::UnrealToCanonical(Bundle, Placed.Min));
                Protected += FVector2D(FProjectWorldCanonicalLoader::UnrealToCanonical(Bundle, Placed.Max));
            }
            if (Protected.Intersect(Bounds)) { Error = TEXT("Entrance approach overlaps protected extent: ") + Overlay.OverlayId; return EAccessResult::KeepMassing; }
        }
        double Minimum, Maximum, Area, Grade;
        TArray<FProjectWorldSurfaceTriangle> Surface;
        if (!ProjectWorldTerrainSurface::Triangles(Cell, Bounds, Surface, Error) ||
            !RectangleSupport(Surface, Corners, Width * Depth, Minimum, Maximum, Area, Error, &Grade)) return EAccessResult::InvalidInput;
        const double StepDepth = 2 * ProjectBuildingAssembly::EntranceTreadDepth;
        Corners[2] = FMath::Lerp(Corners[1], Corners[2], StepDepth / Depth);
        Corners[3] = FMath::Lerp(Corners[0], Corners[3], StepDepth / Depth);
        if (!RectangleSupport(Surface, Corners, Width * StepDepth, Minimum, Maximum, Area, Error)) return EAccessResult::InvalidInput;
        const FVector2D Threshold = (Corners[0] + Corners[1]) / 2;
        double ThresholdZ;
        if (ProjectWorldTerrainSurface::TrySampleField(Surface, Threshold, ProjectWorldTerrainSurface::MaximumFieldTriangles, ThresholdZ, Error)
                != ProjectWorldTerrainSurface::EFieldSampleResult::Sampled)
        { Error = TEXT("Missing final ground at the entrance threshold. ") + Error; return EAccessResult::InvalidInput; }
        std::string Why;
        Fit.Approach = FVector4d(ThresholdZ - Fit.SupportMaximum, Minimum - Fit.SupportMaximum, Maximum - Fit.SupportMaximum, Grade);
        if (!ProjectBuildingAssembly::FitEntrance(Fit.Input, Fit.Approach.X, Fit.Approach.Y, Fit.Approach.Z, Fit.Approach.W, Fit.Plan, Why))
        {
            Error = FString::Printf(TEXT("%s (tread ground %.3f..%.3f m relative to foundation, approach grade %.3f)."),
                UTF8_TO_TCHAR(Why.c_str()), Minimum - Fit.SupportMaximum, Maximum - Fit.SupportMaximum, Grade);
            return EAccessResult::KeepMassing;
        }
        return EAccessResult::Admitted;
    }

    bool PrepareShell(const FProjectWorldCanonicalBundle& Bundle,const FProjectWorldCanonicalCell& Cell,
        const FProjectWorldAuthoredOverlaySet& Overlays,const FString& FeatureId,
        const ProjectBuildingAssembly::FKit& Kit,FPrepared& Out,FString& Error)
    {
        Out={};FPrepared Candidate;const auto* Feature=Bundle.Features.Find(FeatureId);
        const auto Refuse=[&](const TCHAR* Reason){Error=Reason;return false;};
        if (!Feature || Feature->FeatureClass!=TEXT("building") || Feature->OwnerCellId!=Cell.CellId ||
            !Cell.OwnedFeatureIds.Contains(FeatureId) || Feature->BuildingVolumes.Num()!=1 ||
            Feature->CivilGrade.IsSet() || Feature->ConstructedSurface.IsSet())
            return Refuse(TEXT("Prototype requires one ordinary owned building volume without a civil-grade exception."));
        for (const auto& Overlay : Overlays.Overlays)
            if (Overlay.Anchor.Kind==EProjectWorldAnchorKind::Feature && Overlay.Anchor.FeatureId==FeatureId)
                return Refuse(TEXT("Selected building has protected authored content."));
        const auto& Volume=Feature->BuildingVolumes[0];
        if (Volume.MinHeightMeters!=0 || Volume.GeometryPolygons.Num()!=1 ||
            !Volume.GeometryPolygons[0].Holes.IsEmpty())
            return Refuse(TEXT("Prototype does not support elevated, multipart or holed building volumes."));
        TArray<FVector2D> Ring=Volume.GeometryPolygons[0].Outer;
        if (Ring.Num()==5 && Ring[0].Equals(Ring.Last(),1.e-8)) Ring.Pop();
        if (Ring.Num()!=4) return Refuse(TEXT("Prototype requires a four-corner rectangular volume."));
        double Signed=0;
        for (int I=0;I<4;++I)
        {
            const auto& P=Ring[I];const auto& Q=Ring[(I+1)%4];Signed+=(P.X-Ring[0].X)*(Q.Y-Ring[0].Y)-(P.Y-Ring[0].Y)*(Q.X-Ring[0].X);
            if (P.ContainsNaN() || P.X<=Cell.Bounds.X || P.X>=Cell.Bounds.Z || P.Y<=Cell.Bounds.Y || P.Y>=Cell.Bounds.W)
                return Refuse(TEXT("Building volume lacks complete single-cell support."));
        }
        if (Signed>0) Swap(Ring[1],Ring[3]);
        const double Width=FVector2D::Distance(Ring[0],Ring[1]);
        if (Width<1) return Refuse(TEXT("Building rectangle is degenerate."));
        const FVector2D U=(Ring[1]-Ring[0])/Width,V(U.Y,-U.X);
        const double Depth=FVector2D::DotProduct(Ring[3]-Ring[0],V);
        const double Inset=FMath::Max(.03,2*Bundle.CoordinateQuantizationMeters);
        if (Depth<=2*Inset || FVector2D::Distance(Ring[3],Ring[0]+V*Depth)>Inset/2 ||
            FVector2D::Distance(Ring[2],Ring[0]+U*Width+V*Depth)>Inset/2)
            return Refuse(TEXT("Building departs from the supported inscribed rectangle."));
        const FVector2D Origin=Ring[0]+(U+V)*Inset;
        const double W=Width-2*Inset,D=Depth-2*Inset;
        Candidate.Footprint={Origin,Origin+U*W,Origin+U*W+V*D,Origin+V*D};
        FBox2D Bounds(ForceInit);
        for (const auto& P : Candidate.Footprint)
        {
            for (int I=0;I<4;++I)
                if (FVector2D::CrossProduct(Ring[(I+1)%4]-Ring[I],P-Ring[I])>1.e-8)
                    return Refuse(TEXT("Fitted building is not inside its complete original volume."));
            Bounds+=P;
        }
        const UE::Geometry::FPolygon2d Fitted(Candidate.Footprint);
        if (!ClearOfCellWater(Bundle, Cell.OwnedFeatureIds, Fitted, Bounds, Error) ||
            !ClearOfCellWater(Bundle, Cell.ReferencedFeatureIds, Fitted, Bounds, Error)) return false;
        double Minimum, Maximum, Area;
        TArray<FProjectWorldSurfaceTriangle> Foundation;
        if (!ProjectWorldTerrainSurface::Triangles(Cell,Bounds,Foundation,Error) ||
            !RectangleSupport(Foundation,Candidate.Footprint,W*D,Minimum,Maximum,Area,Error)) return false;
        Candidate.FeatureId=FeatureId;Candidate.TerrainArtifact=Cell.Terrain.ArtifactHash;
        Candidate.SupportMinimum=Minimum;Candidate.SupportMaximum=Maximum;Candidate.CoveredArea=Area;
        auto& Input=Candidate.Input;Input.FeatureId=TCHAR_TO_UTF8(*FeatureId);
        Input.Width=W;Input.Depth=D;Input.Height=Volume.HeightMeters;Input.SupportSpan=Maximum-Minimum;Input.Kit=Kit;
        std::string Why;
        if (!ProjectBuildingAssembly::Build(Input,Candidate.Plan,Why)) {Error=UTF8_TO_TCHAR(Why.c_str());return false;}
        const FVector UnrealOrigin=FProjectWorldCanonicalLoader::CanonicalToUnreal(Bundle,FVector(Origin,Maximum));
        const FVector Axis=FProjectWorldCanonicalLoader::CanonicalToUnreal(Bundle,FVector(Origin+U,Maximum))-UnrealOrigin;
        Candidate.Transform=FTransform(FRotator(0,FMath::RadiansToDegrees(FMath::Atan2(Axis.Y,Axis.X)),0),UnrealOrigin);
        Out=MoveTemp(Candidate);return true;
    }

    bool Prepare(const FProjectWorldCanonicalBundle& Bundle,const FProjectWorldCanonicalCell& Cell,
        const FProjectWorldAuthoredOverlaySet& Overlays,const FString& FeatureId,
        const ProjectBuildingAssembly::FKit& Kit,FPrepared& Out,FString& Error)
    {
        Out = {};
        FPrepared Candidate;
        if (!PrepareShell(Bundle, Cell, Overlays, FeatureId, Kit, Candidate, Error) ||
            FitEntranceAccess(Bundle, Cell, Overlays, Candidate, Error) != EAccessResult::Admitted) return false;

        TSet<FString> Selected={FeatureId};
        if (!ProjectWorldBuildingMeshBuilder::BuildCell(Bundle,Cell,Overlays,FProjectWorldBuildingSettings(),
            Candidate.RemainingMassing,Error,&Selected)) return false;
        if (Candidate.RemainingMassing.AssemblyExcludedFeatures!=TArray<FString>{FeatureId})
            { Error = TEXT("Selected massing exclusion differs from the assembly input."); return false; }
        Out=MoveTemp(Candidate);return true;
    }
}
