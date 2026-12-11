#include "ProjectAmbientPassageActor.h"
#include "ProjectAmbientPassageAsset.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameMapsSettings.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "NiagaraSimCache.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemInstanceController.h"
#include "ProjectTimeSubsystem.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Slate/SceneViewport.h"
#include "Tests/AutomationEditorCommon.h"
#include "Tests/ProjectEditorPlaySession.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

namespace
{

	class FCheckBirdPassages final : public IAutomationLatentCommand
	{
		struct FObserved
		{
			TWeakObjectPtr<UNiagaraComponent> Component;
			FVector Anchor;
			FVector FirstCenter;
			FVector Velocity;
			int32 Launches = 0;
			int32 Samples = 0;
			bool bTailCaptured = false;
			bool bDrivingLaunch = false;
		};

		FAutomationTestBase& Test;
		const FString City;
		const FString CaptureRoot;
		const double Began = FPlatformTime::Seconds();
		TWeakObjectPtr<AProjectAmbientPassageActor> Host;
		FObserved Lanes[2];
		FVector PlayerAnchor;
		float Lifetime = 0;
		int32 Counts[2]{};
		float CadenceMax[2]{};
		float LastLaunchAt[2]{};
		bool bSavedOverlap = false;
		bool bDriving = false;
		FString FixtureDirectory;
		TWeakObjectPtr<UProjectAmbientPassageAsset> Fixture;

		bool Finish()
		{
			if (GEditor->PlayWorld)
				GEditor->EndPlayMap();
			if (!FixtureDirectory.IsEmpty())
				FPackageName::UnRegisterMountPoint(TEXT("/ProjectVFX/Generated/Ambient/"), FixtureDirectory);
			return true;
		}

		bool StartFixture(UWorld& World, ACharacter& Hero, FString Path)
		{
			Path = FPaths::ConvertRelativePathToFull(Path);
			if (!FPaths::CollapseRelativeDirectories(Path)
				|| !Path.StartsWith(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("tmp/vfx/")))
				|| FPaths::GetBaseFilename(Path) != TEXT("DA_PassageFixture"))
				return false;
			FixtureDirectory = FPaths::GetPath(Path) / TEXT("");
			FPackageName::RegisterMountPoint(TEXT("/ProjectVFX/Generated/Ambient/"), FixtureDirectory);
			Fixture = LoadObject<UProjectAmbientPassageAsset>(nullptr,
				TEXT("/ProjectVFX/Generated/Ambient/DA_PassageFixture.DA_PassageFixture"));
			if (!Fixture.IsValid() || !Fixture->Effect || Fixture->Bands.Num() != 1 || Fixture->Bands[0].Count != 4)
				return false;
			Hero.GetCharacterMovement()->StopMovementImmediately();
			const FTransform Transform;
			auto* Actor = World.SpawnActorDeferred<AProjectAmbientPassageActor>(
				AProjectAmbientPassageActor::StaticClass(), Transform);
			if (!Actor)
				return false;
			Actor->Passage = Fixture.Get();
			Actor->FinishSpawning(Transform);
			return true;
		}

		bool Capture(FSceneViewport& Viewport, const FString& Label)
		{
			if (CaptureRoot.IsEmpty())
				return true;
			TArray<FColor> Pixels;
			if (!Test.TestTrue(TEXT("Read the actual 1440p player frame"),
				GetViewportScreenShot(&Viewport, Pixels) && Pixels.Num() == 2560 * 1440))
				return false;
			for (auto& Pixel : Pixels)
				Pixel.A = 255;
			return Test.TestTrue(TEXT("Save the player frame"),
				FImageUtils::SaveImageByExtension(*(CaptureRoot / (City + TEXT("-") + Label + TEXT(".png"))),
					FImageView(Pixels.GetData(), 2560, 1440)));
		}

