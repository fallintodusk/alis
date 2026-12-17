#include "ProjectWorldBuildingAssembly.h"
#include "ProjectWorldAuthoredOverlay.h"
#include "ProjectWorldCanonicalBundle.h"
#include "ProjectWorldRealizationProfile.h"
#include "Tests/ProjectWorldBuildingFixture.h"
#include "Tests/ProjectWorldBuildingNeighborhood.h"
#include "ProjectWorldTerrainRuntimeRole.h"
#include "WorldPartition/WorldPartition.h"
#include "Tests/ProjectWorldConstructedRuntimePawn.h"
#include "Tests/ProjectEditorPlaySession.h"
#include "Tests/AutomationEditorCommon.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Dom/JsonObject.h"
#include "Engine/AssetManager.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Settings/LevelEditorPlaySettings.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace ProjectWorldBuildingEntranceTest
{
    const FName TerrainTag(TEXT("EntranceTest.Terrain"));
    const FName AssemblyTag(TEXT("EntranceTest.Assembly"));
    const FString PilotId = TEXT("alis:osm:way:158486328");
    constexpr double Outside = -220, Inside = 220;

    FString Input(const TCHAR* Key)
    {
        return FPlatformMisc::GetEnvironmentVariable(*(FString(TEXT("PROJECT_BUILDING_BASELINE_")) + Key));
    }

    struct FDoorway
    {
        FString FeatureId;
        bool bSteps = false;
        TSharedPtr<FProjectBuildingNeighborhood> Neighborhood;
        FTransform Frame;
        FVector Start;
        double CenterX = 0, HalfOpening = 0, FloorZ = 0;
        ProjectWorldConstructedRuntimeTest::FPawnSelection Selection;
    };

    enum class EWalk { Settle, Enter, Leave, Blocked, Arrival, Away };

    class FWalk final : public IAutomationLatentCommand
    {
    public:
        FWalk(FAutomationTestBase& InTest, const FDoorway& InDoor) : Test(InTest), Door(InDoor) {}

        bool Update() override
        {
            if (Test.HasAnyErrors()) return true;
            UWorld* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
            if (!Test.TestNotNull(TEXT("The walk runs in a native PIE world"), World)) return true;
            if (!Pawn.IsValid())
            {
                if (LastFrame != 0) { Test.AddError(TEXT("The possessed Hero disappeared during traversal.")); return true; }
                ACharacter* Spawned = nullptr;
                APlayerController* Controller = nullptr;
                if (!ProjectWorldConstructedRuntimeTest::SpawnPawn(World, Door.Start, Door.Selection, Test, Spawned, Controller))
                    return true;
                Pawn = Spawned;
                if (Door.Neighborhood)
                {
                    if (!Test.TestNotNull(TEXT("The territory uses World Partition in PIE"), World->GetWorldPartition())) return true;
                    Pawn->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
                    Stage = EWalk::Arrival;
                }
                StageStart = World->GetTimeSeconds();
                Test.AddInfo(FString::Printf(TEXT("Hero maximum step %.2f cm"), Pawn->GetCharacterMovement()->MaxStepHeight));
            }
            if (LastFrame == GFrameCounter) return false;
            LastFrame = GFrameCounter;
            auto* Movement = Pawn->GetCharacterMovement();
            const FVector Local = Door.Frame.InverseTransformPosition(Pawn->GetActorLocation());
            const auto* Floor = Movement->CurrentFloor.HitResult.GetActor();
            const bool OnTerrain = Movement->IsMovingOnGround() && Floor && (Door.Neighborhood ? ProjectWorldTerrainRuntimeRole::HasRole(*Floor) : Floor->ActorHasTag(TerrainTag));
            const bool OnAssembly = Movement->IsMovingOnGround() && Floor && Floor->ActorHasTag(AssemblyTag);
            const double Now = World->GetTimeSeconds();
            const bool Streaming = Stage == EWalk::Arrival || Stage == EWalk::Away;
            if (Now - StageStart > (Streaming ? 120 : 9) || FPlatformTime::Seconds() - Started > (Door.Neighborhood ? 360 : 100))
            {
                Test.AddError(FString::Printf(TEXT("Hero walk timed out at stage %d, local cm %s, mode %s, floor %s, normal %s"),
                    static_cast<int>(Stage), *Local.ToString(), *Movement->GetMovementName(), *GetNameSafe(Floor),
                    *Movement->CurrentFloor.HitResult.ImpactNormal.ToString()));
                return true;
            }
            if (Streaming)
            {
                // Let the player streaming source and physics scene consume the new location.
                if (Now - StageStart < .25 || !World->GetWorldPartition()->IsStreamingCompleted(nullptr)) return false;
                const bool Resident = Door.Neighborhood->FindMassing(*World) != nullptr;
                if (Stage == EWalk::Away && !Resident)
                {
                    Test.AddInfo(TEXT("Original massing streamed out after departure."));
                    Pawn->SetActorLocation(Door.Start + FVector(0,0,150), false, nullptr, ETeleportType::TeleportPhysics);
                    Stage = EWalk::Arrival;
                    StageStart = Now;
                }
                else if (Stage == EWalk::Arrival && Resident)
                {
                    if (!Door.Neighborhood->Enter(*World, Test)) return true;
                    Movement->SetMovementMode(MOVE_Falling);
                    Stage = EWalk::Settle;
                    StageStart = Now;
                }
                return false;
            }
            if (Stage == EWalk::Settle)
            {
                if (!OnTerrain) return false;
                Stage = EWalk::Enter;
                StageStart = Now;
            }
            const double Radius = Pawn->GetCapsuleComponent()->GetScaledCapsuleRadius();
            if (FMath::Abs(Local.X - Door.CenterX) + Radius >= Door.HalfOpening)
            {
                Test.AddError(TEXT("Hero left the entrance bay during the walk."));
                return true;
            }
            if (Stage == EWalk::Enter && OnTerrain && FMath::Abs(Local.Y + Radius) <= 2)
            {
                // Trace across the riser at ankle height. A capsule near the doorway can also be stalled by unrelated geometry.
                const FVector Feet = Movement->GetActorFeetLocation();
                const FVector From = Feet + FVector::UpVector * 12;
                FHitResult Hit;
                FCollisionQueryParams Query;
                Query.AddIgnoredActor(Pawn.Get());
                const bool bAtFoundation = World->LineTraceSingleByChannel(Hit, From,
                    From + Door.Frame.GetUnitAxis(EAxis::Y) * (Radius + 5), ECC_Pawn, Query) && Hit.GetActor() &&
                    Hit.GetActor()->ActorHasTag(AssemblyTag) && Hit.Component.IsValid() && Hit.Component->GetFName() == TEXT("Part2") &&
                    FMath::Abs(Door.Frame.InverseTransformPosition(Hit.ImpactPoint).Y) <= 1;
                if (bAtFoundation)
                {
                    if (EntryContactStart < 0) EntryContactStart = Now;
                    if (Now - EntryContactStart >= 1)
                    {
                        Test.AddInfo(FString::Printf(TEXT("Confirmed foundation contact at local Y %.2f cm, capsule radius %.2f cm"), Local.Y, Radius));
                        Test.AddInfo(FString::Printf(TEXT("EntranceObservation %s threshold_obstructed"), *Door.FeatureId));
                        if (Input(TEXT("SURVEY")) != TEXT("1")) Test.AddError(TEXT("Hero cannot enter the open doorway."));
                        return true;
                    }
                }
                else EntryContactStart = -1;
            }
            else EntryContactStart = -1;
            if (Stage == EWalk::Enter && Local.Y >= Inside && OnAssembly)
            {
                Test.AddInfo(FString::Printf(TEXT("Hero entered and stood on the building floor at %s cm"), *Local.ToString()));
                Pawn->GetCharacterMovement()->StopMovementImmediately();
                Stage = EWalk::Leave;
                StageStart = Now;
            }
            else if (Stage == EWalk::Leave && Local.Y <= Outside && OnTerrain)
            {
                Test.AddInfo(FString::Printf(TEXT("Hero exited onto the canonical Terrain at %s cm"), *Local.ToString()));
                if (Door.Neighborhood && Door.Neighborhood->Visits == 1)
                {
                    if (!Door.Neighborhood->Leave(*World, Test)) return true;
                    Movement->StopMovementImmediately();
                    Movement->SetMovementMode(MOVE_Flying);
                    Pawn->SetActorLocation(Door.Start + FVector(1000000,0,2000), false, nullptr, ETeleportType::TeleportPhysics);
                    Stage = EWalk::Away;
                    StageStart = Now;
                    return false;
                }
                auto* Actor = World->SpawnActor<AActor>();
                if (!Test.TestNotNull(TEXT("The blocked-opening control exists"), Actor)) return true;
                auto* Box = NewObject<UBoxComponent>(Actor);
                Actor->SetRootComponent(Box);
                Box->SetBoxExtent(FVector(Door.HalfOpening, 5, 180));
                Box->SetCollisionProfileName(TEXT("BlockAll"));
                Box->SetWorldTransform(FTransform(Door.Frame.GetRotation(),
                    Door.Frame.TransformPosition(FVector(Door.CenterX, 5, Door.FloorZ + 80))));
                Box->RegisterComponent();
                Blocker = Actor;
                Movement->StopMovementImmediately();
                Stage = EWalk::Blocked;
                StageStart = Now;
            }
            if (Stage == EWalk::Blocked)
            {
                if (Local.Y > -Radius + 2)
                {
                    Test.AddError(TEXT("Hero crossed the sealed doorway."));
                    return true;
                }
                if (Local.Y > -Radius - 8 && (Door.bSteps ? OnAssembly : OnTerrain))
                {
                    FHitResult Hit;
                    FCollisionQueryParams Query;
                    Query.AddIgnoredActor(Pawn.Get());
                    const FVector P = Pawn->GetActorLocation();
                    if (World->LineTraceSingleByChannel(Hit, P, P + Door.Frame.GetUnitAxis(EAxis::Y) * (Radius + 20), ECC_Pawn, Query)
                        && Hit.GetActor() == Blocker.Get())
                    {
                        if (ContactStart < 0) ContactStart = Now;
                        if (Now - ContactStart >= 1)
                        {
                            Test.AddInfo(FString::Printf(TEXT("Same approach stopped at the inserted blocker, local Y %.2f cm, capsule radius %.2f cm"), Local.Y, Radius));
                            if (Door.Neighborhood && Door.Neighborhood->Visits == 2)
                                Test.AddInfo(FString::Printf(TEXT("NeighborhoodRevisit %s"), *Door.FeatureId));
                            Test.AddInfo(FString::Printf(TEXT("EntranceObservation %s traversed_and_sealed"), *Door.FeatureId));
                            return true;
                        }
                    }
                    else ContactStart = -1;
                }
                else ContactStart = -1;
            }
            Pawn->AddMovementInput(Door.Frame.GetUnitAxis(EAxis::Y), Stage == EWalk::Leave ? -1 : 1);
            return false;
        }

    private:
        FAutomationTestBase& Test;
        FDoorway Door;
        EWalk Stage = EWalk::Settle;
        TWeakObjectPtr<ACharacter> Pawn;
        TWeakObjectPtr<AActor> Blocker;
        uint64 LastFrame = 0;
        double StageStart = 0, ContactStart = -1, EntryContactStart = -1;
        double Started = FPlatformTime::Seconds();
    };
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectWorldBuildingEntrancePIETest, "Project.World.BuildingAssembly.KazanHeroEntrance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)
void FProjectWorldBuildingEntrancePIETest::GetTests(TArray<FString>& Names, TArray<FString>& Parameters) const
{
    if (ProjectWorldBuildingEntranceTest::Input(TEXT("PROFILE_ID")) == TEXT("kazan_territory_v1") &&
        ProjectWorldConstructedRuntimeTest::ConfiguredPawnRequested())
    {
        Names.Add(TEXT("")); Parameters.Add(TEXT(""));
    }
}
bool FProjectWorldBuildingEntrancePIETest::RunTest(const FString&)
{
    using namespace ProjectWorldBuildingEntranceTest;
    const FString Requested = Input(TEXT("FEATURE_ID"));
    const FString FeatureId = Requested.IsEmpty() ? PilotId : Requested;
    FProjectWorldCanonicalBundle Bundle;
    FProjectWorldCanonicalValidation Validation;
    if (!FProjectWorldCanonicalLoader::Load(Input(TEXT("CANONICAL")), Bundle, Validation))
    {
        AddError(Validation.Message); return false;
    }
    FProjectWorldRealizationProfile Profile;
    FProjectWorldAuthoredOverlaySet Overlays;
    ProjectBuildingAssembly::FKit Kit;
    FString Code, Error;
    if (!ProjectWorldRealizationProfile::Load(Input(TEXT("PROFILE")), Profile, Code, Error) ||
        !ProjectWorldAuthoredOverlay::Load(Input(TEXT("OVERLAYS")), Overlays, Code, Error) ||
        !ProjectBuildingAssembly::ReadKit(Input(TEXT("KIT")), Kit, Error))
    {
        AddError(Error); return false;
    }
    if (!TestTrue(TEXT("The selected canonical revision, profile and overlays agree"),
        Bundle.ProfileId == Input(TEXT("PROFILE_ID")) && Bundle.CompileResultHash == Input(TEXT("HASH")) &&
        Profile.CanonicalProfileId == Bundle.ProfileId && Overlays.GridId == Bundle.GridId &&
        Overlays.WorldDataPluginName == Profile.WorldDataPluginName)) return false;
    const auto* Feature = Bundle.Features.Find(FeatureId);
    const auto* Cell = Feature ? Bundle.Cells.FindByPredicate([&](const auto& C){ return C.CellId == Feature->OwnerCellId; }) : nullptr;
    if (!TestNotNull(TEXT("The detached house has its original owner cell"), Cell)) return false;
    ProjectWorldBuildingAssembly::FPrepared Fit;
    const bool bOriginallyFits = ProjectWorldBuildingAssembly::PrepareShell(Bundle, *Cell, Overlays, FeatureId, Kit, Fit, Error);
    if (!TestTrue(TEXT("The original half-metre kit either fits or refuses at the foundation limit"),
        Kit.MaximumSupportSpan == .5 && (bOriginallyFits ||
            (Error == TEXT("Unsupported modular dimensions or terrain support envelope") && Fit.Plan.Instances.empty())))) return false;
    if (!ProjectBuildingAssembly::ReadKit(Input(TEXT("CANDIDATE_KIT")), Kit, Error)) { AddError(Error); return false; }
    const FPrimaryAssetId DesignId(TEXT("ObjectDefinition"), TEXT("KazanDetachedFixture"));
    const FString DesignPath = Input(TEXT("DESIGN_OUTPUT"));
    const FString Mount = TEXT("/ProjectBuildingDesignFixture/");
    if (!DesignPath.IsEmpty())
    {
        FPackageName::RegisterMountPoint(Mount, DesignPath + TEXT("/"));
        ON_SCOPE_EXIT { FPackageName::UnRegisterMountPoint(Mount, DesignPath + TEXT("/")); };
        const FString Name = DesignId.PrimaryAssetName.ToString();
        const FSoftObjectPath DesignAsset(Mount + Name + TEXT(".") + Name);
        auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
        Registry.ScanFilesSynchronous({DesignPath / (Name + TEXT(".uasset"))}, true);
        const FAssetData Published = Registry.GetAssetByObjectPath(DesignAsset);
        if (!TestTrue(TEXT("The saved native definition is discoverable before load"),
            Published.IsValid() && Published.GetPrimaryAssetId() == DesignId &&
            Published.TagsAndValues.Contains(TEXT("ALIS.Section.Building")))) return false;
        const int32 Discovered = UAssetManager::Get().ScanPathsForPrimaryAssets(DesignId.PrimaryAssetType, {DesignAsset.ToString()});
        const auto Resolved = UAssetManager::Get().GetPrimaryAssetPath(DesignId);
        if (!TestTrue(FString::Printf(TEXT("Asset Manager resolves the design (%d discovered, expected %s, resolved %s)"),
            Discovered, *DesignAsset.ToString(), *Resolved.ToString()), Resolved == DesignAsset)) return false;
        const auto Control = Kit;
        if (!TestTrue(TEXT("A missing design cannot change the candidate kit"),
            !ProjectBuildingAssembly::ApplyDesign(FPrimaryAssetId(TEXT("ObjectDefinition"), TEXT("AbsentBuildingFixture")), Kit, Error) &&
            Kit.FloorHeight == Control.FloorHeight && Kit.EntranceBay == Control.EntranceBay)) return false;
        if (!ProjectBuildingAssembly::ApplyDesign(DesignId, Kit, Error)) { AddError(Error); return false; }
        AddInfo(FString::Printf(TEXT("Design %s, floor pitch %.2f m, entrance bay %d"),
            *DesignId.ToString(), Kit.FloorHeight, Kit.EntranceBay));
    }
    const bool bSurvey = Input(TEXT("SURVEY")) == TEXT("1");
    if (!(bSurvey ? ProjectWorldBuildingAssembly::PrepareShell(Bundle, *Cell, Overlays, FeatureId, Kit, Fit, Error)
                  : ProjectWorldBuildingAssembly::Prepare(Bundle, *Cell, Overlays, FeatureId, Kit, Fit, Error)))
    {
        AddError(Error); return false;
    }
    if (!TestTrue(TEXT("The fitted house preserves the baseline limit and pilot support measurement"),
        (bOriginallyFits == (Fit.Input.SupportSpan <= .5)) &&
        (FeatureId != PilotId || FMath::IsNearlyEqual(Fit.Input.SupportSpan, .95, .01)))) return false;
    FDoorway Door;
    Door.FeatureId = FeatureId;
    Door.Frame = Fit.Transform;
    Door.bSteps = Fit.Plan.EntranceAccess == ProjectBuildingAssembly::EEntranceAccess::Steps;
    AddInfo(FString::Printf(TEXT("EntranceFit %s %s"), *FeatureId, bSurvey ? TEXT("shell_control") : Door.bSteps ? TEXT("steps") : TEXT("direct")));
    Door.HalfOpening = 50 * Fit.Plan.EntranceWidth;
    Door.CenterX = 100 * Fit.Plan.EntranceCenter;
    Door.FloorZ = Kit.SlabThickness * 100;
    FBox2D Bounds(ForceInit);
    for (const auto& P : Fit.Footprint) Bounds += P;
    Bounds = Bounds.ExpandBy(5);
    TArray<FProjectWorldSurfaceTriangle> Surface;
    if (!ProjectWorldTerrainSurface::Triangles(*Cell, Bounds, Surface, Error)) { AddError(Error); return false; }
    auto Sample = [&](double Y, FVector& Ground)
    {
        const FVector XY = FProjectWorldCanonicalLoader::UnrealToCanonical(Bundle, Door.Frame.TransformPosition(FVector(Door.CenterX, Y, 0)));
        double Z;
        if (ProjectWorldTerrainSurface::TrySampleField(Surface, FVector2D(XY), ProjectWorldTerrainSurface::MaximumFieldTriangles, Z, Error)
            != ProjectWorldTerrainSurface::EFieldSampleResult::Sampled) return false;
        Ground = FProjectWorldCanonicalLoader::CanonicalToUnreal(Bundle, FVector(XY.X, XY.Y, Z));
        return true;
    };
    FVector Threshold;
    if (!Sample(Outside, Door.Start) || !Sample(0, Threshold)) { AddError(Error); return false; }
    AddInfo(FString::Printf(TEXT("Site %s, canonical %s, Terrain %s, foundation allowance %.1f cm, footprint span %.3f cm, doorway rise %.3f cm, slab %.1f cm"),
        *FeatureId, *Bundle.CompileResultHash, *Fit.TerrainArtifact, Kit.MaximumSupportSpan * 100, Fit.Input.SupportSpan * 100,
        Door.Frame.GetLocation().Z + Door.FloorZ - Threshold.Z, Door.FloorZ));
    AddInfo(FString::Printf(TEXT("Fitted plan width %.3f m, depth %.3f m, floors %d, instances %d, doorway width %.3f cm"),
        Fit.Input.Width, Fit.Input.Depth, Fit.Plan.Floors, static_cast<int32>(Fit.Plan.Instances.size()), 2 * Door.HalfOpening));
    const bool bNeighborhood = Input(TEXT("NEIGHBORHOOD")) == TEXT("1");
    UWorld* World = bNeighborhood ? GEditor->GetEditorWorldContext().World() : FAutomationEditorCommonUtils::CreateNewMap();
    if (bNeighborhood && !TestTrue(TEXT("The saved profile map is open"), World && World->GetPackage()->GetName() == Profile.MapPackagePath))
        return false;
    if (!World || !ProjectWorldConstructedRuntimeTest::ConfigurePawn(World, Door.Start, *this, Door.Selection) ||
        !TestEqual(TEXT("Acceptance requires the actual Hero definition"), Door.Selection.Definition.ToString(), FString(TEXT("ObjectDefinition:Hero")))) return false;
    if (bNeighborhood)
    {
        Door.Neighborhood = MakeShared<FProjectBuildingNeighborhood>();
        auto& Visit = *Door.Neighborhood;
        Visit.CellId = Cell->CellId;
        Visit.Fit = MoveTemp(Fit);
        FProjectWorldBuildingMeshBuildResult Full;
        if (!ProjectWorldBuildingMeshBuilder::BuildCell(Bundle, *Cell, Overlays, {}, Full, Error)) {AddError(Error);return false;}
        if (!TestTrue(TEXT("Selected and neighboring massing have identifiable roof probes"), Visit.LocateProbes(Full))) return false;
    }
    else
    {
        UMaterialInterface* Material = UMaterial::GetDefaultMaterial(MD_Surface);
        auto Ground = ProjectWorldBuildingFixture::GroundMesh(*Cell, Bounds, Bundle, Door.Frame.GetLocation(), Error);
        if (!TestTrue(TEXT("Final Terrain triangles cover the approach"), Ground.Triangles().Num() > 0)) return false;
        auto* Terrain = ProjectWorldBuildingFixture::Put(*World, Ground, Door.Frame.GetLocation(), Material, TEXT("EntranceTerrain"));
        if (!TestTrue(TEXT("Canonical Terrain has a mesh"), Terrain && Terrain->GetStaticMesh())) return false;
        Terrain->GetOwner()->Tags.Add(TerrainTag);
        bool Reused;
        AActor* Building = nullptr;
        if (!ProjectBuildingAssembly::Apply(*World, FeatureId, Fit.Plan, Kit, Door.Frame, Material, Building, Reused, Error))
        {
            AddError(Error); return false;
        }
        Building->Tags.Add(AssemblyTag);
        if (!DesignPath.IsEmpty())
        {
            FJsonObject Evidence;
            if (!ProjectWorldBuildingFixture::Capture(*World, *Building, Building->GetComponentsBoundingBox().GetCenter(),
                Input(TEXT("OUTPUT")) / TEXT("building.png"), Evidence))
            {
                AddWarning(TEXT("The exterior capture did not satisfy its visibility check."));
            }
        }
    }
    auto* Settings = NewObject<ULevelEditorPlaySettings>();
    Settings->SetPlayNetMode(PIE_Standalone);
    Settings->SetPlayNumberOfClients(1);
    Settings->SetRunUnderOneProcess(true);
    Settings->bLaunchSeparateServer = false;
    FRequestPlaySessionParams Request;
    Request.EditorPlaySettings = Settings;
    Request.bAllowOnlineSubsystem = false;
    auto& Automation = FAutomationTestFramework::Get();
    Automation.EnqueueLatentCommand(ProjectEditorAutomation::StartPIE(Request));
    Automation.EnqueueLatentCommand(MakeShared<FWalk>(*this, Door));
    Automation.EnqueueLatentCommand(MakeShared<FEndPlayMapCommand>());
    return true;
}
#endif
