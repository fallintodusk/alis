#include "Interfaces/ProjectWorldBuildingSites.h"
#include "Misc/AutomationTest.h"
#include "ProjectWorldBuildingSiteProjection.h"
#include "ProjectWorldCanonicalBundle.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectWorldBuildingSiteSupportTest,
    "Project.World.BuildingAssembly.EffectiveVolumeSupport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectWorldBuildingSiteSupportTest::RunTest(const FString&)
{
    FProjectWorldCanonicalBundle Bundle;
    Bundle.CompileResultHash = FString::ChrN(64, 'a');
    FProjectWorldCanonicalCell& Cell = Bundle.Cells.AddDefaulted_GetRef();
    Cell.CellId = TEXT("cell");
    Cell.OwnedFeatureIds = {TEXT("building")};
    Cell.Bounds = FVector4d(0, 0, 10, 10);
    Cell.Terrain.Bounds = Cell.Bounds;
    Cell.Terrain.ArtifactHash = FString::ChrN(64, 'b');
    Cell.Terrain.SamplesX = Cell.Terrain.SamplesY = 2;
    Cell.Terrain.SampleSpacing = FVector2D(10, 10);
    Cell.Terrain.HeightsMeters = {0, 10, 0, 10}; // Ground elevation equals X in meters.

    auto Rectangle = [](double Left, double Right)
    {
        FProjectWorldCanonicalPolygon Polygon;
        Polygon.Outer = {{Left, 2}, {Right, 2}, {Right, 4}, {Left, 4}, {Left, 2}};
        return Polygon;
    };
    FProjectWorldCanonicalFeature& Feature = Bundle.Features.Add(Cell.OwnedFeatureIds[0]);
    Feature.FeatureId = Cell.OwnedFeatureIds[0];
    Feature.FeatureClass = TEXT("building");
    Feature.OwnerCellId = Cell.CellId;
    Feature.GeometryPolygons = {Rectangle(3, 5)};
    FProjectWorldCanonicalBuildingVolume West;
    West.VolumeId = TEXT("west");
    West.SourceFeatureId = TEXT("part/west");
    West.GeometryPolygons = {Rectangle(1, 2)};
    West.HeightMeters = 5;
    Feature.BuildingVolumes.Add(West);
    FProjectWorldCanonicalBuildingVolume& East = Feature.BuildingVolumes.AddDefaulted_GetRef();
    East.VolumeId = TEXT("east");
    East.SourceFeatureId = TEXT("part/east");
    East.GeometryPolygons = {Rectangle(6, 7), Rectangle(8, 9)};
    East.HeightMeters = 7;

    FString Error;
    FProjectWorldBuildingCellSites Result;
    if (!ProjectWorldBuildingSiteProjection::Build(Bundle, Cell.CellId, Cell.OwnedFeatureIds, Result, Error))
    {
        AddError(Error);
        return false;
    }
    const FProjectWorldBuildingSite& Site = Result.Sites[0];
    TestEqual(TEXT("Reference XY stays on the logical outline"),
        FVector2D(Site.ReferencePosition), FVector2D(300, -200));
    TestEqual(TEXT("Western volume sets minimum ground Z"), Site.ReferencePosition.Z, 100.0);
    TestEqual(TEXT("Last polygon of the eastern volume sets maximum ground Z"), Site.MaximumTerrainZ, 900.0);

    Feature.GeometryPolygons = {Rectangle(-1, 5)};
    if (!ProjectWorldBuildingSiteProjection::Build(Bundle, Cell.CellId, Cell.OwnedFeatureIds, Result, Error))
    {
        AddError(TEXT("A logical-only overhang must preserve supported volumes: ") + Error);
        return false;
    }
    TestEqual(TEXT("Logical outline keeps its overhang"), Result.Sites[0].Footprint[0].Outer.Vertices[0].X, -100.0);
    TestEqual(TEXT("Logical overhang cannot lower the physical support"), Result.Sites[0].ReferencePosition.Z, 100.0);
    const FProjectWorldBuildingCellSites Accepted = Result;
    Feature.GeometryPolygons = {Rectangle(3, 5)};
    East.GeometryPolygons.Last() = Rectangle(8, 11);
    TestFalse(TEXT("Partially unsupported effective volume refuses a supported logical outline"),
        ProjectWorldBuildingSiteProjection::Build(Bundle, Cell.CellId, Cell.OwnedFeatureIds, Result, Error));
    TestTrue(TEXT("Refusal preserves the complete accepted projection"),
        FProjectWorldBuildingCellSites::StaticStruct()->CompareScriptStruct(&Accepted, &Result, 0));
    TestTrue(TEXT("Refusal identifies the affected volume"), Error.Contains(East.VolumeId));

    East.GeometryPolygons.Last() = Rectangle(8, 9);
    Feature.GeometryPolygons[0].Outer.Reset();
    TestFalse(TEXT("Supported volumes cannot admit an empty logical ring"),
        ProjectWorldBuildingSiteProjection::Build(Bundle, Cell.CellId, Cell.OwnedFeatureIds, Result, Error));
    return true;
}
