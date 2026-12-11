#include "Contracts/ProjectMessagingSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProjectBuildingCellSubsystem.h"
#include "ProjectWorldBuildingSiteProjection.h"
#include "ProjectWorldBuildingSitesComponent.h"
#include "ProjectWorldCanonicalBundle.h"
#include "ProjectWorldCellSubsystem.h"
#include "ProjectWorldTerrainSurface.h"
#include "Serialization/JsonSerializer.h"

namespace
{
    bool LoadManhattan(FAutomationTestBase& Test, FProjectWorldCanonicalBundle& Bundle)
    {
        const FString Case = FPlatformMisc::GetEnvironmentVariable(TEXT("PROJECT_BUILDING_ASSEMBLY_CASE"));
        const FString CaseHash = FPlatformMisc::GetEnvironmentVariable(TEXT("PROJECT_BUILDING_ASSEMBLY_CASE_SHA256"));
        FString ActualHash, Body, CanonicalPath, CanonicalHash;
        TSharedPtr<FJsonObject> Source;
        if (!FPaths::IsUnderDirectory(Case, FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("tmp"))) ||
            !FProjectWorldCanonicalLoader::ComputeFileSha256(Case, ActualHash) || ActualHash != CaseHash ||
            !FFileHelper::LoadFileToString(Body, *Case) ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Source) || !Source ||
            !Source->TryGetStringField(TEXT("canonical_result"), CanonicalPath) ||
            !Source->TryGetStringField(TEXT("canonical_sha256"), CanonicalHash) ||
            !FProjectWorldCanonicalLoader::ComputeFileSha256(CanonicalPath, ActualHash) || ActualHash != CanonicalHash)
        {
            Test.AddError(TEXT("Prepare and hash the Manhattan building assembly case before running the site feed test."));
            return false;
        }
        FProjectWorldCanonicalValidation Validation;
        if (!FProjectWorldCanonicalLoader::Load(CanonicalPath, Bundle, Validation) ||
            Bundle.ProfileId != TEXT("manhattan_showcase_v1"))
        {
            Test.AddError(FString::Printf(TEXT("Manhattan canonical source rejected: %s %s"), *Validation.Message, *Validation.Detail));
            return false;
        }
        return true;
    }

    struct FSiteExpectation
    {
        FString FeatureId;
        int32 VertexCount;
        double AreaSquareMeters;
        double TopHeightCm;
        FVector2D ExpectedXY;
        FProjectWorldBuildingCellSites Projection;
        TArray<double> TerrainVertexZ;
        AActor* Host = nullptr;
    };

    bool PrepareSite(FAutomationTestBase& Test, FProjectWorldCanonicalBundle& Bundle, FSiteExpectation& Fixture)
    {
        const FProjectWorldCanonicalFeature* Source = Bundle.Features.Find(Fixture.FeatureId);
        if (!Test.TestNotNull(TEXT("Named geography fixture exists"), Source))
        {
            return false;
        }
        FString Error;
        const TArray<FString> Ids{Fixture.FeatureId};
        if (!ProjectWorldBuildingSiteProjection::Build(Bundle, Source->OwnerCellId, Ids, Fixture.Projection, Error))
        {
            Test.AddError(Error);
            return false;
        }
        FProjectWorldCanonicalCell* Cell = Bundle.Cells.FindByPredicate(
            [Source](const FProjectWorldCanonicalCell& Candidate) { return Candidate.CellId == Source->OwnerCellId; });
        const FVector2D Relative = Source->GeometryPolygons[0].Outer[0] - Bundle.EngineGeoreferenceOriginMeters;
        Fixture.ExpectedXY = FVector2D(Relative.X * 100.0, Relative.Y * -100.0);
        if (!Test.TestTrue(TEXT("Manhattan fixture has one effective volume polygon"),
            Source->BuildingVolumes.Num() == 1 && Source->BuildingVolumes[0].GeometryPolygons.Num() == 1))
        {
            return false;
        }
        const TArray<FVector2D>& Ring = Source->BuildingVolumes[0].GeometryPolygons[0].Outer;
        TArray<FProjectWorldSurfaceTriangle> Terrain;
        if (!ProjectWorldTerrainSurface::Triangles(*Cell, FBox2D(Ring), Terrain, Error))
        {
            Test.AddError(Error);
            return false;
        }
        for (const FVector2D& Vertex : Ring)
        {
            double Height;
            if (ProjectWorldTerrainSurface::TrySampleField(Terrain, Vertex, Terrain.Num(), Height, Error) !=
                ProjectWorldTerrainSurface::EFieldSampleResult::Sampled)
            {
                Test.AddError(Error);
                return false;
            }
            Fixture.TerrainVertexZ.Add(FProjectWorldCanonicalLoader::CanonicalToUnreal(Bundle, FVector(Vertex, Height)).Z);
        }
        Test.TestEqual(TEXT("Site projection keeps its terrain provenance"), Fixture.Projection.TerrainArtifactHash, Cell->Terrain.ArtifactHash);

        const TArray<FString> DuplicateIds{Fixture.FeatureId, Fixture.FeatureId};
        FProjectWorldBuildingCellSites Refused = Fixture.Projection;
        Test.TestFalse(TEXT("Duplicate source IDs refuse the whole projection"),
            ProjectWorldBuildingSiteProjection::Build(Bundle, Source->OwnerCellId, DuplicateIds, Refused, Error));
        TArray<double> Heights = MoveTemp(Cell->Terrain.HeightsMeters);
        Test.TestFalse(TEXT("An incomplete terrain field refuses the whole projection"),
            ProjectWorldBuildingSiteProjection::Build(Bundle, Source->OwnerCellId, Ids, Refused, Error));
        Cell->Terrain.HeightsMeters = MoveTemp(Heights);
        Test.TestEqual(TEXT("Rejected projection preserves previously accepted data"), Refused.Sites.Num(), 1);
        return true;
    }

    class FSiteFeedScenario final : public IAutomationLatentCommand
    {
    public:
        FSiteFeedScenario(FAutomationTestBase& InTest, TArray<FSiteExpectation> InFixtures)
            : Test(InTest), Fixtures(MoveTemp(InFixtures)) {}

        ~FSiteFeedScenario()
        {
            if (World)
            {
                if (Messaging)
                {
                    Messaging->Unsubscribe(FProjectWorldCellNotice::Topic(), Subscription);
                }
                World->DestroyWorld(false);
                GEngine->DestroyWorldContext(World);
            }
        }

        bool Start()
        {
            World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ProjectBuildingSiteFeedWorld"));
            GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
            World->InitializeActorsForPlay(FURL());
            Messaging = World->GetSubsystem<UProjectMessagingSubsystem>();
            Assembly = World->GetSubsystem<UProjectBuildingCellSubsystem>();
            if (!Test.TestTrue(TEXT("Runtime messaging and Assembly start"), Messaging && Assembly))
            {
                return false;
            }
            Subscription = Messaging->Subscribe(FProjectWorldCellNotice::Topic(), FProjectWorldCellNotice::StaticStruct(),
                [this](const FProjectWorldMessage&) { ++Notices; });
            Assembly->Tick(0.25f);
            for (FSiteExpectation& Fixture : Fixtures)
            {
                Fixture.Host = World->SpawnActor<AActor>();
                auto* Host = NewObject<UProjectWorldBuildingSitesComponent>(Fixture.Host);
                Fixture.Host->AddInstanceComponent(Host);
                if (!Test.TestTrue(TEXT("World component accepts the canonical projection"), Host->SetProjection(Fixture.Projection)))
                {
                    return false;
                }
                Host->RegisterComponent();
                if (!Fixture.Host->HasActorBegunPlay())
                {
                    Fixture.Host->DispatchBeginPlay();
                }
            }
            Test.TestTrue(TEXT("Assembly receives the sites asynchronously"), Assembly->GetCells().BuildingSites.IsEmpty());
            return true;
        }

        bool Update() override
        {
            if (LastTick == GFrameCounter)
            {
                return false;
            }
            LastTick = GFrameCounter;
            World->Tick(LEVELTICK_All, 0.016f);
            if (++Frame == 2)
            {
                Test.TestEqual(TEXT("Two cell notifications reach the runtime consumer"), Notices, 2);
                for (const FSiteExpectation& Fixture : Fixtures)
                {
                    CheckSite(Fixture);
                }
                const FName CellId = Fixtures[0].Projection.CellId;
                auto* Source = World->GetSubsystem<UProjectWorldCellSubsystem>();
                Test.TestTrue(TEXT("A Boolean-only publisher cannot retire a component-owned site"),
                    Source->CommitCellChange(CellId, false) == EProjectMessagePublishResult::InvalidMessage);
                Retired = Assembly->GetCells().BuildingSites.FindRef(CellId);
                Fixtures[0].Host->Destroy();
            }
            if (Frame == 4)
            {
                Test.TestEqual(TEXT("Cell retirement sends its own notification"), Notices, 3);
                Test.TestFalse(TEXT("Retired cell is absent from the Assembly feed"),
                    Assembly->GetCells().BuildingSites.Contains(Fixtures[0].Projection.CellId));
                Test.TestFalse(TEXT("Retired cell loses availability in the same revision"),
                    Assembly->GetCells().AvailableCells.Contains(Fixtures[0].Projection.CellId));
                Test.TestTrue(TEXT("The other site stays available"),
                    Assembly->GetCells().BuildingSites.Contains(Fixtures[1].Projection.CellId));
                Test.TestTrue(TEXT("An existing reader can finish with its immutable snapshot"), Retired && Retired->Sites.Num() == 1);
                return true;
            }
            return false;
        }

    private:
        void CheckSite(const FSiteExpectation& Fixture)
        {
            const auto Cell = Assembly->GetCells().BuildingSites.FindRef(Fixture.Projection.CellId);
            if (!Test.TestTrue(TEXT("Assembly has exactly one site in the expected cell"), Cell && Cell->Sites.Num() == 1))
            {
                return;
            }
            Test.TestEqual(TEXT("Canonical revision survives publication"), Cell->CanonicalResultHash, Fixture.Projection.CanonicalResultHash);
            Test.TestEqual(TEXT("Terrain revision survives publication"), Cell->TerrainArtifactHash, Fixture.Projection.TerrainArtifactHash);
            const FProjectWorldBuildingSite& Site = Cell->Sites[0];
            Test.TestEqual(TEXT("Site keeps the exact geographic feature ID"), Site.FeatureId, Fixture.FeatureId);
            if (!Test.TestTrue(TEXT("Fixture retains one footprint and one volume"), Site.Footprint.Num() == 1 && Site.Volumes.Num() == 1))
            {
                return;
            }
            const TArray<FVector2D>& Ring = Site.Footprint[0].Outer.Vertices;
            Test.TestEqual(TEXT("Site retains its original open ring vertex count"), Ring.Num(), Fixture.VertexCount);
            const double Area = ProjectWorldTerrainSurface::Area(Ring) / 10000.0;
            Test.TestTrue(TEXT("Site retains its independently measured source footprint area"),
                FMath::IsNearlyEqual(Area, Fixture.AreaSquareMeters, 0.002));
            Test.TestTrue(TEXT("Site uses the expected Unreal world XY"), FVector2D(Site.ReferencePosition).Equals(Fixture.ExpectedXY));
            Test.TestTrue(TEXT("Site retains its ground range through publication"),
                Site.ReferencePosition.Z == Fixture.Projection.Sites[0].ReferencePosition.Z &&
                Site.MaximumTerrainZ == Fixture.Projection.Sites[0].MaximumTerrainZ);
            Test.TestEqual(TEXT("Site retains its source volume height"), Site.Volumes[0].TopHeightCm, Fixture.TopHeightCm);
            for (double TerrainZ : Fixture.TerrainVertexZ)
            {
                Test.TestTrue(TEXT("Published range encloses terrain sampled independently at footprint vertices"),
                    TerrainZ >= Site.ReferencePosition.Z - 0.0001 && TerrainZ <= Site.MaximumTerrainZ + 0.0001);
            }
            Test.AddInfo(FString::Printf(TEXT("%s %s vertices=%d area=%.3f m2 XY=(%.2f,%.2f) terrain=[%.2f,%.2f] cm"),
                *Cell->CellId.ToString(), *Site.FeatureId, Ring.Num(), Area, Site.ReferencePosition.X, Site.ReferencePosition.Y,
                Site.ReferencePosition.Z, Site.MaximumTerrainZ));
        }

        FAutomationTestBase& Test;
        TArray<FSiteExpectation> Fixtures;
        UWorld* World = nullptr;
        UProjectMessagingSubsystem* Messaging = nullptr;
        UProjectBuildingCellSubsystem* Assembly = nullptr;
        FDelegateHandle Subscription;
        TSharedPtr<const FProjectWorldBuildingCellSites> Retired;
        uint64 LastTick = MAX_uint64;
        int32 Frame = 0;
        int32 Notices = 0;
    };
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectBuildingSiteFeedTest, "Project.World.BuildingAssembly.SiteFeed",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FProjectBuildingSiteFeedTest::GetTests(TArray<FString>& Names, TArray<FString>& Parameters) const
{
    if (!FPlatformMisc::GetEnvironmentVariable(TEXT("PROJECT_BUILDING_ASSEMBLY_CASE")).IsEmpty())
    {
        Names.Add(TEXT(""));
        Parameters.Add(TEXT(""));
    }
}

bool FProjectBuildingSiteFeedTest::RunTest(const FString&)
{
    FProjectWorldCanonicalBundle Bundle;
    if (!LoadManhattan(*this, Bundle))
    {
        return false;
    }
    TArray<FSiteExpectation> Fixtures{
        {TEXT("alis:osm:way:250440683"), 4, 85.0452, 750.0},
        {TEXT("alis:osm:way:250269730"), 7, 552.9198, 1760.0}};
    for (FSiteExpectation& Fixture : Fixtures)
    {
        if (!PrepareSite(*this, Bundle, Fixture))
        {
            return false;
        }
    }
    auto Scenario = MakeShared<FSiteFeedScenario>(*this, MoveTemp(Fixtures));
    if (!Scenario->Start())
    {
        return false;
    }
    FAutomationTestFramework::Get().EnqueueLatentCommand(Scenario);
    return true;
}
