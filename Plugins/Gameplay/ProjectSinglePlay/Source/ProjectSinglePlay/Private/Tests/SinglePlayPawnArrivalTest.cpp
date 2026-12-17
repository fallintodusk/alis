#if WITH_DEV_AUTOMATION_TESTS

#include "SinglePlayerGameMode.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Data/ObjectDefinition.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSinglePlayPawnArrivalTest, "Project.SinglePlay.Spawn.FinalPawnCollision",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSinglePlayPawnArrivalTest::RunTest(const FString&)
{
	UWorld* World = GEngine->GetCurrentPlayWorld();
	auto* Mode = World ? World->GetAuthGameMode<ASinglePlayerGameMode>() : nullptr;
	auto* Player = World ? World->GetFirstPlayerController() : nullptr;
	auto* Hero = Player ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
	if (!TestTrue(TEXT("Standalone SinglePlay with a possessed character"), Mode && Hero && World->WorldType == EWorldType::Game))
		return false;
	auto* Definition = Cast<UObjectDefinition>(UAssetManager::Get().GetPrimaryAssetPath(Mode->GetActiveCharacterDefinitionId()).TryLoad());
	if (!TestNotNull(TEXT("Active character definition"), Definition)) return false;

	const auto* Template = Hero->GetClass()->GetDefaultObject<ACharacter>();
	const double Radius = Template->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const FVector Position = Hero->GetActorLocation() + FVector(0, 0, 10000);
	AActor* Wall = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Wall fixture"), Wall)) return false;
	ON_SCOPE_EXIT { Wall->Destroy(); };
	auto* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->InitBoxExtent(FVector(10, 300, 500));
	Box->SetWorldLocation(Position + FVector(1.5 * Radius + 10, 0, 0));
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();

	auto Spawn = [&](float Scale, const FVector& Location)
	{
		TGuardValue<float> RestoreScale(Definition->ActorScale, Scale);
		return Mode->SpawnDefaultPawnAtTransform(Player, FTransform(Location));
	};
	APawn* Unit = Spawn(1.f, Position);
	if (!TestNotNull(TEXT("Standard size fits beside the wall"), Unit)) return false;
	TestTrue(TEXT("Initial placement needed no adjustment"), Unit->GetActorLocation().Equals(Position, .1));
	Unit->Destroy();

	APawn* Large = Spawn(2.f, Position + FVector(0, 1000, 0));
	if (!TestNotNull(TEXT("Same enlarged definition fits in open air"), Large)) return false;
	ON_SCOPE_EXIT { Large->Destroy(); };
	TestTrue(TEXT("Definition applied the requested scale"), Large->GetActorScale3D().Equals(FVector(2)));
	TestTrue(TEXT("Wall overlaps the completed enlarged movement body at the requested position"),
		World->EncroachingBlockingGeometry(Large, Position, Large->GetActorRotation()));
	const auto CountPawns = [&]()
	{
		int32 Count = 0;
		for (TActorIterator<APawn> It(World); It; ++It) ++Count;
		return Count;
	};
	const int32 Before = CountPawns();
	APawn* Blocked = Spawn(2.f, Position);
	TestNull(TEXT("GameMode refuses the final overlap before possession"), Blocked);
	TestEqual(TEXT("Refusal leaves no live pawn"), CountPawns(), Before);
	if (Blocked) Blocked->Destroy();
	TestTrue(TEXT("Original pawn remains possessed"), Player->GetPawn() == Hero);

	const FVector AirStart = Position + FVector(Radius, 0, 0);
	APawn* Adjusted = Spawn(1.f, AirStart);
	const bool bFlight = Mode->GetTraversalMode() == ESinglePlayTraversalMode::PreviewFlight;
	TestEqual(TEXT("Only preview flight accepts the displaced airborne start"), Adjusted != nullptr, bFlight);
	AddInfo(FString::Printf(TEXT("Arrival traversal=%s unit_radius_cm=%.1f scaled_wall_spawn=%d adjusted_air_spawn=%d"),
		bFlight ? TEXT("PreviewFlight") : TEXT("Default"), Radius, Blocked != nullptr, Adjusted != nullptr));
	if (Adjusted)
	{
		TestFalse(TEXT("Unreal displaced the flight pawn"), Adjusted->GetActorLocation().Equals(AirStart, .1));
		TestFalse(TEXT("Flight pawn clears the wall"), World->EncroachingBlockingGeometry(Adjusted,
			Adjusted->GetActorLocation(), Adjusted->GetActorRotation()));
		Adjusted->Destroy();
	}
	return true;
}

#endif
