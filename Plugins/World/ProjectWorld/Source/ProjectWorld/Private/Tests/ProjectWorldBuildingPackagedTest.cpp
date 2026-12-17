#include "ProjectWorldBuildingFallback.h"
#include "Presentation/ProjectWorldPerformanceCollector.h"
#include "ProjectWorldTerrainRuntimeRole.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Misc/AutomationTest.h"
#include "Modules/ModuleManager.h"
#include "WorldPartition/WorldPartition.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
    class FPackageVisit final : public IAutomationLatentCommand
    {
    public:
        FPackageVisit(FAutomationTestBase& InTest, UWorld& InWorld) : Test(InTest), World(&InWorld) {}

        ~FPackageVisit()
        {
            if (Collector.IsValid() && GEngine) GEngine->RemovePerformanceDataConsumer(Collector);
        }

        bool Update() override
        {
            if (!Test.TestTrue(TEXT("Packaged world retained"), World.IsValid()) || Test.HasAnyErrors()) return true;
            if (Frame == GFrameCounter) return false;
            Frame = GFrameCounter;
            const double Now = FPlatformTime::Seconds();
            if (Now - Started > 100)
            {
                Test.AddError(FString::Printf(TEXT("Packaged visit timeout at phase %d"), int(Phase)));
                return true;
            }
            auto* Controller = World->GetFirstPlayerController();
            auto* Hero = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
            if (!Hero) return false;
            auto* Partition = World->GetWorldPartition();
            if (!Test.TestTrue(TEXT("Spatial streaming active"), Partition && Partition->IsStreamingEnabled())) return true;

            UProjectWorldBuildingFallback* Site = nullptr;
            if (Phase <= EPhase::Cold)
            {
                for (TActorIterator<AActor> It(World.Get()); It; ++It)
                    if (auto* C = It->FindComponentByClass<UProjectWorldBuildingFallback>();
                        C && C->HasBegunPlay() && C->Site.FeatureId == TEXT("alis:building_fixture:way:2001"))
                    { Site = C; break; }
            }
            if (Phase == EPhase::Locate)
            {
                if (!Site) return false;
                bAssembly = FParse::Param(FCommandLine::Get(), TEXT("ProjectExpectBuildingAssembly"));
                if (!Test.TestEqual(TEXT("Actual Assembly module enrollment"),
                    FModuleManager::Get().IsModuleLoaded(TEXT("ProjectBuildingAssembly")), bAssembly)) return true;
                if (!Test.TestEqual(TEXT("Actual Hero"), Hero->GetClass()->GetPathName(), FString(TEXT("/Script/ProjectCharacter.DefinitionCharacter")))) return true;
                auto* Start = Cast<APlayerStart>(Controller->StartSpot.Get());
                if (!Test.TestTrue(TEXT("GameMode selected the cooked interior start"), Start &&
                    Start->PlayerStartTag == TEXT("BuildingColdArrival") &&
                    Site->GetStaticMesh()->GetBoundingBox().IsInside(Site->GetComponentTransform().InverseTransformPosition(Start->GetActorLocation())))) return true;
                if (!Hero->GetCharacterMovement()->IsMovingOnGround()) return false;
                const auto* Floor = Hero->GetCharacterMovement()->CurrentFloor.HitResult.GetActor();
                Test.AddInfo(FString::Printf(TEXT("Startup requested=%s actual=%s support=%s floor=%s"),
                    *Start->GetActorLocation().ToString(), *Hero->GetActorLocation().ToString(), *GetNameSafe(Floor),
                    *GetNameSafe(Hero->GetCharacterMovement()->CurrentFloor.HitResult.GetComponent())));
                Test.TestTrue(TEXT("Possessed Hero stands on exterior Terrain"), Floor && ProjectWorldTerrainRuntimeRole::HasRole(*Floor));
                Test.TestTrue(TEXT("Hero remains beside the selected start"), FVector::Dist2D(Hero->GetActorLocation(), Start->GetActorLocation()) < 220);
                if (!Test.TestFalse(TEXT("Hero is clear of the guarded interior"), Site->GetStaticMesh()->GetBoundingBox().IsInside(
                    Site->GetComponentTransform().InverseTransformPosition(Hero->GetActorLocation()))) || Test.HasAnyErrors()) return true;
                ExitStart = Start->GetActorLocation();
                FVector Face = Site->GetComponentTransform().InverseTransformPosition(ExitStart + Site->GetOwner()->GetActorForwardVector() * 160);
                Face.Y = Site->GetStaticMesh()->GetBoundingBox().Min.Y;
                EdgeStart = Site->GetComponentTransform().TransformPosition(Face) -
                    Site->GetOwner()->GetActorRightVector() * GetDefault<ACharacter>()->GetCapsuleComponent()->GetScaledCapsuleRadius()*.5;
                Interior = Site->Bounds.Origin;
                Home = Site->GetOwner()->GetActorLocation();
                Fly(*Hero, bAssembly ? Home + FVector(0,-500,300) : Home + FVector(1000000,0,500));
                Phase = bAssembly ? EPhase::Enter : EPhase::Cold;
                return false;
            }
            if (Phase == EPhase::Enter)
            {
                if (!Site || Site->GetDetailState() != EProjectBuildingDetailState::Ready) return false;
                const FVector Inside = Site->GetOwner()->GetActorTransform().TransformPosition(
                    FVector(Site->Site.Dimensions.X * 50, 180, Site->Site.SlabThickness * 100 + 100));
                auto* Pawn = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), Inside, FRotator::ZeroRotator);
                if (!Test.TestNotNull(TEXT("Independent interior occupant"), Pawn)) return true;
                Pawn->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
                Occupant = Pawn;
                Fly(*Hero, Home + FVector(1000000,0,500));
                Phase = EPhase::Occupied;
                return false;
            }
            if (Phase == EPhase::Occupied)
            {
                if (!Test.TestTrue(TEXT("Occupied owning cell stays activated"), Site && Occupant.IsValid() &&
                    Site->GetDetailState() == EProjectBuildingDetailState::Ready)) return true;
                const bool bRemote = Partition->GetStreamingSources().ContainsByPredicate([&](const auto& Source)
                {
                    return FVector::DistSquared(Source.Location, Hero->GetActorLocation()) < FMath::Square(1000.);
                });
                if (!bRemote || !Partition->IsStreamingCompleted(nullptr)) return false;
                FHitResult Floor;
                FCollisionQueryParams Query;
                Query.AddIgnoredActor(Occupant.Get());
                const FVector P = Occupant->GetActorLocation();
                if (!Test.TestTrue(TEXT("Occupied floor survives the departure of the player streaming source"),
                    World->LineTraceSingleByChannel(Floor, P, P-FVector(0,0,200), ECC_Pawn, Query) &&
                    Floor.GetActor() == Site->GetOwner() && Cast<UInstancedStaticMeshComponent>(Floor.GetComponent()))) return true;
                Occupant->Destroy();
                Phase = EPhase::Cold;
                return false;
            }
            if (Phase == EPhase::Cold)
            {
                if (Site || !Partition->IsStreamingCompleted(nullptr)) return false;
                // An independent pawn can predate activation of the cell around it.
                auto* Resident = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), ExitStart, FRotator::ZeroRotator);
                if (!Test.TestNotNull(TEXT("Pawn predates cell activation"), Resident)) return true;
                Resident->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
                auto* OutsidePawn = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), EdgeStart, FRotator::ZeroRotator);
                if (!Test.TestNotNull(TEXT("Exterior pawn grazes the cold boundary"), OutsidePawn)) return true;
                OutsidePawn->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
                APawn* Probe = World->GetAuthGameMode()->SpawnDefaultPawnAtTransform(Controller, FTransform(Interior));
                for (TActorIterator<AActor> It(World.Get()); It && !Site; ++It)
                    if (auto* C = It->FindComponentByClass<UProjectWorldBuildingFallback>();
                        C && C->IsRegistered() && C->Site.FeatureId == TEXT("alis:building_fixture:way:2001")) Site = C;
                if (!Test.TestNotNull(TEXT("Arrival activated the destination before spawn returned"), Site)) return true;
                const FVector Center = Site->Bounds.Origin;
                FHitResult Hit;
                FCollisionQueryParams Query;
                if (Probe) Query.AddIgnoredActor(Probe);
                const FVector From = Center + FVector(0,0,Site->Bounds.BoxExtent.Z + 50);
                const bool bBlocked = World->LineTraceSingleByChannel(Hit, From, Center, ECC_Pawn, Query) && Hit.GetComponent() == Site;
                Test.TestTrue(TEXT("World already physically guards the cold site"), bBlocked);
                if (Probe)
                {
                    Test.TestFalse(TEXT("Adjusted pawn is free of blocking geometry"), World->EncroachingBlockingGeometry(
                        Probe, Probe->GetActorLocation(), Probe->GetActorRotation()));
                    const auto* Character = CastChecked<ACharacter>(Probe);
                    FFindFloorResult Floor;
                    Character->GetCharacterMovement()->FindFloor(Probe->GetActorLocation(), Floor, false);
                    Test.TestTrue(TEXT("Adjusted walking pawn has physical support before possession"), Floor.IsWalkableFloor());
                    Test.AddInfo(FString::Printf(TEXT("Adjusted arrival at %s on %s"), *Probe->GetActorLocation().ToString(),
                        *GetNameSafe(Floor.HitResult.GetComponent())));
                }
                Test.AddInfo(FString::Printf(TEXT("Cold arrival module=%d guard_hit=%d spawn=%s"), bAssembly, bBlocked,
                    Probe ? TEXT("adjusted") : TEXT("refused")));
                auto* Edge = OutsidePawn->GetCapsuleComponent();
                if (!Test.TestTrue(TEXT("Exterior control intersects the wall with its center outside"), Site->ComponentOverlapComponent(
                    Edge, Edge->GetComponentLocation(), Edge->GetComponentQuat(), FCollisionQueryParams::DefaultQueryParam) &&
                    !Site->GetStaticMesh()->GetBoundingBox().IsInside(Site->GetComponentTransform().InverseTransformPosition(Edge->GetComponentLocation())))) return true;
                auto* Capsule = Resident->GetCapsuleComponent();
                if (!Test.TestTrue(TEXT("Only the pre-existing resident has an exit through the new guard"),
                    Capsule->GetMoveIgnoreComponents().Contains(Site) && !OutsidePawn->GetCapsuleComponent()->GetMoveIgnoreComponents().Contains(Site))) return true;
                OutsidePawn->Destroy();
                const FVector Exit = -Site->GetOwner()->GetActorRightVector() * 170;
                const FVector Before = Resident->GetActorLocation();
                Resident->AddActorWorldOffset(Exit*.1, true, &Hit);
                Test.TestTrue(TEXT("Resident keeps permission while still intersecting the wall"), Capsule->GetMoveIgnoreComponents().Contains(Site));
                Resident->AddActorWorldOffset(Exit*.9, true, &Hit);
                Test.TestTrue(TEXT("Resident sweeps clear and immediately loses the exit permission"),
                    FVector::Dist(Resident->GetActorLocation(), Before) > 160 && !Capsule->GetMoveIgnoreComponents().Contains(Site));
                Resident->AddActorWorldOffset(-Exit, true, &Hit);
                Test.TestTrue(TEXT("Same resident is physically blocked on reentry"), Hit.bBlockingHit && Hit.GetComponent() == Site);
                Resident->Destroy();
                const auto& S = Site->Site;
                const int32 Bays = FMath::CeilToInt(S.Dimensions.X/S.PanelWidth);
                const FVector Outside = Site->GetOwner()->GetActorTransform().TransformPosition(
                    FVector((S.EntranceBay+.5)*S.Dimensions.X/Bays*100, -190, 0));
                if (!Test.TestTrue(TEXT("Clear arrival control has physical Terrain"), World->LineTraceSingleByChannel(Hit,
                    Outside + FVector(0,0,500), Outside - FVector(0,0,500), ECC_Pawn) && Hit.GetActor() &&
                    ProjectWorldTerrainRuntimeRole::HasRole(*Hit.GetActor()))) return true;
                const FVector Clear = Hit.ImpactPoint + FVector(0,0,Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+5);
                APawn* Control = World->GetAuthGameMode()->SpawnDefaultPawnAtTransform(Controller, FTransform(Clear));
                if (!Test.TestTrue(TEXT("Same mode and definition spawn over the clear approach"),
                    Control && Control->GetClass() == Hero->GetClass())) return true;
                // Both unpossessed probe pawns belong to this disposable process.
                if (Test.HasAnyErrors() || !bAssembly) return true;
                Collector = MakeShared<FProjectWorldPerformanceCollector>();
                GEngine->AddPerformanceDataConsumer(Collector);
                // Separate the load fixture from the saved site's terrain and authored neighbors.
                CenterOfCluster = Home + FVector(0,0,20000);
                for (int32 I=0; I<8; ++I)
                {
                    auto* Actor = World->SpawnActor<AActor>();
                    auto* Root = NewObject<USceneComponent>(Actor);
                    Actor->SetRootComponent(Root);
                    Root->SetMobility(EComponentMobility::Static);
                    const FVector Position = CenterOfCluster + FVector((I%4-1.5)*1300.,(I/4-.5)*1400.,0);
                    Root->SetWorldLocationAndRotation(Position, Site->GetOwner()->GetActorQuat());
                    Root->RegisterComponent();
                    auto* Copy = NewObject<UProjectWorldBuildingFallback>(Actor);
                    Copy->SetupAttachment(Root);
                    Copy->SetMobility(EComponentMobility::Static);
                    Copy->SetRelativeTransform(Site->GetRelativeTransform());
                    Copy->SetStaticMesh(Site->GetStaticMesh());
                    Copy->SetMaterial(0, Site->GetMaterial(0));
                    Copy->SetCollisionProfileName(TEXT("BlockAll"));
                    Copy->CellId = Site->CellId;
                    Copy->Site = Site->Site;
                    Copy->Site.FeatureId += FString::Printf(TEXT("/load/%d"),I);
                    Copy->RegisterComponent();
                    Sites.Add(Copy);
                }
                StartVisit(*Hero, Now);
                return false;
            }
            int32 Ready = 0, Groups = 0, Instances = 0;
            for (const auto& Ref : Sites)
            {
                auto* C = Ref.Get();
                if (!Test.TestNotNull(TEXT("Load fixture host"), C)) return true;
                Ready += C->GetDetailState() == EProjectBuildingDetailState::Ready;
                TInlineComponentArray<UInstancedStaticMeshComponent*> Meshes(C->GetOwner());
                Groups += Meshes.Num();
                for (const auto* Mesh : Meshes) Instances += Mesh->GetInstanceCount();
            }

            if (Phase == EPhase::Approach && Ready == Sites.Num())
            {
                Test.TestTrue(TEXT("All near sites own physical detail"), Groups == 4*Sites.Num() && Instances > Groups);
                Test.AddInfo(FString::Printf(TEXT("Density visit=%d ready=%d latency_ms=%.2f components=%d instances=%d"),
                    Visits, Ready, (Now-VisitStart)*1000, Groups, Instances));
                Report();
                BeginSamples(TEXT("resident"), 600);
                Phase = EPhase::Steady;
            }
            else if (Phase == EPhase::Steady && Collector->FramesFor(Route).Num() >= 600)
            {
                Report();
                BeginSamples(TEXT("retired"));
                Fly(*Hero, CenterOfCluster + FVector(15000,0,500));
                Phase = EPhase::Depart;
            }
            else if (Phase == EPhase::Depart && Groups == 0 && Ready == 0)
            {
                Test.AddInfo(FString::Printf(TEXT("Density visit=%d retired_components=%d instances=%d"), Visits, Groups, Instances));
                Report();
                if (Visits < 3) StartVisit(*Hero, Now);
                else
                {
                    for (const auto& Ref : Sites) Ref->GetOwner()->Destroy();
                    return true;
                }
            }
            return false;
        }
    private:
        enum class EPhase { Locate, Enter, Occupied, Cold, Approach, Steady, Depart };
        void Fly(ACharacter& Hero, const FVector& Position)
        {
            Hero.GetCharacterMovement()->StopMovementImmediately();
            Hero.GetCharacterMovement()->SetMovementMode(MOVE_Flying);
            Hero.SetActorLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
        }
        void StartVisit(ACharacter& Hero, double Now)
        {
            Fly(Hero, CenterOfCluster + FVector(0,0,1500));
            VisitStart = Now;
            ++Visits;
            BeginSamples(TEXT("approach"));
            Phase = EPhase::Approach;
        }
        void BeginSamples(const TCHAR* Label, int32 Limit = 0)
        {
            Route = FString::Printf(TEXT("%d-%s"), Visits, Label);
            Collector->BeginRoute(Route, Limit);
        }
        void Report()
        {
            Collector->EndRoute();
            const auto Stats = ProjectWorldPerformanceMetrics::Calculate(Collector->FramesFor(Route));
            Test.TestTrue(TEXT("Native per-frame samples recorded"), Stats.SampleCount > 0);
            Test.AddInfo(FString::Printf(TEXT("Density phase=%s frames=%d p95_ms=%.2f max_ms=%.2f game_p95_ms=%.2f process_mib=%.1f"),
                *Route, Stats.SampleCount, Stats.FrameP95Milliseconds, Stats.FrameMaxMilliseconds, Stats.GameP95Milliseconds,
                FPlatformMemory::GetStats().UsedPhysical / 1048576.));
        }
        FAutomationTestBase& Test;
        TWeakObjectPtr<UWorld> World;
        TWeakObjectPtr<ACharacter> Occupant;
        TArray<TWeakObjectPtr<UProjectWorldBuildingFallback>> Sites;
        TSharedPtr<FProjectWorldPerformanceCollector> Collector;
        FString Route;
        FVector Interior, Home, CenterOfCluster, ExitStart, EdgeStart;
        EPhase Phase = EPhase::Locate;
        int32 Visits = 0;
        bool bAssembly = false;
        uint64 Frame = 0;
        double Started = FPlatformTime::Seconds(), VisitStart = 0;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectBuildingPackagedVisit, "Project.World.BuildingAssembly.PackagedHandoff",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

bool FProjectBuildingPackagedVisit::RunTest(const FString&)
{
    auto* World = GEngine->GetCurrentPlayWorld();
    if (!TestTrue(TEXT("Cooked Development neighborhood"), FPlatformProperties::RequiresCookedData() && World &&
        World->IsGameWorld() && World->GetPackage()->GetName().StartsWith(TEXT("/ProjectWorldTestData/Generated/BuildingAssemblyD36/"))))
        return false;
    ADD_LATENT_AUTOMATION_COMMAND(FPackageVisit(*this, *World));
    return true;
}
#endif
