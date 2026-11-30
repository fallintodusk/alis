#include "ProjectAmbientPassageActor.h"
#include "ProjectAmbientPassageAsset.h"

#include "Components/SceneComponent.h"
#include "GameFramework/PlayerController.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"

AProjectAmbientPassageActor::AProjectAmbientPassageActor()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	PrimaryActorTick.bCanEverTick = false;
}

void AProjectAmbientPassageActor::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer || !Passage || !Passage->Effect
		|| Passage->Bands.IsEmpty() || Passage->Bands.Num() > UProjectAmbientPassageAsset::MaxBands)
		return;

	ActiveBands.SetNum(Passage->Bands.Num());
	for (int32 Index = 0; Index < ActiveBands.Num(); ++Index)
		Schedule(Index, Passage->Bands[Index].FirstDelay);
}

void AProjectAmbientPassageActor::EndPlay(const EEndPlayReason::Type Reason)
{
	for (FActiveBand& Active : ActiveBands)
	{
		GetWorldTimerManager().ClearTimer(Active.Timer);
		if (Active.Component.IsValid())
			Active.Component->DestroyComponent();
	}
	Super::EndPlay(Reason);
}

void AProjectAmbientPassageActor::Schedule(int32 Index, float Delay)
{
	GetWorldTimerManager().SetTimer(ActiveBands[Index].Timer,
		FTimerDelegate::CreateUObject(this, &AProjectAmbientPassageActor::Launch, Index), Delay, false);
}

void AProjectAmbientPassageActor::Launch(int32 Index)
{
	const FProjectAmbientPassageBand& Band = Passage->Bands[Index];
	FActiveBand& Active = ActiveBands[Index];
	auto* Player = GetWorld()->GetFirstPlayerController();
	APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	const FVector PlayerVelocity = Pawn ? Pawn->GetVelocity() : FVector::ZeroVector;
	const double PlayerSpeedSquared = PlayerVelocity.SizeSquared();
	const bool bFastFlight = Band.MaxLead > 0 && PlayerSpeedSquared > FMath::Square(6500.0);
	if (!Player || !Player->IsLocalController() || !Pawn
		|| PlayerSpeedSquared > FMath::Square(double(Band.MaxPlayerSpeed))
		|| (Active.Component.IsValid() && Active.Component->IsActive()))
	{
		Schedule(Index, 1.5f);
		return;
	}

	FVector Origin;
	FRotator View;
	Player->GetPlayerViewPoint(Origin, View);
	const double Side = FMath::RandBool() ? 1.0 : -1.0;
	const FVector& Spread = Band.Spread;
	const double HalfSpan = 0.5 * Passage->Lifetime * Band.Speed;
	const double JitterLimit = bFastFlight ? 8.0 : 12.0;
	const double Jitter = FMath::FRandRange(-JitterLimit, JitterLimit);
	const double Bearings[] = {Jitter, Jitter + 22.0 * Side, Jitter - 22.0 * Side};
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ProjectAmbientPassage), false, Pawn);
	const FCollisionShape Corridor = FCollisionShape::MakeSphere(Spread.GetMax() * 0.5 + 100);
	for (int32 Attempt = 0; Attempt < UE_ARRAY_COUNT(Bearings); ++Attempt)
	{
		const FRotator Facing(0, View.Yaw + Bearings[Attempt], 0);
		const double Depth = Band.Distance * FMath::FRandRange(0.9, 1.1);
		const double Pitch = FMath::Clamp(FRotator::NormalizeAxis(View.Pitch) + 8 + Attempt * 7, 12.0, 45.0);
		const double Rise = Depth * FMath::Tan(FMath::DegreesToRadians(Pitch));
		const FVector Forward = Facing.Vector();
		const double Lead = FMath::Clamp(FVector::DotProduct(PlayerVelocity, Forward), 0.0, double(Band.MaxLead));
		const FVector Center = Origin + Forward * (Depth + Lead) + FVector(0, 0, Rise);
		FVector Flight = FRotationMatrix(Facing).GetUnitAxis(EAxis::Y) * Side;
		Flight.Z = FMath::FRandRange(-0.08, 0.08);
		Flight.Normalize();
		const FVector Start = Center - Flight * HalfSpan;
		const FVector End = Center + Flight * HalfSpan;
		if (GetWorld()->LineTraceTestByChannel(Origin, Center, ECC_Visibility, Query)
			|| GetWorld()->SweepTestByChannel(Start, End, FQuat::Identity, ECC_Visibility, Corridor, Query))
			continue;

		auto* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Passage->Effect, Start,
			FRotator::ZeroRotator, FVector::OneVector, true, false, ENCPoolMethod::None, false);
		if (!Component)
			break;
		Component->SetCastShadow(false);
		Component->SetVisibleInRayTracing(false);
		Component->SetVariableVec3(TEXT("User.PassageVelocity"), Flight * Band.Speed);
		Component->SetVariableVec3(TEXT("User.PassageSpread"), Spread);
		Component->SetVariableInt(TEXT("User.PassageCount"), Band.Count);
		Active.Component = Component;
		Component->Activate(true);
		const float IntervalScale = bFastFlight ? 0.65f : 1.0f;
		Schedule(Index, FMath::FRandRange(float(Band.Interval.X), float(Band.Interval.Y)) * IntervalScale);
		return;
	}
	Schedule(Index, FMath::FRandRange(1.5f, 2.5f));
}
