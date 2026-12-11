#include "ProjectWorldBuildingAssembly.h"
#include "ProjectWorldAuthoredOverlay.h"
#include "ProjectWorldCanonicalBundle.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectWorldBuildingWaterContactTest,
    "Project.World.BuildingAssembly.WaterContact",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FProjectWorldBuildingWaterContactTest::RunTest(const FString&)
{
    FProjectWorldCanonicalBundle Bundle;
    Bundle.CoordinateQuantizationMeters = 0.5;
    FProjectWorldCanonicalCell& Cell = Bundle.Cells.AddDefaulted_GetRef();
    Cell.CellId = TEXT("cell");
    Cell.Bounds = FVector4d(0, 0, 100, 100);
    Cell.Terrain.Bounds = Cell.Bounds;
    Cell.Terrain.SamplesX = Cell.Terrain.SamplesY = 2;
    Cell.Terrain.SampleSpacing = FVector2D(100, 100);
    Cell.Terrain.HeightsMeters = {0, 0, 0, 0};
    Cell.OwnedFeatureIds = {TEXT("building")};
    Cell.ReferencedFeatureIds = {TEXT("water")};
    auto Square = [](double Min, double Max) -> TArray<FVector2D>
    {
        return {{Min, Min}, {Min, Max}, {Max, Max}, {Max, Min}, {Min, Min}};
    };
    auto& Building = Bundle.Features.Add(TEXT("building"));
    Building.FeatureId = TEXT("building");
    Building.FeatureClass = TEXT("building");
    Building.OwnerCellId = Cell.CellId;
    auto& Volume = Building.BuildingVolumes.AddDefaulted_GetRef();
    Volume.GeometryPolygons.AddDefaulted_GetRef().Outer = Square(20, 40);
    Volume.HeightMeters = 6;

    // The fitted square spans 21..39. Some Water contacts only the source outline.
    auto Check = [&](const TCHAR* Label, bool bClear)
    {
        ProjectWorldBuildingAssembly::FPrepared Plan;
        FString Error;
        const bool bPrepared = ProjectWorldBuildingAssembly::Prepare(Bundle, Cell, {}, TEXT("building"), {}, Plan, Error, false);
        TestEqual(Label, bPrepared, bClear);
        if (bClear && !bPrepared) AddError(Error);
        if (!bClear)
        {
            TestTrue(TEXT("Refusal identifies Water"), Error.Contains(TEXT("Water")));
            TestTrue(TEXT("Refusal emits no plan"), Plan.Plan.Instances.empty());
        }
    };
    auto& Water = Bundle.Features.Add(TEXT("water"));
    Water.FeatureClass = TEXT("water");
    Water.GeometryType = TEXT("MultiPolygon");
    auto& Basin = Water.GeometryPolygons.AddDefaulted_GetRef();
    Basin.Outer = Square(5, 65);
    Basin.Holes.Add(Square(20.5, 39.5));
    Check(TEXT("The fitted foundation is inside a dry hole"), true);
    Basin.Holes[0] = Square(21, 39);
    Check(TEXT("Contact with the hole boundary refuses"), false);
    Basin.Holes.Reset();
    Check(TEXT("A basin containing the entire foundation refuses"), false);
    Basin.Outer = {{5, 5}, {5, 40}, {25, 5}, {5, 5}};
    Check(TEXT("A disjoint triangle with overlapping bounds clears"), true);
    Water.GeometryPolygons.AddDefaulted_GetRef().Outer = Square(26, 28);
    Check(TEXT("A second polygon contained inside the foundation refuses"), false);

    Water.GeometryPolygons.Reset();
    Water.GeometryType = TEXT("MultiLineString");
    Water.WidthMeters = 2;
    Water.GeometryParts = {{{5, 30}, {10, 30}}, {{50, 30}, {60, 30}}};
    Check(TEXT("Separate ribbon parts do not acquire a connecting segment"), true);
    Water.GeometryParts[1] = {{40, 30}, {60, 30}};
    Check(TEXT("Round end cap touching the foundation refuses"), false);
    Water.GeometryParts[1] = {{40.5, 30}, {60, 30}};
    Check(TEXT("Water in the inset clears the fitted foundation"), true);
    Water.GeometryParts[1] = {{15, 30}, {45, 30}};
    Check(TEXT("Ribbon crossing the foundation with both endpoints outside refuses"), false);
    Water.WidthMeters = 0;
    Check(TEXT("A referenced ribbon with unknown width refuses"), false);
    Cell.ReferencedFeatureIds.Reset();
    Check(TEXT("Water outside the canonical membership of the cell is irrelevant"), true);
    return true;
}
#endif