		bool Sample(UNiagaraComponent& Component, APlayerController& Player, const FObserved& Lane,
			int32 Index, float Age, bool bTail)
		{
			UNiagaraSimCache* Cache = NewObject<UNiagaraSimCache>();
			if (!Test.TestTrue(TEXT("Read the live Niagara simulation"),
				Cache->BeginWrite({}, &Component) && Cache->WriteFrame(&Component) && Cache->EndWrite()))
				return false;
			const FName Emitter = Cache->GetEmitterName(0);
			TArray<FVector> Positions;
			TArray<float> NormalizedAges;
			Cache->ReadPositionAttribute(Positions, TEXT("Position"), Emitter);
			Cache->ReadFloatAttribute(NormalizedAges, TEXT("NormalizedAge"), Emitter);
			if (!Test.TestEqual(TEXT("Live bird count matches its recipe"), Positions.Num(), Counts[Index])
				|| !Test.TestEqual(TEXT("The material has a live normalized age per bird"), NormalizedAges.Num(), Positions.Num()))
				return false;
			int32 Visible = 0;
			TArray<FIntPoint> Projected;
			for (int32 Bird = 0; Bird < Positions.Num(); ++Bird)
			{
				const float NormalizedAge = NormalizedAges[Bird];
				if (!Test.TestTrue(TEXT("Bird age reaches the expected part of the fade curve"),
					FMath::Abs(NormalizedAge - Age / Lifetime) < 0.06f))
					return false;
				if (!Test.TestTrue(TEXT("Birds moved from their fixed anchor along the flight path"),
					FVector::Distance(Positions[Bird], Lane.Anchor + Lane.Velocity * Age) < (Index == 0 ? 2400 : 4200)))
					return false;
				FVector2D Screen = FVector2D::ZeroVector;
				if (Player.ProjectWorldLocationToScreen(Positions[Bird], Screen)
					&& Screen.X >= 0 && Screen.X < 2560 && Screen.Y >= 0 && Screen.Y < 1440)
				{
					++Visible;
					Projected.Emplace(FMath::RoundToInt(Screen.X), FMath::RoundToInt(Screen.Y));
				}
			}
			Test.AddInfo(FString::Printf(TEXT("%s pass %d: %.2fs, %d live birds, %d projected in frame, %s"),
				Index == 0 ? TEXT("Near") : TEXT("Distant"), Lane.Launches, Age, Positions.Num(), Visible,
				bTail ? TEXT("fade-out") : TEXT("crossing")));
			if (bTail || !Test.TestTrue(TEXT("The crossing projects into the player view"), Visible >= 1))
				return bTail;
			if (CaptureRoot.IsEmpty() || Lane.Launches != 1)
				return true;
			auto* Viewport = Player.GetLocalPlayer()->ViewportClient->GetGameViewport();
			auto ReadSilhouettes = [&](bool bVisible, TArray<FColor>& Pixels)
			{
				Component.SetVisibility(bVisible);
				Component.GetWorld()->SendAllEndOfFrameUpdates();
				Viewport->Draw(false);
				return GetViewportScreenShot(Viewport, Pixels) && Pixels.Num() == 2560 * 1440;
			};
			TArray<FColor> Hidden, HiddenAgain, Restored;
			const bool bFirst = ReadSilhouettes(false, Hidden);
			const bool bSecond = ReadSilhouettes(false, HiddenAgain);
			const bool bRestored = ReadSilhouettes(true, Restored);
			if (!Test.TestTrue(TEXT("Read both hidden controls and restored flock"), bFirst && bSecond && bRestored))
				return false;
			int32 DarkPixels = 0;
			for (const FIntPoint& Point : Projected)
			{
				for (int32 Y = FMath::Max(0, Point.Y - 24); Y <= FMath::Min(1439, Point.Y + 24); ++Y)
					for (int32 X = FMath::Max(0, Point.X - 24); X <= FMath::Min(2559, Point.X + 24); ++X)
					{
						const int32 P = Y * 2560 + X;
						if (FMath::Abs(int32(Hidden[P].G) - HiddenAgain[P].G) < 6
							&& int32(HiddenAgain[P].G) - Restored[P].G > 24)
							++DarkPixels;
					}
			}
			Test.AddInfo(FString::Printf(TEXT("Band %d: %d dark silhouette pixels at projected birds"), Index, DarkPixels));
			return Test.TestTrue(TEXT("Restoring the flock renders a silhouette against the hidden controls"), DarkPixels >= 2);
		}

