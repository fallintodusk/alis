#include "ProjectWorldBuildingFallback.h"
#include "ProjectWorldTerrainRuntimeRole.h"
#include "Tests/ProjectWorldConstructedRuntimePawn.h"
#include "Tests/ProjectEditorPlaySession.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Editor.h"
#include "PCGComponent.h"
#include "PCGGraph.h"
#include "PCGWorldActor.h"
#include "Subsystems/PCGSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "FileHelpers.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "Materials/MaterialInterface.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionHelpers.h"
#include "WorldPartition/WorldPartitionActorDescInstance.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
    const FString HandoffFeatureId = TEXT("alis:building_fixture:way:2001");
    struct FVisit
    {
        ProjectWorldConstructedRuntimeTest::FPawnSelection Selection;
        FTransform Frame;
        FVector Entrance;
        FVector Start;
        FVector Far;
        FVector Roof;
    };

    class FHandoffVisit final : public IAutomationLatentCommand
    {
    public:
        FHandoffVisit(FAutomationTestBase& InTest, const FVisit& InVisit) : Test(InTest), Visit(InVisit) {}

        bool Update() override
        {
            UWorld* World = GEditor->PlayWorld.Get();
            if (Test.HasAnyErrors() || !Test.TestNotNull(TEXT("PIE world"), World)) return true;
            if (LastFrame == GFrameCounter) return false;
            LastFrame = GFrameCounter;
            if (!Hero.IsValid())
            {
                ACharacter* Player;
                APlayerController* Controller;
                if (Stage != EStage::Far || !ProjectWorldConstructedRuntimeTest::SpawnPawn(World, Visit.Far, Visit.Selection, Test, Player, Controller)) return true;
                Hero = Player;
                FlyTo(Visit.Far);
            }
            UProjectWorldBuildingFallback* Far = nullptr;
            for (TActorIterator<AActor> It(World); It && !Far; ++It)
                if (auto* Site = It->FindComponentByClass<UProjectWorldBuildingFallback>(); Site && Site->Site.FeatureId == HandoffFeatureId) Far = Site;
            if (FPlatformTime::Seconds() - StageStart > 35)
            {
                auto* PCG = Far ? Far->GetOwner()->FindComponentByClass<UPCGComponent>() : nullptr;
                if (Far) Test.AddInfo(FString::Printf(TEXT("Host on timeout: registered=%d begun=%d owner_begun=%d level_visible=%d state=%d"),
                    Far->IsRegistered(), Far->HasBegunPlay(), Far->GetOwner()->HasActorBegunPlay(), Far->GetOwner()->GetLevel()->bIsVisible, int32(Far->GetDetailState())));
                auto* Subsystem = World->GetSubsystem<UPCGSubsystem>();
                FVector Camera; FRotator Rotation;
                World->GetFirstPlayerController()->GetPlayerViewPoint(Camera, Rotation);
                TArray<UInstancedStaticMeshComponent*> Groups;
                if (Far) Far->GetOwner()->GetComponents(Groups);
                if (PCG && Subsystem)
                    Test.AddInfo(FString::Printf(TEXT("Native demand registered=%d graph=%s active=%d radius=%.1f generating=%d"),
                        Subsystem->GetAllRegisteredExecutionSources().Contains(PCG), *GetNameSafe(PCG->GetGraph()), PCG->bActivated,
                        PCG->GetGenerationRadiusFromGrid(PCGHiGenGrid::UnboundedGridSize()), PCG->IsGenerating()));
                Test.AddError(FString::Printf(TEXT("Stage %d timeout. Far=%s visible=%d groups=%d PCG=%s begun=%d generated=%d worldActor=%s bounds=%s Hero=%s camera=%s roof=%s"),
                    int32(Stage), *GetNameSafe(Far), Far && Far->IsVisible(), Groups.Num(), *GetNameSafe(PCG), PCG && PCG->HasBegunPlay(),
                    PCG && PCG->bGenerated, *GetNameSafe(Subsystem ? Subsystem->GetPCGWorldActor() : nullptr),
                    PCG ? *PCG->GetGridBounds().ToString() : TEXT("absent"), *Hero->GetActorLocation().ToString(),
                    *Camera.ToString(), *Visit.Roof.ToString()));
                return true;
            }
            if (Stage == EStage::Unloaded)
            {
                if (Far || !World->GetWorldPartition()->IsStreamingCompleted(nullptr)) return false;
                Test.AddInfo(TEXT("Handoff: occupied cell unloaded after last pawn left"));
                Neighbor.Reset();
                FlyTo(Visit.Far);
                Advance(EStage::Retired);
                return false;
            }
            if (!Far) return false;
            auto* Owner = Far->GetOwner();
            TInlineComponentArray<UInstancedStaticMeshComponent*> Detail(Owner);
            FHitResult Hit;
            const FVector Up(0,0,45);
            const bool bDetailRoof = World->LineTraceSingleByChannel(Hit, Visit.Roof+Up, Visit.Roof-Up, ECC_Pawn) && Hit.GetActor() == Owner;
            const bool bFarOnly = Far->IsVisible() && Far->GetCollisionEnabled() == ECollisionEnabled::QueryOnly &&
                Detail.IsEmpty() && bDetailRoof && Hit.GetComponent() == Far;
            const bool bNear = !Far->IsVisible() && !Detail.IsEmpty() && bDetailRoof;
            auto* Move = Hero->GetCharacterMovement();
            if (Stage == EStage::Far || Stage == EStage::Retired)
            {
                if (!bFarOnly) return false;
                if (!Neighbor.IsValid() && !FindNeighbor(*World, Owner)) return false;
                if (!NeighborIntact(*World)) return true;
                Test.AddInfo(Stage == EStage::Far ? TEXT("Handoff: far fallback only") : TEXT("Handoff: detail and collision retired"));
                FlyTo(Visit.Start + FVector(0,0,160));
                Advance(EStage::Arrive);
            }
            else if (Stage == EStage::Arrive)
            {
                if (!bNear) return false;
                if (!NeighborIntact(*World)) return true;
                ++Visits;
                Test.AddInfo(FString::Printf(TEXT("Handoff: native near visit %d, %d mesh groups"), Visits, Detail.Num()));
                Move->SetMovementMode(MOVE_Falling);
                Advance(EStage::Enter);
            }
            else if (Stage == EStage::Band)
            {
                if (!Test.TestTrue(TEXT("Detail remains within the cleanup hysteresis band"), bNear)) return true;
                if (FPlatformTime::Seconds() - StageStart > 1)
                {
                    FActorSpawnParameters Params;
                    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                    const FVector Position = Visit.Frame.TransformPosition(Visit.Entrance + FVector(0,200,100));
                    auto* StationaryPawn = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), Position, FRotator::ZeroRotator, Params);
                    if (!Test.TestNotNull(TEXT("Independent occupant"), StationaryPawn)) return true;
                    StationaryPawn->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
                    Occupant = StationaryPawn;
                    FlyTo(Visit.Far + FVector(1000000,0,0));
                    Advance(EStage::Occupied);
                }
            }
            else if (Stage == EStage::Refused)
            {
                auto* Failed = Unavailable.Get();
                if (!Failed || Failed->GetDetailState() != EProjectBuildingDetailState::Refused) return false;
                TInlineComponentArray<UInstancedStaticMeshComponent*> RefusedDetail(Failed->GetOwner());
                FHitResult GuardHit;
                const FVector Center = Failed->Bounds.Origin;
                const FVector Probe(0,0,Failed->Bounds.BoxExtent.Z + 30);
                const bool bHit = World->LineTraceSingleByChannel(GuardHit, Center+Probe, Center, ECC_Pawn);
                Test.TestTrue(TEXT("The refused fallback stays visible"), Failed->IsVisible());
                Test.TestTrue(TEXT("The refused host has no detail"), RefusedDetail.IsEmpty());
                Test.TestTrue(TEXT("The fallback enables query collision"), Failed->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
                Test.TestTrue(FString::Printf(TEXT("Pawn trace at %s must hit the refused prism (hit %s at %s)"),
                    *Center.ToString(), *GetNameSafe(GuardHit.GetComponent()), *GuardHit.ImpactPoint.ToString()), bHit && GuardHit.GetComponent() == Failed);
                Test.TestTrue(TEXT("The admitted site's floor and roof remain active"), bNear);
                NeighborIntact(*World);
                if (Test.HasAnyErrors()) return true;
                Test.AddInfo(TEXT("Handoff: unavailable module guarded; stale revision refused"));
                Failed->GetOwner()->Destroy();
                return true;
            }
            else if (Stage == EStage::Occupied)
            {
                if (!Test.TestTrue(TEXT("A pawn inside keeps its floor after the player leaves"), bNear)) return true;
                const auto* Demand = Owner->FindComponentByClass<UPCGComponent>();
                const auto* Partition = World->GetWorldPartition();
                const bool bRemote = Partition->GetStreamingSources().ContainsByPredicate([&](const auto& Source)
                {
                    return FVector::DistSquared(Source.Location, Hero->GetActorLocation()) < FMath::Square(1000.);
                });
                if (Demand && !Demand->bGenerated && bRemote && Partition->IsStreamingCompleted(nullptr) &&
                    FPlatformTime::Seconds() - StageStart > 1)
                {
                    if (!Test.TestTrue(TEXT("The independent occupant leaves after native cleanup"), Occupant.IsValid() && Occupant->Destroy())) return true;
                    Test.AddInfo(TEXT("Handoff: occupied floor retained after native cleanup"));
                    Advance(EStage::Unloaded);
                }
            }
            else
            {
                if (!Test.TestTrue(TEXT("The occupied doorway retains detail"), bNear)) return true;
                const double Y = Visit.Frame.InverseTransformPosition(Hero->GetActorLocation()).Y;
                AActor* Floor = Move->CurrentFloor.HitResult.GetActor();
                if (Stage == EStage::Enter && Y >= 190 && Floor == Owner && Move->IsMovingOnGround())
                {
                    Test.AddInfo(TEXT("Handoff: Hero entered on fitted floor"));
                    Move->StopMovementImmediately();
                    Advance(EStage::Exit);
                }
                else if (Stage == EStage::Exit && Y <= -210 && Floor && ProjectWorldTerrainRuntimeRole::HasRole(*Floor) && Move->IsMovingOnGround())
                {
                    Test.AddInfo(TEXT("Handoff: Hero exited onto Terrain"));
                    if (Visits == 1)
                    {
                        FlyTo(Visit.Frame.TransformPosition(FVector(Visit.Entrance.X, -4250, 130)));
                        Advance(EStage::Band);
                    }
                    else
                    {
                        AActor* Control = World->SpawnActor<AActor>();
                        auto* Box = NewObject<UBoxComponent>(Control);
                        Control->SetRootComponent(Box);
                        Box->SetBoxExtent(FVector(160, 5, 180));
                        Box->SetCollisionProfileName(TEXT("BlockAll"));
                        Box->SetWorldTransform(FTransform(Visit.Frame.GetRotation(), Visit.Frame.TransformPosition(Visit.Entrance+FVector(0,5,80))));
                        Box->RegisterComponent();
                        Blocker = Control;
                        Advance(EStage::Sealed);
                    }
                }
                else if (Stage == EStage::Sealed)
                {
                    if (!Test.TestTrue(TEXT("The sealed doorway prevents entry"), Y < 0)) return true;
                    FCollisionQueryParams Query;
                    Query.AddIgnoredActor(Hero.Get());
                    const FVector Position = Hero->GetActorLocation();
                    if (World->LineTraceSingleByChannel(Hit, Position, Position+Visit.Frame.GetUnitAxis(EAxis::Y)*52, ECC_Pawn, Query) &&
                        Hit.GetActor() == Blocker.Get())
                    {
                        if (BlockedSince == 0) BlockedSince = FPlatformTime::Seconds();
                        if (FPlatformTime::Seconds()-BlockedSince > 1)
                        {
                            Test.AddInfo(TEXT("Handoff: second entry sealed control blocked"));
                            auto* Fault = World->SpawnActor<AActor>();
                            auto* Guard = NewObject<UProjectWorldBuildingFallback>(Fault);
                            Fault->SetRootComponent(Guard);
                            Guard->SetStaticMesh(Far->GetStaticMesh());
                            Guard->SetMaterial(0, Far->GetMaterial(0));
                            Guard->SetCollisionProfileName(TEXT("BlockAll"));
                            Guard->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                            Guard->SetWorldLocation(Visit.Roof + FVector(0,0,500));
                            Guard->CellId = Far->CellId;
                            Guard->Site = Far->Site;
                            Guard->Site.FeatureId += TEXT("/unavailable-control");
                            Guard->Site.Modules[0] = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(Far->GetMaterial(0)));
                            Guard->RegisterComponent();
                            if (!Test.TestFalse(TEXT("A stale revision cannot claim the new host"),
                                Guard->SetDetailState(TEXT("stale"), EProjectBuildingDetailState::Ready))) return true;
                            Unavailable = Guard;
                            Advance(EStage::Refused);
                            return false;
                        }
                    }
                    else BlockedSince = 0;
                }
                Hero->AddMovementInput(Visit.Frame.GetUnitAxis(EAxis::Y), Stage == EStage::Exit ? -1 : 1);
            }
            return false;
        }
    private:
        enum class EStage {Far, Arrive, Enter, Exit, Band, Occupied, Unloaded, Retired, Sealed, Refused};
        void Advance(EStage Next) { Stage=Next; StageStart=FPlatformTime::Seconds(); }
        void FlyTo(const FVector& Position)
        {
            Hero->GetCharacterMovement()->StopMovementImmediately();
            Hero->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
            Hero->SetActorLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
        }
        bool FindNeighbor(UWorld& World, AActor* Selected)
        {
            for (TActorIterator<AStaticMeshActor> It(&World); It; ++It)
            {
                if (*It == Selected || !It->ActorHasTag(TEXT("ProjectWorld.BuildingMassing.v2"))) continue;
                const FBox Bounds = It->GetComponentsBoundingBox(true);
                for (int X=0; X<16; ++X) for (int Y=0; Y<16; ++Y)
                {
                    FVector P = Bounds.Min + Bounds.GetSize()*FVector((X+.5)/16,(Y+.5)/16,1);
                    FHitResult Hit;
                    if (World.LineTraceSingleByChannel(Hit, P+FVector(0,0,100), P-FVector(0,0,5000), ECC_Pawn) &&
                        Hit.GetActor() == *It && Hit.ImpactNormal.Z > .9)
                    { Neighbor=*It; NeighborRoof=Hit.ImpactPoint; return true; }
                }
            }
            return false;
        }
        bool NeighborIntact(UWorld& World)
        {
            FHitResult Hit;
            const FVector Delta(0,0,20);
            return Test.TestTrue(TEXT("Neighbor retains the same physical roof"),
                World.LineTraceSingleByChannel(Hit, NeighborRoof+Delta, NeighborRoof-Delta, ECC_Pawn) &&
                Hit.GetActor() == Neighbor.Get() && FMath::Abs(Hit.ImpactPoint.Z-NeighborRoof.Z) < .1);
        }
        FAutomationTestBase& Test;
        FVisit Visit;
        EStage Stage = EStage::Far;
        int Visits = 0;
        double StageStart = FPlatformTime::Seconds(), BlockedSince = 0;
        uint64 LastFrame = 0;
        TWeakObjectPtr<ACharacter> Hero, Occupant;
        TWeakObjectPtr<UProjectWorldBuildingFallback> Unavailable;
        TWeakObjectPtr<AActor> Neighbor, Blocker;
        FVector NeighborRoof;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectWorldBuildingHandoffPIE, "Project.World.BuildingAssembly.RuntimeHandoff",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)
