#include "ProjectWorldBuildingSiteProjection.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectWorldBuildingPrismTest, "Project.World.BuildingAssembly.FarPrism",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FProjectWorldBuildingPrismTest::RunTest(const FString&)
{
    TArray<FVector> Source;
    for (double X : {0., 400.})
        for (double Y : {0., 600.})
            for (double Z : {-25., 300.})
                Source.Emplace(X, Y, Z);

    FBox Bounds(ForceInit);
    auto Matches = [&](const TArray<FVector>& Original, const TArray<FVector>& Mesh)
    {
        return ProjectWorldBuildingSiteProjection::MatchPrism(Original, Mesh, 1.55, Bounds);
    };
    TestTrue(TEXT("Complete canonical prism"), Matches(Source, Source));
    auto Mesh = Source;
    Mesh.Last() = Mesh[0];
    TestFalse(TEXT("Duplicate cannot replace missing upper corner"), Matches(Source, Mesh));
    Mesh = Source;
    for (auto& P : Mesh) if (P.Z > 0) P.Z += 20;
    TestFalse(TEXT("Wrong roof retains all eight corners but differs from geographic height"), Matches(Source, Mesh));
    Mesh = Source;
    for (auto& P : Mesh) if (P.Y > 0) P.X += P.X > 0 ? -1 : 1;
    TestTrue(TEXT("Rounded footprint within geographic tolerance"), Matches(Mesh, Mesh));
    for (auto& P : Mesh) if (P.Y > 0) P.X += P.X > 200 ? -14 : 14;
    TestFalse(TEXT("Out-of-tolerance trapezoid"), Matches(Mesh, Mesh));
    return true;
}
#endif
