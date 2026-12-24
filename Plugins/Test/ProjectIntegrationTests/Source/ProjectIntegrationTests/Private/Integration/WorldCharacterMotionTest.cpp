// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "ClipMatrix/ClipMatrixPose.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LocalFirstPersonCapability.h"
#include "VisualBodyContactCapability.h"
#include "Misc/AutomationTest.h"
#include "MotionMatchingCapability.h"
#include "ProjectServiceLocator.h"
#include "Services/IObjectSpawnService.h"
#include "Tests/AutomationCommon.h"

namespace
{
class FCheckWorldCharacter final : public IAutomationLatentCommand
{
	FAutomationTestBase* Test;
	TWeakObjectPtr<AActor> Actor;
	bool bSpawned = false;
	double Start = FPlatformTime::Seconds();
	uint32 DriverRevision = 0, WorldRevision = 0;
	double FirstTime = -1.;
	FString FirstClip;
	enum class EStage { Idle, Move, Brake };
	EStage Stage = EStage::Idle;
	int32 MovingSamples = 0, RestSamples = 0;
	FVector Origin;

public:
	explicit FCheckWorldCharacter(FAutomationTestBase* InTest) : Test(InTest) {}

	bool Update() override
	{
		if (FPlatformTime::Seconds() - Start > 30.)
		{
			Test->AddError(FString::Printf(TEXT("GrandPa stage=%d sequence=%s time=%.3f speed=%.1f moving=%d rest=%d"),
				int32(Stage), *FirstClip, FirstTime, Actor.IsValid() ? Actor->GetVelocity().Size2D() : -1., MovingSamples, RestSamples));
			if (Actor.IsValid()) Actor->Destroy();
			return true;
		}
		if (!bSpawned)
		{
			auto* World = AutomationCommon::GetAnyGameWorld();
			auto* PC = World ? World->GetFirstPlayerController() : nullptr;
			if (!PC || !PC->GetPawn()) return false;
			const auto Service = FProjectServiceLocator::Resolve<IObjectSpawnService>();
			if (!Test->TestTrue(TEXT("Character spawn service"), Service.IsValid())) return true;
			FVector Eye;
			FRotator View;
			PC->GetPlayerViewPoint(Eye, View);
			const FVector Position = PC->GetPawn()->GetActorLocation() + View.Vector().GetSafeNormal2D() * 400.;
			FText Error;
			bSpawned = true;
			Actor = Service->SpawnFromDefinition(World, FPrimaryAssetId(FPrimaryAssetType(TEXT("ObjectDefinition")), FName(TEXT("GrandPa"))),
				FTransform(FRotator(0., View.Yaw + 90., 0.), Position), &Error);
			if (!Actor.IsValid()) Test->AddError(FString::Printf(TEXT("GrandPa spawn failed: %s"), *Error.ToString()));
			return !Actor.IsValid();
		}
		if (!Test->TestTrue(TEXT("GrandPa still present"), Actor.IsValid())) return true;
		auto* Character = CastChecked<ACharacter>(Actor.Get());
		if (Stage == EStage::Move) Character->AddMovementInput(Character->GetActorForwardVector(), 1.f, true);
		auto* Driver = Actor->FindComponentByTag<USkeletalMeshComponent>(TEXT("AssemblyRole=DriverBody"));
		auto* Body = Actor->FindComponentByTag<USkeletalMeshComponent>(TEXT("AssemblyRole=WorldBody"));
		if (!Driver || !Body || !Body->GetAnimInstance() ||
			!Driver->GetAnimInstance() || !Character->FindComponentByClass<UMotionMatchingCapability>()) return false;
		FJsonObject Row;
		ClipMatrixHelpers::RecordMotionSelection(Row, Driver, Body);
		FString Sequence;
		double Time, Head, Pelvis;
		if (!Row.TryGetStringField(TEXT("playingSequence"), Sequence) || !Row.TryGetNumberField(TEXT("playingTime"), Time)
			|| !Row.TryGetNumberField(TEXT("world_head_z"), Head) || !Row.TryGetNumberField(TEXT("world_pelvis_z"), Pelvis)
			|| !Row.HasField(TEXT("gait")) || !Row.HasField(TEXT("motionAsset")) || !(Head > Pelvis)) return false;
		if (FirstTime < 0.)
		{
			DriverRevision = Driver->GetBoneTransformRevisionNumber();
			WorldRevision = Body->GetBoneTransformRevisionNumber();
			FirstTime = Time;
			FirstClip = Sequence;
			return false;
		}
		if (DriverRevision == Driver->GetBoneTransformRevisionNumber() || WorldRevision == Body->GetBoneTransformRevisionNumber()
			|| (Sequence == FirstClip && Time == FirstTime)) return false;
		auto* Move = Character->GetCharacterMovement();
		const FString Bank = Row.GetStringField(TEXT("motionDatabase"));
		DriverRevision = Driver->GetBoneTransformRevisionNumber();
		WorldRevision = Body->GetBoneTransformRevisionNumber();
		FirstTime = Time;
		FirstClip = Sequence;
		if (Stage == EStage::Idle)
		{
			if (!Bank.Contains(TEXT("Idles"))) return false;
			Move->bRunPhysicsWithNoController = true;
			Move->SetMovementMode(MOVE_Walking);
			Origin = Character->GetActorLocation();
			Stage = EStage::Move;
		}
		if (Stage == EStage::Move)
		{
			if (Move->IsMovingOnGround() && Move->Velocity.Size2D() > 0. && Bank.EndsWith(TEXT("_Run_Loops"))
				&& Sequence.Contains(TEXT("_Run_Loop_")) && Row.GetStringField(TEXT("motionAsset")).Contains(TEXT("_Run_Loop_"))) ++MovingSamples;
			else MovingSamples = 0;
			if (MovingSamples < 3 || FVector::Dist2D(Origin, Character->GetActorLocation()) < Character->GetSimpleCollisionRadius() * 4.)
			{
				return false;
			}
			Test->AddInfo(FString::Printf(TEXT("GrandPa moving %s %s speed=%.1f samples=%d"), *Bank, *Sequence,
				Move->Velocity.Size2D(), MovingSamples));
			Stage = EStage::Brake;
			return false;
		}
		if (!Move->IsMovingOnGround() || !Move->Velocity.IsNearlyZero() ||
			(!Bank.Contains(TEXT("Stops")) && !Bank.Contains(TEXT("Idles"))))
		{
			RestSamples = 0;
			return false;
		}
		if (++RestSamples < 3) return false;
		Test->TestNull(TEXT("GrandPa has not opted into body contact"), Actor->FindComponentByClass<UVisualBodyContactCapability>());
		Test->TestNull(TEXT("GrandPa has no owner correction"), Actor->FindComponentByClass<ULocalFirstPersonCapability>());
		Test->TestNull(TEXT("GrandPa has no LocalBody"), Actor->FindComponentByTag<USkeletalMeshComponent>(TEXT("AssemblyRole=LocalBody")));
		Test->TestTrue(TEXT("Private GrandPa retarget graph"), Body->GetAnimInstance()->GetClass()->GetName() == TEXT("ABP_WorldBodyRetarget_GrandPa_C"));
		Test->AddInfo(FString::Printf(TEXT("GrandPa stopped %s %s head %.2f pelvis %.2f"), *Bank, *Sequence, Head, Pelvis));
		Actor->Destroy();
		return true;
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectWorldCharacterMotionTest,
	"ProjectIntegrationTests.Character.Motion.WorldCharacter",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectWorldCharacterMotionTest::RunTest(const FString&)
{
	AutomationOpenMap(TEXT("/Game/Project/Maps/Test/ClipMatrix_CleanMap"));
	ADD_LATENT_AUTOMATION_COMMAND(FCheckWorldCharacter(this));
	return true;
}