	public:
		FCheckBirdPassages(FAutomationTestBase& InTest, FString InCity, FString InCaptureRoot)
			: Test(InTest), City(MoveTemp(InCity)), CaptureRoot(MoveTemp(InCaptureRoot))
		{
		}

		bool Update() override
		{
			if (FPlatformTime::Seconds() - Began > 175)
			{
				Test.AddError(TEXT("Timed out waiting for two layered passages and their fade witness"));
				return Finish();
			}
			UWorld* World = GEditor->PlayWorld;
			if (!World || !World->GetName().Contains(City))
				return false;

			auto* Player = World->GetFirstPlayerController();
			auto* Hero = Player ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
			auto* Viewport = Player && Player->GetLocalPlayer() ? Player->GetLocalPlayer()->ViewportClient->GetGameViewport() : nullptr;
			if (!Hero || !Viewport)
				return false;

			if (!Host.IsValid())
			{
				auto* Clock = World->GetSubsystem<UProjectTimeSubsystem>();
				if (!Clock || !Clock->CanControlTime() || !World->GetSubsystem<UWorldPartitionSubsystem>()->IsStreamingCompleted())
					return false;
				TArray<AProjectAmbientPassageActor*> Hosts;
				for (TActorIterator<AProjectAmbientPassageActor> It(World); It; ++It)
					Hosts.Add(*It);
				if (Hosts.IsEmpty())
					return false;
				if (!Test.TestEqual(TEXT("One saved host from Actor Placement"), Hosts.Num(), 1))
					return Finish();
				const auto* Effect = Hosts[0]->Passage ? Hosts[0]->Passage->Effect.Get() : nullptr;
				if (!Test.TestTrue(TEXT("Saved shared effect has its one native emitter"), Effect
					&& Effect->GetOutermost()->GetName() == TEXT("/ProjectVFX/Generated/Ambient/DA_VisualBirds")
					&& Effect->GetNumEmitters() == 1 && Effect->GetEmitterHandle(0).GetEmitterData()))
					return Finish();
				if (!Effect->IsReadyToRun())
					return false;
				const auto& Bands = Hosts[0]->Passage->Bands;
				if (!Test.TestEqual(TEXT("The city asset has both passage bands"), Bands.Num(), 2))
					return Finish();
				Lifetime = Hosts[0]->Passage->Lifetime;
				for (int32 Index = 0; Index < 2; ++Index)
				{
					Counts[Index] = Bands[Index].Count;
					CadenceMax[Index] = Bands[Index].Interval.Y;
				}
				if (!Test.TestTrue(TEXT("The saved recipe contains a sparse near flock and a larger distant flock"),
					Lifetime >= 10 && Counts[0] >= 2 && Counts[0] <= 3 && Counts[1] >= 5 && Counts[1] <= 8))
					return Finish();
				Host = Hosts[0];

				if (!Test.TestTrue(TEXT("Freeze geographic daylight for the player screenshot"),
					Clock->SetRate(0) && Clock->SeekUtc(FDateTime(2026, 3, 21, City == TEXT("Kazan") ? 9 : 16))))
					return Finish();
				Viewport->SetFixedViewportSize(2560, 1440);
				PlayerAnchor = FVector(Hero->GetActorLocation().X, Hero->GetActorLocation().Y, 42000);
				Hero->GetCharacterMovement()->StopMovementImmediately();
				Hero->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
				Hero->SetActorLocation(PlayerAnchor, false, nullptr, ETeleportType::TeleportPhysics);
				Player->SetControlRotation(FRotator(8, 25, 0));
				for (TObjectIterator<UNiagaraComponent> It; It; ++It)
					if (!It->IsTemplate() && It->GetWorld() == World && It->GetAsset() == Host->Passage->Effect)
						It->DestroyComponent();
				return false;
			}

			UNiagaraComponent* Active[2]{};
			float Ages[2]{};
			for (TObjectIterator<UNiagaraComponent> It; It; ++It)
			{
				if (Fixture.IsValid() && !It->IsTemplate() && It->GetWorld() == World
					&& It->GetAsset() == Fixture->Effect && It->IsActive())
				{
					auto* Cache = NewObject<UNiagaraSimCache>();
					if (!Cache->BeginWrite({}, *It) || !Cache->WriteFrame(*It) || !Cache->EndWrite())
						continue;
					TArray<FVector> Positions;
					Cache->ReadPositionAttribute(Positions, TEXT("Position"), Cache->GetEmitterName(0));
					if (Positions.IsEmpty())
						continue;
					Test.TestEqual(TEXT("Second recipe runs its distinct configured particle count"), Positions.Num(), 4);
					return Finish();
				}
				if (Fixture.IsValid())
					continue;
				if (It->IsTemplate() || It->GetWorld() != World || It->GetAsset() != Host->Passage->Effect || !It->IsActive())
					continue;
				const auto& Parameters = It->GetOverrideParameters();
				const int32 Count = Parameters.GetParameterValue<int32>(
					FNiagaraVariable(FNiagaraTypeDefinition::GetIntDef(), TEXT("User.PassageCount")));
				const int32 Index = Count == Counts[0] ? 0 : 1;
				if (!Test.TestTrue(TEXT("At most one active component per configured distance band"),
					Count == Counts[Index] && !Active[Index]))
					return Finish();
				const auto Controller = It->GetSystemInstanceController();
				if (!Controller || !Controller->IsValid())
					continue;
				Active[Index] = *It;
				Ages[Index] = Controller->GetAge();
				FObserved& Lane = Lanes[Index];
				if (Lane.Component.Get() != *It)
				{
					Lane.Component = *It;
					Lane.Anchor = It->GetComponentLocation();
					Lane.Velocity = FVector(Parameters.GetParameterValue<FVector3f>(
						FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.PassageVelocity"))));
					const FVector Center = Lane.Anchor + Lane.Velocity * Lifetime * 0.5;
					const float Now = World->GetTimeSeconds();
					const float Interval = Lane.Launches > 0 ? Now - LastLaunchAt[Index] : 0.0f;
					Lane.bDrivingLaunch = bDriving && Index == 1 && Hero->GetVelocity().Size2D() > 6500;
					LastLaunchAt[Index] = Now;
					++Lane.Launches;
					Test.AddInfo(FString::Printf(TEXT("%s launch %d (%.2fs since previous)"),
						Index == 0 ? TEXT("Near") : TEXT("Distant"), Lane.Launches, Interval));
					if (Lane.Launches == 1)
						Lane.FirstCenter = Center;
					if (Lane.Launches == 2 && !Test.TestTrue(TEXT("The distance band repeats without a long gap"),
						Interval > 8 && Interval < CadenceMax[Index] + 4))
						return Finish();
					if (Lane.bDrivingLaunch && !Test.TestTrue(TEXT("A new route follows the moved camera"),
						FVector::Dist2D(Center, Lane.FirstCenter) > 9000))
						return Finish();
				}
				if (!Test.TestTrue(TEXT("The active flock keeps its world anchor"), Lane.Anchor.Equals(It->GetComponentLocation(), 1)))
					return Finish();
				if (Lane.bDrivingLaunch && Ages[Index] > 1.0f)
				{
					if (!Sample(**It, *Player, Lane, Index, Ages[Index], false) || !Capture(*Viewport, TEXT("travelling")))
						return Finish();
					Test.AddInfo(FString::Printf(TEXT("Visible distant birds at %.1f m/s of player flight"), Hero->GetVelocity().Size2D() * 0.01));
					FString FixturePath;
					if (FParse::Value(FCommandLine::Get(), TEXT("ProjectVFXPassageFixture="), FixturePath)
						&& Test.TestTrue(TEXT("Mount and spawn the separately generated one-band fixture"), StartFixture(*World, *Hero, FixturePath)))
						return false;
					return Finish();
				}
				if (!bDriving && Lane.Samples < Lane.Launches && Ages[Index] > 4.25f)
				{
					Lane.Samples = Lane.Launches;
					if (!Sample(**It, *Player, Lane, Index, Ages[Index], false))
						return Finish();
				}
				if (Lane.Launches == 1 && !Lane.bTailCaptured && Ages[Index] > Lifetime * 0.93f && Ages[Index] < Lifetime)
				{
					Lane.bTailCaptured = true;
					if (!Sample(**It, *Player, Lane, Index, Ages[Index], true)
						|| !Capture(*Viewport, Index == 0 ? TEXT("near-fade") : TEXT("distant-fade")))
						return Finish();
				}
			}

			if (!bSavedOverlap && Active[0] && Active[1] && Ages[0] > 2.0f && Ages[0] < 8.0f
				&& Ages[1] > 2.0f && Ages[1] < 10.5f)
			{
				bSavedOverlap = true;
				if (!Capture(*Viewport, TEXT("layered")))
					return Finish();
			}
			if (!bDriving && bSavedOverlap && Lanes[0].bTailCaptured && Lanes[1].bTailCaptured
				&& Lanes[0].Samples >= 2 && Lanes[1].Samples >= 2)
			{
				Test.AddInfo(FString::Printf(TEXT("%s verified repeat near and distant flights and sampled both fades"), *City));
				bDriving = true;
				Hero->SetActorLocation(PlayerAnchor + FVector(0, 24000, 0), false, nullptr, ETeleportType::TeleportPhysics);
				Hero->GetCharacterMovement()->Velocity = FRotator(0, 25, 0).Vector() * 11000;
			}
			if (bDriving && !Fixture.IsValid())
				Hero->AddMovementInput(FRotator(0, 25, 0).Vector(), 1.0);
			return false;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectWorldBirdPassageTest,
	"Project.VFX.Integration.BirdPassageLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FProjectWorldBirdPassageTest::RunTest(const FString&)
{
	FString Experience;
	if (!FParse::Value(FCommandLine::Get(), TEXT("ProjectMenuPlayAutoExperience="), Experience)
		|| !(Experience == TEXT("KazanTerritory") || Experience == TEXT("ManhattanShowcase")) || GEditor->PlayWorld)
	{
		AddError(TEXT("The lifecycle test requires an idle Editor and a city demo experience"));
		return false;
	}
	const FString Menu = GetDefault<UGameMapsSettings>()->GetGameDefaultMap();
	FString CaptureRoot;
	if (FParse::Value(FCommandLine::Get(), TEXT("ProjectWorldBirdReview="), CaptureRoot))
	{
		CaptureRoot = FPaths::ConvertRelativePathToFull(CaptureRoot);
		FPaths::CollapseRelativeDirectories(CaptureRoot);
		if (!CaptureRoot.StartsWith(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("tmp/"))))
		{
			AddError(TEXT("Bird screenshots require a project scratch directory"));
			return false;
		}
		IFileManager::Get().MakeDirectory(*CaptureRoot, true);
	}
	FAutomationEditorCommonUtils::LoadMap(Menu);
	auto* Settings = NewObject<ULevelEditorPlaySettings>();
	Settings->SetPlayNetMode(PIE_Standalone);
	Settings->SetPlayNumberOfClients(1);
	Settings->SetRunUnderOneProcess(true);
	Settings->bLaunchSeparateServer = false;
	FRequestPlaySessionParams Params;
	Params.EditorPlaySettings = Settings;
	Params.GlobalMapOverride = Menu;
	Params.bAllowOnlineSubsystem = false;
	FAutomationTestFramework::Get().EnqueueLatentCommand(ProjectEditorAutomation::StartPIE(Params));
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FCheckBirdPassages>(
		*this, Experience == TEXT("KazanTerritory") ? TEXT("Kazan") : TEXT("Manhattan"), CaptureRoot));
	return true;
}

#endif
