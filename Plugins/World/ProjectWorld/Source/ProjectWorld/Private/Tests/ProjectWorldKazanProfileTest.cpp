#include "ProjectWorldBuildingFallback.h"
#include "Presentation/ProjectWorldPerformanceCollector.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "WorldPartition/WorldPartition.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
    constexpr int32 TravelFrames = 180;
    constexpr int32 WarmFrames = 60;
    constexpr int32 SteadyFrames = 600;

    class FKazanVisit final : public IAutomationLatentCommand
    {
    public:
        FKazanVisit(FAutomationTestBase& InTest, UWorld& InWorld, FVector InCenter, TMap<FString,int32> InCounts, FString Directory)
            : Test(InTest), World(&InWorld), Center(InCenter), Expected(MoveTemp(InCounts)), Output(MoveTemp(Directory)) {}
        ~FKazanVisit()
        {
            if (Collector && GEngine) GEngine->RemovePerformanceDataConsumer(Collector);
            if (Camera.IsValid()) Camera->Destroy();
        }

        bool Update() override
        {
            if (Test.HasAnyErrors()) return true;
            if (!World.IsValid()) { Test.AddError(TEXT("Profile world ended during the visit")); return true; }
            if (Frame == GFrameCounter) return false;
            Frame = GFrameCounter;
            if (FPlatformTime::Seconds() - Start > 240)
            {
                Test.AddError(FString::Printf(TEXT("Kazan visit %d timed out during phase %d, hosts=%d ready=%d"), Visit, int(Phase), Sites.Num(), Ready));
                return true;
            }
            auto* PC = World->GetFirstPlayerController();
            auto* Hero = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
            if (!Hero)
            {
                if (Camera.IsValid()) { Test.AddError(TEXT("Possessed pawn disappeared during the visit")); return true; }
                return false;
            }
            if (!Camera.IsValid())
            {
                if (!Test.TestTrue(TEXT("Cooked spatial streaming and the project Hero"), World->GetWorldPartition() &&
                    World->GetWorldPartition()->IsStreamingEnabled() && Hero->GetClass()->GetPathName() == TEXT("/Script/ProjectCharacter.DefinitionCharacter"))) return true;
                Camera = World->SpawnActor<ACameraActor>();
                if (!Test.TestNotNull(TEXT("Profile camera"), Camera.Get())) return true;
                Camera->GetCameraComponent()->bConstrainAspectRatio = false;
                Hero->GetCharacterMovement()->StopMovementImmediately();
                Hero->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
                PC->SetViewTarget(Camera.Get());
                Move(*Hero, 0);
                bAssembly = FParse::Param(FCommandLine::Get(), TEXT("ProjectExpectBuildingAssembly"));
                if (!Test.TestEqual(TEXT("Actual runtime enrollment"), FModuleManager::Get().IsModuleLoaded(TEXT("ProjectBuildingAssembly")), bAssembly)) return true;
                Collector = MakeShared<FProjectWorldPerformanceCollector>();
                GEngine->AddPerformanceDataConsumer(Collector);
                return false;
            }
            if (Phase == EPhase::Locate)
            {
                if (!World->GetWorldPartition()->IsStreamingCompleted(nullptr)) return false;
                Sites.Reset();
                for (TActorIterator<AActor> It(World.Get()); It; ++It)
                    if (auto* S = It->FindComponentByClass<UProjectWorldBuildingFallback>(); S && Expected.Contains(S->Site.FeatureId))
                    {
                        if (Sites.Contains(S->Site.FeatureId)) { Test.AddError(TEXT("Duplicate geographic host")); return true; }
                        Sites.Add(S->Site.FeatureId, S);
                    }
                if (Sites.Num() != Expected.Num()) return false;
                for (const auto& Pair : Sites)
                {
                    auto* Site = Pair.Value.Get();
                    FHitResult Hit;
                    const FVector Roof = Site->Bounds.Origin + FVector(0,0,Site->Bounds.BoxExtent.Z);
                    if (!Test.TestTrue(*Pair.Key, Site->HasBegunPlay() && Site->IsVisible() && !Site->Site.Revision.IsEmpty() &&
                        World->LineTraceSingleByChannel(Hit, Roof+FVector(0,0,50), Roof-FVector(0,0,50), ECC_Pawn) && Hit.GetComponent() == Site))
                        return true;
                }
                const FIntPoint Size = GEngine->GameViewport->Viewport->GetSizeXY();
                Test.AddInfo(FString::Printf(TEXT("Cooked Kazan viewport %dx%d; far %s; near %s; view pitch=-16 yaw=0; FOV=%.1f"),
                    Size.X, Size.Y, *Far().ToString(), *Center.ToString(), Camera->GetCameraComponent()->FieldOfView));
                if (!Test.TestTrue(TEXT("1440p profile viewport"), Size == FIntPoint(2560,1440))) return true;
                Phase = EPhase::Far;
                return false;
            }

            FVector Eye; FRotator Rotation;
            PC->GetPlayerViewPoint(Eye, Rotation);
            int32 ReadyNow = 0, Groups = 0, Instances = 0;
            bool AllDistant = true;
            for (const auto& Pair : Sites)
            {
                auto* S = Pair.Value.Get();
                if (!S) { Test.AddError(TEXT("Host streamed out during the local profile")); return true; }
                TInlineComponentArray<UInstancedStaticMeshComponent*> Detail(S->GetOwner());
                int32 Count = 0;
                for (const auto* C : Detail) Count += C->GetInstanceCount();
                if (S->GetDetailState() == EProjectBuildingDetailState::Ready)
                {
                    if (Detail.Num() != 4 || Count != Expected.FindChecked(Pair.Key) || S->IsVisible() ||
                        S->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
                    { Test.AddError(TEXT("Realized detail differs from census for ") + Pair.Key); return true; }
                    ++ReadyNow;
                }
                if (S->GetDetailState() == EProjectBuildingDetailState::Refused) { Test.AddError(TEXT("Refused detail: ") + Pair.Key); return true; }
                AllDistant &= S->GetDetailState() == EProjectBuildingDetailState::Distant && S->IsVisible() &&
                    S->GetCollisionEnabled() == ECollisionEnabled::QueryOnly && Detail.IsEmpty();
                if (Phase == EPhase::Approach)
                {
                    if (!Entered.Contains(Pair.Key) && S->Bounds.GetBox().ComputeSquaredDistanceToPoint(Eye) <= FMath::Square(3500.0))
                        Entered.Add(Pair.Key, Now());
                    if (!ReadyAt.Contains(Pair.Key) && S->GetDetailState() == EProjectBuildingDetailState::Ready)
                    {
                        for (const auto* C : Detail)
                        {
                            auto* Material = C->GetMaterial(0);
                            if (!Material || Material != S->GetDetailMaterial() ||
                                !Material->CheckMaterialUsage_Concurrent(MATUSAGE_InstancedStaticMeshes))
                            { Test.AddError(TEXT("Cooked ISM material unavailable for ") + Pair.Key); return true; }
                        }
                        ReadyAt.Add(Pair.Key, Now());
                    }
                }
                Groups += Detail.Num();
                Instances += Count;
            }
            Ready = ReadyNow;
            const bool Stable = bAssembly ? Ready == Sites.Num() : AllDistant;
            if (!bAssembly && !AllDistant)
            {
                Test.AddError(FString::Printf(TEXT("Disabled Assembly failed the fallback control: ready=%d components=%d instances=%d"),
                    Ready, Groups, Instances));
                return true;
            }
            if (Phase == EPhase::Far)
            {
                if (!AllDistant || !Eye.Equals(Far(), 5)) { Settled = 0; return false; }
                if (++Settled < WarmFrames) return false;
                ++Visit;
                Begin(TEXT("approach"));
                Entered.Reset();
                ReadyAt.Reset();
                Travel = 0;
                Phase = EPhase::Approach;
            }
            if (Phase == EPhase::Approach)
            {
                if (Travel < TravelFrames) { Move(*Hero, ++Travel / double(TravelFrames)); return false; }
                if (!Stable || !Eye.Equals(Center,5) || !World->GetWorldPartition()->IsStreamingCompleted(nullptr)) return false;
                if (!Test.TestEqual(TEXT("Camera entered each site's 35 m bounds"), Entered.Num(), Sites.Num())) return true;
                Collector->EndRoute();
                for (const auto& Pair : ReadyAt)
                    Test.AddInfo(FString::Printf(TEXT("Kazan visit=%d site=%s range_to_ready_ms=%.3f"), Visit,
                        *Pair.Key, 1000*(Pair.Value-Entered.FindChecked(Pair.Key))));
                Test.AddInfo(FString::Printf(TEXT("Kazan visit=%d ready=%d components=%d instances=%d"), Visit, Ready, Groups, Instances));
                Settled = 0;
                Phase = EPhase::Warm;
                return false;
            }
            if (Phase == EPhase::Warm || Phase == EPhase::Resident)
            {
                if (!Stable || !Eye.Equals(Center,5) || !World->GetWorldPartition()->IsStreamingCompleted(nullptr))
                { Test.AddError(TEXT("Residency, camera or streaming changed during fixed-pose observation")); return true; }
                if (Phase == EPhase::Warm && ++Settled == WarmFrames) { Begin(TEXT("resident"), SteadyFrames); Phase = EPhase::Resident; }
                if (Phase != EPhase::Resident || Collector->FramesFor(Route).Num() < SteadyFrames) return false;
                Begin(TEXT("departure"));
                Travel = 0;
                Phase = EPhase::Depart;
                return false;
            }
            if (Phase == EPhase::Depart)
            {
                if (Travel < TravelFrames) { Move(*Hero, 1. - ++Travel / double(TravelFrames)); return false; }
                if (!AllDistant || !Eye.Equals(Far(),5) || !World->GetWorldPartition()->IsStreamingCompleted(nullptr)) return false;
                Collector->EndRoute();
                Test.AddInfo(FString::Printf(TEXT("Kazan exit visit=%d ready=%d components=%d instances=%d process_mib=%.1f"),
                    Visit, Ready, Groups, Instances, FPlatformMemory::GetStats().UsedPhysical / 1048576.));
                if (Visit == 3)
                {
                    for (const FString& Completed : Routes)
                        if (!Report(Completed)) break;
                    return true;
                }
                Phase = EPhase::Far;
                Settled = 0;
            }
            return false;
        }
    private:
        enum class EPhase { Locate, Far, Approach, Warm, Resident, Depart };
        static double Now() { return FPlatformTime::Seconds(); }
        FVector Far() const { return Center - FVector(10000,0,-500); }
        void Move(ACharacter& Hero, double Alpha)
        {
            const FVector Pose = FMath::Lerp(Far(), Center, Alpha);
            Hero.SetActorLocation(Pose-FVector(200,0,0), false, nullptr, ETeleportType::TeleportPhysics);
            Camera->SetActorLocationAndRotation(Pose, FRotator(-16,0,0));
        }
        void Begin(const TCHAR* Label, int32 Limit = 0)
        {
            Route = FString::Printf(TEXT("%d-%s"), Visit, Label);
            Routes.Add(Route);
            Collector->ReserveRoute(Route, Limit ? Limit : TravelFrames+60);
            Collector->BeginRoute(Route, Limit);
        }
        bool Report(const FString& Completed)
        {
            const auto& Frames = Collector->FramesFor(Completed);
            if (!Test.TestTrue(TEXT("Native phase samples"), !Frames.IsEmpty())) return false;
            FString Error;
            if (Completed.EndsWith(TEXT("-resident")) && !ProjectWorldPerformanceMetrics::HasValidSteadySamples(Frames, Error))
            { Test.AddError(Error); return false; }
            const auto S = ProjectWorldPerformanceMetrics::Calculate(Frames);
            Test.AddInfo(FString::Printf(TEXT("Kazan phase=%s frames=%d p95_ms=%.3f max_ms=%.3f game_ms=%.3f render_ms=%.3f gpu_ms=%.3f rhi_ms=%.3f"),
                *Completed, S.SampleCount, S.FrameP95Milliseconds, S.FrameMaxMilliseconds, S.GameP95Milliseconds, S.RenderP95Milliseconds, S.GPUP95Milliseconds, S.RHIP95Milliseconds));
            FString Csv = TEXT("frame_ms,game_ms,render_ms,gpu_ms,rhi_ms\n");
            for (const auto& F : Frames) Csv += FString::Printf(TEXT("%.8f,%.8f,%.8f,%.8f,%.8f\n"), F.FrameMilliseconds,
                F.GameMilliseconds, F.RenderMilliseconds, F.GPUMilliseconds, F.RHIMilliseconds);
            return Test.TestTrue(TEXT("Write native frame timings"), FFileHelper::SaveStringToFile(Csv, *(Output / (Completed + TEXT(".csv"))),
                FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
        }
        FAutomationTestBase& Test;
        TWeakObjectPtr<UWorld> World;
        FVector Center;
        TMap<FString,int32> Expected;
        FString Output, Route;
        TArray<FString> Routes;
        TMap<FString,double> Entered, ReadyAt;
        TWeakObjectPtr<ACameraActor> Camera;
        TMap<FString,TWeakObjectPtr<UProjectWorldBuildingFallback>> Sites;
        TSharedPtr<FProjectWorldPerformanceCollector> Collector;
        EPhase Phase = EPhase::Locate;
        int32 Visit = 0, Settled = 0, Travel = 0, Ready = 0;
        uint64 Frame = 0;
        double Start = FPlatformTime::Seconds();
        bool bAssembly = false;
    };
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectWorldKazanProfile, "Project.World.BuildingAssembly.KazanPerformance",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)
void FProjectWorldKazanProfile::GetTests(TArray<FString>& Names, TArray<FString>& Parameters) const
{
    if (FPlatformProperties::RequiresCookedData() && !FPlatformMisc::GetEnvironmentVariable(TEXT("PROJECT_KAZAN_PROFILE_DIR")).IsEmpty())
    { Names.Add(TEXT("")); Parameters.Add(TEXT("")); }
}

bool FProjectWorldKazanProfile::RunTest(const FString&)
{
    auto* World = GEngine->GetCurrentPlayWorld();
    if (!TestTrue(TEXT("Cooked duplicate of the saved Kazan territory"), FPlatformProperties::RequiresCookedData() &&
        World && World->IsGameWorld() && World->GetPackage()->GetName().StartsWith(TEXT("/ProjectWorldTestData/Generated/BuildingProfile/")))) return false;
    const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("PROJECT_KAZAN_PROFILE_DIR"));
    TArray<FString> Rows;
    if (!TestTrue(TEXT("Authenticated eight-site preparation receipt"), !Root.IsEmpty() &&
        FFileHelper::LoadFileToStringArray(Rows, *(Root / TEXT("cohort.tsv"))) && Rows.Num() == 9)) return false;
    TArray<FString> XYZ;
    Rows[0].ParseIntoArray(XYZ, TEXT("\t"));
    FVector Center = FVector::ZeroVector;
    if (!TestTrue(TEXT("Measured viewpoint"), XYZ.Num()==3 && LexTryParseString(Center.X,*XYZ[0]) &&
        LexTryParseString(Center.Y,*XYZ[1]) && LexTryParseString(Center.Z,*XYZ[2]) && !Center.ContainsNaN())) return false;
    TMap<FString,int32> Counts;
    for (int32 I=1; I<Rows.Num(); ++I)
    {
        FString Id, Value;
        int32 Count = 0;
        if (!TestTrue(TEXT("Unique expected geographic identity and positive instance count"),
            Rows[I].Split(TEXT("\t"), &Id, &Value) && Id.StartsWith(TEXT("alis:osm:way:")) &&
            !Counts.Contains(Id) && LexTryParseString(Count,*Value) && Count>0)) return false;
        Counts.Add(Id,Count);
    }
    FString Out;
    if (!TestTrue(TEXT("Runner supplies a fresh report directory"),
        FParse::Value(FCommandLine::Get(), TEXT("ReportExportPath="), Out) && FPaths::DirectoryExists(Out))) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FKazanVisit(*this, *World, Center, MoveTemp(Counts), Out));
    return true;
}
#endif
