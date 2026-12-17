#include "SinglePlayerGameMode.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Misc/ScopeExit.h"
#include "ProjectSinglePlayLog.h"
#include "Spawning/ObjectSpawnUtility.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

APawn* ASinglePlayerGameMode::SpawnDefaultPawnAtTransform_Implementation(
	AController* NewPlayer, const FTransform& SpawnTransform)
{
	// Character definition selection is independent from gameplay mode/difficulty.
	if (!ActiveCharacterDefinitionId.IsValid())
	{
		UE_LOG(LogProjectSinglePlay, Error,
			TEXT("SpawnDefaultPawn: No valid CharacterDefinition; refusing non-definition fallback"));
		return nullptr;
	}

	UE_LOG(LogProjectSinglePlay, Log, TEXT("SpawnDefaultPawn: CharacterDefinition=%s"),
		*ActiveCharacterDefinitionId.ToString());

	// Spawn collision can only qualify a position after its spatial cell has activated.
	UWorld* World = GetWorld();
	if (const auto* Partition = World->GetWorldPartition(); Partition && Partition->IsStreamingEnabled())
	{
		struct FArrivalSource final : IWorldPartitionStreamingSourceProvider
		{
			FVector Location;
			virtual bool GetStreamingSource(FWorldPartitionStreamingSource& Source) const override
			{
				Source.Name = TEXT("ProjectPlayerArrival");
				Source.Location = Location;
				auto& Shape = Source.Shapes.AddDefaulted_GetRef();
				Shape.bUseGridLoadingRange = false;
				Shape.Radius = 100;
				return true;
			}
		} Arrival;
		Arrival.Location = SpawnTransform.GetLocation();
		auto* Streaming = World->GetSubsystem<UWorldPartitionSubsystem>();
		if (!Streaming->IsStreamingCompleted(&Arrival))
		{
			Streaming->RegisterStreamingSourceProvider(&Arrival);
			ON_SCOPE_EXIT { Streaming->UnregisterStreamingSourceProvider(&Arrival); };
			World->BlockTillLevelStreamingCompleted();
			if (!Streaming->IsStreamingCompleted(&Arrival))
			{
				UE_LOG(LogProjectSinglePlay, Warning, TEXT("Pawn arrival cell unavailable at %s"), *Arrival.Location.ToString());
				return nullptr;
			}
		}
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	FText SpawnError;
	AActor* SpawnedActor = ProjectObjectSpawn::SpawnFromDefinition(
		GetWorld(),
		ActiveCharacterDefinitionId,
		SpawnTransform,
		SpawnParams,
		&SpawnError);

	if (APawn* SpawnedPawn = Cast<APawn>(SpawnedActor))
	{
		const FVector Location = SpawnedPawn->GetActorLocation();
		if (World->EncroachingBlockingGeometry(SpawnedPawn, Location, SpawnedPawn->GetActorRotation()))
		{
			UE_LOG(LogProjectSinglePlay, Warning, TEXT("Completed pawn %s overlaps blocking geometry at %s"),
				*ActiveCharacterDefinitionId.ToString(), *Location.ToString());
			SpawnedPawn->Destroy();
			return nullptr;
		}
		if (const auto* Character = Cast<ACharacter>(SpawnedPawn);
			Character && TraversalMode != ESinglePlayTraversalMode::PreviewFlight &&
			!Location.Equals(SpawnTransform.GetLocation(), UE_KINDA_SMALL_NUMBER))
		{
			const auto* Movement = Character->GetCharacterMovement();
			if (Movement && (Movement->DefaultLandMovementMode == MOVE_Walking || Movement->DefaultLandMovementMode == MOVE_NavWalking))
			{
				FFindFloorResult Floor;
				Movement->FindFloor(Location, Floor, false);
				if (!Floor.IsWalkableFloor())
				{
					UE_LOG(LogProjectSinglePlay, Warning, TEXT("Adjusted pawn arrival has no walkable support at %s"),
						*Location.ToString());
					SpawnedPawn->Destroy();
					return nullptr;
				}
			}
		}
		UE_LOG(LogProjectSinglePlay, Log,
			TEXT("SpawnDefaultPawn: Spawned %s from definition"),
			*SpawnedPawn->GetClass()->GetName());
		return SpawnedPawn;
	}

	if (SpawnedActor)
	{
		UE_LOG(LogProjectSinglePlay, Error,
			TEXT("SpawnDefaultPawn: Definition %s spawned non-pawn class %s; destroying the stray actor"),
			*ActiveCharacterDefinitionId.ToString(),
			*SpawnedActor->GetClass()->GetPathName());
		SpawnedActor->Destroy();
		return nullptr;
	}

	UE_LOG(LogProjectSinglePlay, Error,
		TEXT("SpawnDefaultPawn: Cannot place %s at %s: %s"),
		*ActiveCharacterDefinitionId.ToString(), *SpawnTransform.GetLocation().ToString(), *SpawnError.ToString());
	return nullptr;
}

UClass* ASinglePlayerGameMode::GetDefaultPawnClassForController_Implementation(AController* InController)
{
	// AGameModeBase checks this hook for a non-null value before it dispatches
	// SpawnDefaultPawnAtTransform. The returned APawn class is only a dispatch
	// sentinel: this GameMode never asks the engine to instantiate it, and the
	// definition remains the sole source of the concrete pawn class.
	return ActiveCharacterDefinitionId.IsValid() ? APawn::StaticClass() : nullptr;
}
