#include "ProjectLightComponent.h"
#include "ProjectTimeSubsystem.h"
#include "GeoReferencingSystem.h"
#include "AssetCompilingManager.h"
#include "ChartCreation.h"
#include "ContentStreaming.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameMapsSettings.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionSkyAtmosphereLightIlluminance.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MaterialShared.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Scalability.h"
#include "RHI.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "ShaderCompiler.h"
#include "Slate/SceneViewport.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
    const FString NativeSkyMount = TEXT("/ProjectNativeSkyFixture/");

    class FStartCelestialPIE final : public FStartPIEForAutomationCommand
    {
        TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    public:
        explicit FStartCelestialPIE(const FRequestPlaySessionParams& Request)
            : FStartPIEForAutomationCommand(Request), Settings(Request.EditorPlaySettings.Get()) {}
    };

    class FCelestialFrames final : public IPerformanceDataConsumer
    {
    public:
        int32 Phase = -1;
        FString Rows = TEXT("phase,frame,frame_ms,gpu_ms\n");
        virtual void StartCharting() override {}
        virtual void StopCharting() override {}
        virtual void ProcessFrame(const FFrameData& Frame) override
        {
            Rows += FString::Printf(TEXT("%d,%llu,%.6f,%.6f\n"), Phase, GFrameCounter,
                Frame.TrueDeltaSeconds * 1000, Frame.GPUTimeSeconds * 1000);
        }
    };

    class FCelestialProof final : public IAutomationLatentCommand
    {
        FAutomationTestBase& Test;
        FString Root, NativeDirectory;
        bool Manhattan, Pending = false;
        int32 Phase = -1;
        double Started = FPlatformTime::Seconds(), PhaseStarted = 0;
        TWeakObjectPtr<UProjectTimeSubsystem> Time;
        TWeakObjectPtr<UProjectLightComponent> Light;
        TWeakObjectPtr<AStaticMeshActor> Dome;
        TStrongObjectPtr<UMaterial> SkyMaterial;
        TStrongObjectPtr<UMaterialInstanceDynamic> SkyInstance;
        TSharedPtr<FCelestialFrames> Frames;
        TOptional<Scalability::FQualityLevels> Quality;
        FDateTime Noon, Twilight, Midnight;
        FString Metadata = TEXT("phase,utc,local_time,candidate,camera,rotation,sun_lux,night_lux,night_floor\n");

        bool Finish()
        {
            if (Dome.IsValid()) Dome->Destroy();
            if (Time.IsValid()) Test.TestTrue(TEXT("PC clock restored"), Time->ResetToPcTime());
            if (Quality.IsSet()) Scalability::SetQualityLevels(Quality.GetValue());
            if (Frames)
            {
                GEngine->RemovePerformanceDataConsumer(Frames);
                Test.TestTrue(TEXT("Native timing data saved"), FFileHelper::SaveStringToFile(Frames->Rows, *(Root / TEXT("native-timings.csv"))));
                Frames.Reset();
            }
            Test.TestTrue(TEXT("Actual time and camera saved"), FFileHelper::SaveStringToFile(Metadata, *(Root / TEXT("captures.csv"))));
            if (GEditor->PlayWorld) GEditor->EndPlayMap();
            SkyInstance.Reset(); SkyMaterial.Reset();
            FPackageName::UnRegisterMountPoint(NativeSkyMount, NativeDirectory);
            return true;
        }

        bool CreateDome(UWorld& World)
        {
            NativeDirectory = FPaths::ConvertRelativePathToFull(FPaths::EngineDir() / TEXT("../Templates/TemplateResources/Standard/SimBlank/Content/Materials/"));
            FPackageName::RegisterMountPoint(NativeSkyMount, NativeDirectory);
            auto* Parent = LoadObject<UMaterial>(nullptr, *(NativeSkyMount + TEXT("M_SkyDome.M_SkyDome")));
            auto* Stars = LoadObject<UTexture>(nullptr, *(NativeSkyMount + TEXT("T_Stars.T_Stars")));
            auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/EngineSky/SM_SkySphere.SM_SkySphere"));
            if (!Test.TestTrue(TEXT("Installed native Simulation sky, stars and sphere exist"), Parent && Stars && Mesh && Parent->bIsSky)) return false;
            SkyMaterial.Reset(DuplicateObject<UMaterial>(Parent, GetTransientPackage()));
            auto* Material = SkyMaterial.Get();
            for (const auto& Expression : Material->GetExpressionCollection().Expressions)
                if (auto* Parameter = Cast<UMaterialExpressionTextureSampleParameter2D>(Expression);
                    Parameter && Parameter->ParameterName == TEXT("StarFieldTexture")) Parameter->Texture = Stars;
            // The template supplies only disk zero; retain the existing second atmosphere light.
            auto* Disk = NewObject<UMaterialExpressionSkyAtmosphereLightDiskLuminance>(Material);
            Disk->LightIndex = 1;
            auto* Add = NewObject<UMaterialExpressionAdd>(Material);
            Add->A = Material->GetEditorOnlyData()->EmissiveColor;
            Add->B.Connect(0, Disk);
            Material->GetExpressionCollection().AddExpression(Disk);
            Material->GetExpressionCollection().AddExpression(Add);
            Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Add);
            Material->PostEditChange();
            SkyInstance.Reset(UMaterialInstanceDynamic::Create(Material, GetTransientPackage()));
            SkyInstance->SetTextureParameterValue(TEXT("StarFieldTexture"), Stars);
            SkyInstance->SetScalarParameterValue(TEXT("StarsIntensity"), 0.25f);
            FActorSpawnParameters Spawn;
            Spawn.ObjectFlags |= RF_Transient;
            Dome = World.SpawnActor<AStaticMeshActor>(Spawn);
            auto* Component = Dome->GetStaticMeshComponent();
            Component->SetMobility(EComponentMobility::Movable);
            Component->SetStaticMesh(Mesh);
            Component->SetMaterial(0, SkyInstance.Get());
            Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Component->SetGenerateOverlapEvents(false);
            Component->SetCastShadow(false);
            Component->SetAffectDynamicIndirectLighting(false);
            Component->SetCanEverAffectNavigation(false);
            Dome->SetActorLocation(World.GetFirstPlayerController()->GetPawn()->GetActorLocation());
            Dome->SetActorScale3D(FVector(100000));
            Component->SetVisibility(false);
            return true;
        }

        void BeginPhase()
        {
            const bool Candidate = Phase >= 12 ? Phase == 13 : (Phase % 4) >= 2;
            Dome->GetStaticMeshComponent()->SetVisibility(Candidate);
            const FDateTime Utc = Phase < 4 ? Noon : Phase < 8 ? Twilight : Midnight;
            Test.TestTrue(TEXT("Existing admitted clock drives sky"), Time->SeekUtc(Utc));
            auto* Player = Time->GetWorld()->GetFirstPlayerController();
            FRotator Rotation = Phase % 2 == 0 ? FRotator(55, Manhattan ? 25 : 45, 0) : FRotator(-5, Manhattan ? 25 : 45, 0);
            if (Phase >= 12) Rotation = (-Light->Bindings.NightFill->GetForwardVector()).Rotation();
            Player->SetControlRotation(Rotation);
            PhaseStarted = FPlatformTime::Seconds();
            Frames->Phase = Phase;
        }

    public:
        FCelestialProof(FAutomationTestBase& InTest, FString InRoot, bool InManhattan)
            : Test(InTest), Root(MoveTemp(InRoot)), Manhattan(InManhattan) {}
        virtual bool Update() override
        {
            if (FPlatformTime::Seconds() - Started > 660) { Test.AddError(TEXT("Celestial comparison timed out")); return Finish(); }
            UWorld* World = GEditor->PlayWorld;
            auto* Viewport = GEngine->GameViewport ? GEngine->GameViewport->GetGameViewport() : nullptr;
            if (!World || !Viewport) return false;
            if (Phase < 0)
            {
                auto* Provider = World->GetSubsystem<UProjectTimeSubsystem>();
                auto* Player = World->GetFirstPlayerController();
                auto* Hero = Player ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
                if (!Provider || !Provider->CanControlTime() || !Hero) return false;
                Time = Provider;
                AGeoReferencingSystem* Geo = nullptr;
                for (TActorIterator<AGeoReferencingSystem> It(World); It; ++It)
                    if (auto* Controller = It->FindComponentByClass<UProjectLightComponent>()) { Geo = *It; Light = Controller; }
                if (!Test.TestTrue(TEXT("Existing World daylight composition active"), Geo && Light.IsValid() && Light->GetApplyCount() > 0)) return Finish();
                if (Manhattan)
                {
                    Hero->SetActorLocation(FVector(0, 4000, 1506.520));
                    Hero->GetCharacterMovement()->StopMovementImmediately();
                    Hero->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
                }
                const int32 Offset = Manhattan ? -4 : 3;
                Noon = FDateTime(2026, 3, 21, 12) - FTimespan::FromHours(Offset);
                Midnight = FDateTime(2026, 3, 21) - FTimespan::FromHours(Offset);
                FGeographicCoordinates Coordinates;
                FVector East, North, Up;
                Geo->EngineToGeographic(FVector::ZeroVector, Coordinates);
                Geo->GetENUVectorsAtEngineLocation(FVector::ZeroVector, East, North, Up);
                for (int32 Minute = 0; Minute < 720; ++Minute)
                {
                    FVector Direction; double Elevation;
                    const FDateTime Utc = Noon + FTimespan::FromMinutes(Minute);
                    if (ProjectLight::SunDirection(Utc, Coordinates.Latitude, Coordinates.Longitude, East, North, Up, Direction, Elevation) && Elevation <= -3 && Elevation > -4) { Twilight = Utc; break; }
                }
                if (!Test.TestTrue(TEXT("Solar-relative twilight exists"), Twilight.GetTicks() > 0) || !CreateDome(*World)) return Finish();
                Quality = Scalability::GetQualityLevels();
                Scalability::FQualityLevels High; High.SetFromSingleQualityLevel(2); Scalability::SetQualityLevels(High);
                Viewport->SetFixedViewportSize(2560, 1440);
                Frames = MakeShared<FCelestialFrames>(); GEngine->AddPerformanceDataConsumer(Frames);
                Phase = 0; BeginPhase(); return false;
            }
            if (Pending)
            {
                if (FScreenshotRequest::IsScreenshotRequested()) return false;
                Pending = false;
                if (!Test.TestTrue(TEXT("Original image exists"), FPaths::FileExists(Root / FString::Printf(TEXT("phase-%02d.png"), Phase)))) return Finish();
                if (++Phase == 14) return Finish();
                BeginPhase(); return false;
            }
            // Changing camera/dome at the same UTC needs a short capture settle, not a new time seek wait.
            const double Wait = Phase < 12 && Phase % 4 == 0 ? 75.0 : 8.0;
            if (FPlatformTime::Seconds() - PhaseStarted < Wait || GShaderCompilingManager->IsCompiling() ||
                FAssetCompilingManager::Get().GetNumRemainingAssets() > 0 || IStreamingManager::Get().GetNumWantingResources() > 0) return false;
            const auto* Resource = SkyMaterial->GetMaterialResource(GMaxRHIShaderPlatform, EMaterialQualityLevel::High);
            if (!Test.TestTrue(TEXT("Native candidate compiles without fallback"), Resource && Resource->GetCompileErrors().IsEmpty())) return Finish();
            FProjectTimeSnapshot Snapshot; FVector Camera; FRotator Rotation;
            if (!Test.TestTrue(TEXT("Clock remains paused at selected time"), Time->TryReadTime(Snapshot) && Snapshot.Rate == 0)) return Finish();
            World->GetFirstPlayerController()->GetPlayerViewPoint(Camera, Rotation);
            Metadata += FString::Printf(TEXT("%d,%s,\"%s\",%d,%s,%s,%.6f,%.6f,%.3f\n"), Phase,
                *Snapshot.Utc.ToIso8601(), *Time->GetLocalTimeText().ToString().Replace(TEXT("\""), TEXT("\"\"")), Phase >= 12 ? Phase == 13 : (Phase % 4) >= 2,
                *Camera.ToString(), *Rotation.ToString(), Light->Bindings.Sun->Intensity, Light->Bindings.NightFill->Intensity, Light->Settings.NightMinEv100);
            FScreenshotRequest::RequestScreenshot(Root / FString::Printf(TEXT("phase-%02d.png"), Phase), false, false);
            Pending = true; return false;
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectWorldCelestialAppearanceTest,
    "Project.World.Diagnostics.Presentation.CelestialAppearance", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FProjectWorldCelestialAppearanceTest::RunTest(const FString&)
{
    FString Root, Experience;
    if (!FParse::Value(FCommandLine::Get(), TEXT("ProjectTimeProofRoot="), Root) ||
        !FParse::Value(FCommandLine::Get(), TEXT("ProjectMenuPlayAutoExperience="), Experience) ||
        (Experience != TEXT("ManhattanShowcase") && Experience != TEXT("KazanTerritory")) || GEditor->PlayWorld ||
        !FPaths::ConvertRelativePathToFull(Root).StartsWith(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("tmp/"))))
    { AddError(TEXT("Requires an explicit city demo and scratch proof root")); return false; }
    IFileManager::Get().MakeDirectory(*Root, true);
    const FString Menu = GetDefault<UGameMapsSettings>()->GetGameDefaultMap();
    FAutomationEditorCommonUtils::LoadMap(Menu);
    auto* Settings = NewObject<ULevelEditorPlaySettings>();
    Settings->SetPlayNetMode(PIE_Standalone); Settings->SetPlayNumberOfClients(1); Settings->SetRunUnderOneProcess(true);
    Settings->bLaunchSeparateServer = false;
    FRequestPlaySessionParams Request;
    Request.EditorPlaySettings = Settings; Request.GlobalMapOverride = Menu; Request.bAllowOnlineSubsystem = false;
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FStartCelestialPIE>(Request));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FCelestialProof>(*this, Root, Experience == TEXT("ManhattanShowcase")));
    return true;
}
REGISTER_SIMPLE_AUTOMATION_TEST_TAGS(FProjectWorldCelestialAppearanceTest,
    "Project.World.Diagnostics.Presentation.CelestialAppearance", "[Slow][Integration][World][Diagnostic]")
#endif
