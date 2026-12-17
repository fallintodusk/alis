#include "ProjectWorldBuildingAssembly.h"
#include "ProjectWorldAuthoredOverlay.h"
#include "ProjectWorldCanonicalBundle.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectWorldEntranceEnvelopeTest, "Project.World.BuildingAssembly.EntranceEnvelope",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FProjectWorldEntranceEnvelopeTest::RunTest(const FString&)
{
    FProjectWorldCanonicalBundle Bundle;
    Bundle.MaximumRoadRadiusMeters = 1.;
    auto& Cell = Bundle.Cells.AddDefaulted_GetRef();
    Cell.Bounds = FVector4d(-20, -20, 20, 20);
    Cell.Terrain.Bounds = Cell.Bounds;
    Cell.Terrain.SamplesX = Cell.Terrain.SamplesY = 2;
    Cell.Terrain.SampleSpacing = FVector2D(40, 40);
    Cell.Terrain.HeightsMeters.Init(-.6, 4);
    ProjectWorldBuildingAssembly::FPrepared Fit;
    Fit.FeatureId = TEXT("house");
    Fit.Input.FeatureId = "house";
    Fit.Input.Width = Fit.Input.Depth = 10;
    Fit.Input.Height = 6;
    std::string Why;
    if (!TestTrue(TEXT("Fixture has a fitted plan"), ProjectBuildingAssembly::Build(Fit.Input, Fit.Plan, Why))) return false;
    FProjectWorldAuthoredOverlaySet Overlays;
    const auto Original = Fit.Plan;
    auto Check = [&](const TCHAR* Reason)
    {
        FString Error;
        const bool bAdmitted = ProjectWorldBuildingAssembly::FitEntranceAccess(Bundle, Cell, Overlays, Fit, Error) == ProjectWorldBuildingAssembly::EAccessResult::Admitted;
        if (Reason)
        {
            TestFalse(Reason, bAdmitted);
            TestTrue(TEXT("Identifies the failed admission"), Error.Contains(Reason));
            TestTrue(TEXT("A refusal preserves the plan"), Fit.Plan == Original);
        }
        else
        {
            TestTrue(*Error, bAdmitted);
            TestTrue(TEXT("Exactly two floor modules added"), Fit.Plan.Instances.size() == Original.Instances.size() + 2);
        }
        Fit.Plan = Original;
    };
    Check(nullptr);
    // The full canonical approach spans X 0..2 and Y 0..2.6. The actual treads stop at Y 1.3.
    Cell.ReferencedFeatureIds.Add(TEXT("neighbor"));
    auto& Feature = Bundle.Features.Add(TEXT("neighbor"));
    Feature.FeatureClass = TEXT("building");
    Feature.GeometryPolygons.AddDefaulted_GetRef().Outer = {{0,2},{1,2},{1,3},{0,3}};
    Check(TEXT("overlaps mapped geometry"));
    Feature.FeatureClass = TEXT("water");
    Check(TEXT("Water"));
    Feature.GeometryPolygons.Reset();
    Feature.FeatureClass = TEXT("road");
    Feature.WidthMeters = 2;
    Feature.GeometryType = TEXT("LineString");
    Feature.GeometryPoints = {{-10,3.5},{10,3.5}};
    Check(TEXT("overlaps mapped geometry"));
    Feature.GeometryPoints = {{-10,3.7},{10,3.7}};
    Check(nullptr);
    auto& Mask = Overlays.Overlays.AddDefaulted_GetRef().Anchor;
    Mask.Kind = EProjectWorldAnchorKind::Mask;
    Mask.BoundsMeters = FVector4d(1,2,3,4);
    Mask.Excludes.Add(TEXT("buildings"));
    Check(TEXT("overlaps protected extent"));
    Overlays.Overlays.Reset();
    Bundle.MaximumRoadRadiusMeters.Reset();
    Check(TEXT("Unknown road reach"));
    Bundle.MaximumRoadRadiusMeters = 21.;
    Check(TEXT("adjacent-cell road clearance"));
    Bundle.MaximumRoadRadiusMeters = 1.;
    Cell.Terrain.HeightsMeters.Reset();
    Check(TEXT("invalid grid"));
    return true;
}
#endif