bool FProjectWorldBuildingHandoffPIE::RunTest(const FString&)
{
    auto* World = GEditor->GetEditorWorldContext().World();
    if (!TestTrue(TEXT("The disposable saved neighborhood is open"), World && World->GetWorldPartition() &&
        World->GetPackage()->GetName().StartsWith(TEXT("/ProjectWorldTestData/Generated/BuildingAssemblyD36/")))) return false;
    FVisit Visit;
    int Count = 0;
    FWorldPartitionHelpers::ForEachActorWithLoading(World->GetWorldPartition(), [&](const FWorldPartitionActorDescInstance* Desc)
    {
        const auto* Actor = Desc->GetActor();
        auto* Far = Actor ? Actor->FindComponentByClass<UProjectWorldBuildingFallback>() : nullptr;
        if (!Far || Far->Site.FeatureId != HandoffFeatureId) return true;
        ++Count;
        const auto& S = Far->Site;
        Visit.Frame = Actor->GetActorTransform();
        const int32 Bays = FMath::CeilToInt(S.Dimensions.X/S.PanelWidth);
        Visit.Entrance = FVector((S.EntranceBay+.5)*S.Dimensions.X/Bays*100, 0, S.SlabThickness*100);
        Visit.Start = Visit.Frame.TransformPosition(Visit.Entrance+FVector(0,-265,0));
        Visit.Far = Visit.Frame.TransformPosition(Visit.Entrance+FVector(0,-8000,200));
        Visit.Roof = Visit.Frame.TransformPosition(FVector(S.Dimensions.X/2,S.Dimensions.Y/2,S.Dimensions.Z)*100);
        return true;
    });
    if (!TestEqual(TEXT("One saved World fallback for the enrolled site"), Count, 1) ||
        !ProjectWorldConstructedRuntimeTest::ConfigurePawn(World, Visit.Far, *this, Visit.Selection) ||
        !TestEqual(TEXT("Actual Hero definition"), Visit.Selection.Definition.ToString(), FString(TEXT("ObjectDefinition:Hero")))) return false;
    if (FParse::Param(FCommandLine::Get(), TEXT("ProjectBuildingPackagedStart")))
    {
        TActorIterator<APlayerStart> Starts(World);
        if (!TestTrue(TEXT("Disposable neighborhood has one test player start"), bool(Starts))) return false;
        APlayerStart* Start = *Starts;
        ++Starts;
        if (!TestFalse(TEXT("Interior start is unambiguous"), bool(Starts))) return false;
        const FVector PIEStart = Start->GetActorLocation();
        Start->SetIsSpatiallyLoaded(false);
        Start->PlayerStartTag = TEXT("BuildingColdArrival");
        Start->SetActorLocation(Visit.Frame.TransformPosition(Visit.Entrance + FVector(0,10,95)));
        Start->MarkPackageDirty();
        UPackage* Package = Start->GetExternalPackage() ? Start->GetExternalPackage() : Start->GetPackage();
        if (!TestTrue(TEXT("Save the disposable cold-start location for cooking"),
            UEditorLoadingAndSavingUtils::SavePackages({Package}, false))) return false;
        Start->SetActorLocation(PIEStart);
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
    Automation.EnqueueLatentCommand(MakeShared<FHandoffVisit>(*this, Visit));
    Automation.EnqueueLatentCommand(MakeShared<FEndPlayMapCommand>());
    return true;
}
#endif
