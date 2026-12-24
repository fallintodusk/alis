// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "MotionMatchingCapability.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimClassInterface.h"
#include "BoneControllers/AnimNode_FootPlacement.h"
#include "BoneControllers/AnimNode_OffsetRootBone.h"
#include "Engine/SkeletalMesh.h"
#include "ProjectSkeletalCapabilitiesModule.h"

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"

#include "Interfaces/IMovementGaitSource.h"
#include "UObject/UnrealType.h"

UMotionMatchingCapability::UMotionMatchingCapability()
{
	PrimaryComponentTick.bCanEverTick = false;
	bAutoActivate = false;
}

FPrimaryAssetId UMotionMatchingCapability::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(
		FPrimaryAssetType(TEXT("CapabilityComponent")),
		FName(TEXT("MotionMatching")));
}

namespace
{
struct FMotionInput
{
	FTransform Transform;
	FVector Velocity, Acceleration, Floor, Landing;
	FRotator Aim;
	double MaxAcceleration, MaxDeceleration;
	bool bInAir, bCrouched, bSprint, bWalk, bLanded;

	FMotionInput(const ACharacter& Character, const UCharacterMovementComponent& Movement, FVector LastFall)
		: Transform(Character.GetActorTransform()), Velocity(Movement.Velocity),
		  Acceleration(Movement.GetCurrentAcceleration()), Floor(Movement.CurrentFloor.HitResult.ImpactNormal),
		  Aim(Character.IsLocallyControlled() ? Character.GetControlRotation() : Character.GetBaseAimRotation()),
		  MaxAcceleration(Movement.GetMaxAcceleration()), MaxDeceleration(Movement.BrakingDecelerationWalking),
		  bInAir(Movement.IsFalling() || Movement.IsSwimming()), bCrouched(Movement.IsCrouching()),
		  bLanded(LastFall.Z < 0 && Movement.IsMovingOnGround())
	{
		Landing = bLanded ? LastFall : FVector::ZeroVector;
		const auto* Source = Cast<IMovementGaitSource>(&Character);
		const auto Intent = Source ? Source->GetMovementGait() : EProjectMovementGait::Run;
		FVector Direction = Acceleration.GetSafeNormal2D();
		if (Direction.IsNearlyZero()) Direction = Velocity.GetSafeNormal2D();
		const double Forward = Direction | Character.GetActorForwardVector();
		const double Side = Direction | Character.GetActorRightVector();
		// The sample sprint bank has forward clips only.
		bSprint = Intent == EProjectMovementGait::Sprint && !bCrouched && Forward > 0 && Forward >= FMath::Abs(Side);
		bWalk = Intent == EProjectMovementGait::Walk;
	}
};
}

bool UMotionMatchingCapability::FGraphFields::Resolve(const FByteProperty* Field, const TCHAR* Name, uint8& Value)
{
	if (!Field || !Field->Enum) return false;
	const auto& Enum = *Field->Enum;
	const int64 Found = Enum.GetValueByNameString(Name, EGetByNameFlags::CheckAuthoredName | EGetByNameFlags::CaseSensitive);
	if (Found < 0 || Found > MAX_uint8 || Enum.GetAuthoredNameStringByValue(Found) != Name) return false;
	Value = static_cast<uint8>(Found);
	return true;
}

bool UMotionMatchingCapability::FGraphFields::Bind(UClass* Primary)
{
	OffsetRoot = nullptr;
	if (const auto* Graph = IAnimClassInterface::GetFromClass(Primary))
	{
		for (auto* Property : Graph->GetAnimNodeProperties())
		{
			if (Property->Struct == FAnimNode_OffsetRootBone::StaticStruct())
			{
				if (OffsetRoot) return false;
				OffsetRoot = Property;
			}
		}
	}
	Properties = FindFProperty<FStructProperty>(Primary, TEXT("CharacterProperties"));
	ThreadSafe = FindFProperty<FBoolProperty>(Primary, TEXT("UseThreadSafeUpdateAnimation"));
	if (!Properties || !ThreadSafe) return false;

	// UE resolves authored Blueprint member names in editor and cooked user-defined structs.
	const UScriptStruct* Schema = Properties->Struct;
	auto Member = [&](FName Name) { return Schema->CustomFindProperty(Name); };
	auto Enum = [&](FName Name, FName Type) -> FByteProperty*
	{
		auto* Field = CastField<FByteProperty>(Member(Name));
		return Field && Field->Enum && Field->Enum->GetFName() == Type ? Field : nullptr;
	};
	auto Struct = [&](FName Name, UScriptStruct* Expected) -> FStructProperty*
	{
		auto* Field = CastField<FStructProperty>(Member(Name));
		return Field && Field->Struct == Expected ? Field : nullptr;
	};
	auto Real = [&](FName Name) -> FNumericProperty*
	{
		auto* Field = CastField<FNumericProperty>(Member(Name));
		return Field && Field->IsFloatingPoint() ? Field : nullptr;
	};
	Mode = Enum(TEXT("MovementMode"), TEXT("E_MovementMode"));
	Stance = Enum(TEXT("Stance"), TEXT("E_Stance"));
	Rotation = Enum(TEXT("RotationMode"), TEXT("E_RotationMode"));
	Gait = Enum(TEXT("Gait"), TEXT("E_Gait"));
	Transform = Struct(TEXT("ActorTransform"), TBaseStructure<FTransform>::Get());
	Velocity = Struct(TEXT("Velocity"), TBaseStructure<FVector>::Get());
	Acceleration = Struct(TEXT("InputAcceleration"), TBaseStructure<FVector>::Get());
	MaxAcceleration = Real(TEXT("CurrentMaxAcceleration"));
	MaxDeceleration = Real(TEXT("CurrentMaxDeceleration"));
	Orientation = Struct(TEXT("OrientationIntent"), TBaseStructure<FRotator>::Get());
	Aim = Struct(TEXT("AimingRotation"), TBaseStructure<FRotator>::Get());
	Landed = CastField<FBoolProperty>(Member(TEXT("JustLanded")));
	LandVelocity = Struct(TEXT("LandVelocity"), TBaseStructure<FVector>::Get());
	Floor = Struct(TEXT("GroundNormal"), TBaseStructure<FVector>::Get());
	Input = CastField<FStructProperty>(Member(TEXT("InputState")));
	if (!Input) return false;
	Schema = Input->Struct;
	Sprint = CastField<FBoolProperty>(Member(TEXT("WantsToSprint")));
	Walk = CastField<FBoolProperty>(Member(TEXT("WantsToWalk")));
	Strafe = CastField<FBoolProperty>(Member(TEXT("WantsToStrafe")));
	WantsAim = CastField<FBoolProperty>(Member(TEXT("WantsToAim")));
	Crouch = CastField<FBoolProperty>(Member(TEXT("WantsToCrouch")));
	return Resolve(Mode, TEXT("OnGround"), OnGround) && Resolve(Mode, TEXT("InAir"), InAir)
		&& Resolve(Stance, TEXT("Stand"), Stand) && Resolve(Stance, TEXT("Crouch"), CrouchPose)
		&& Resolve(Rotation, TEXT("Strafe"), StrafeMode) && Resolve(Gait, TEXT("Walk"), WalkGait)
		&& Resolve(Gait, TEXT("Run"), RunGait) && Resolve(Gait, TEXT("Sprint"), SprintGait)
		&& Transform && Velocity && Acceleration && MaxAcceleration
		&& MaxDeceleration && Orientation && Aim && Landed && LandVelocity && Floor && Sprint && Walk && Strafe && WantsAim && Crouch;
}

void UMotionMatchingCapability::PublishMotionInputs(UAnimInstance* Primary)
{
	if (!Primary) return;
	auto* Mesh = Primary->GetSkelMeshComponent();
	if (!Mesh || Mesh->GetAnimInstance() != Primary || !Mesh->ComponentHasTag(TEXT("AssemblyRole=DriverBody"))) return;
	if (const auto* Owner = Mesh->GetOwner())
	{
		if (auto* Capability = Owner->FindComponentByClass<UMotionMatchingCapability>())
			Capability->UpdateInputs(Primary);
	}
}

bool UMotionMatchingCapability::ConfigureFootPlacement(UAnimInstance& Primary, const USkeletalMesh& Mesh, const FVector& Scale)
{
	const auto* Graph = IAnimClassInterface::GetFromClass(Primary.GetClass());
	if (!Graph || Scale.ContainsNaN() || Scale.GetAbsMin() <= UE_SMALL_NUMBER) return false;
	FAnimNode_FootPlacement* Placement = nullptr;
	for (auto* Property : Graph->GetAnimNodeProperties())
	{
		if (Property->Struct != FAnimNode_FootPlacement::StaticStruct()) continue;
		if (Placement) return false;
		Placement = Property->ContainerPtrToValuePtr<FAnimNode_FootPlacement>(&Primary);
	}
	if (!Placement || Placement->LegDefinitions.IsEmpty()) return false;

	// UE sweeps one world-space sphere at each ankle. Cover the longest
	// ankle-to-ball span with that same sweep, including at a tread edge.
	const auto& Bones = Mesh.GetRefSkeleton();
	double Radius = 0.;
	for (const auto& Leg : Placement->LegDefinitions)
	{
		const int32 Foot = Bones.FindBoneIndex(Leg.FKFootBone.BoneName);
		const int32 Ball = Bones.FindBoneIndex(Leg.BallBone.BoneName);
		if (Foot == INDEX_NONE || Ball == INDEX_NONE) return false;
		const FVector Offset = Bones.GetBoneAbsoluteTransform(Ball).GetLocation() -
			Bones.GetBoneAbsoluteTransform(Foot).GetLocation();
		const double Length = (Offset * Scale).Size();
		if (!FMath::IsFinite(Length) || Length <= UE_SMALL_NUMBER) return false;
		Radius = FMath::Max(Radius, Length);
	}
	Placement->TraceSettings.SweepRadius = float(Radius);
	Placement->TraceSettings.MaxGroundPenetration = 0.f;
	return true;
}

void UMotionMatchingCapability::FGraphFields::LimitTurnLag(UAnimInstance& Primary, const FQuat& Current) const
{
	if (!OffsetRoot) return;
	auto* Root = OffsetRoot->ContainerPtrToValuePtr<FAnimNode_OffsetRootBone>(&Primary);
	const FQuat Simulated = Root->GetOffsetRootRotation();
	if (!Simulated.IsNormalized() || !Current.IsNormalized()) return;

	// Bound the existing simulation before the next update. The graph's
	// MaxRotationError is a folded input without a per-instance setter.
	const double Error = Simulated.AngularDistance(Current);
	constexpr double MaxTurnLag = FMath::DegreesToRadians(18.);
	if (Error > MaxTurnLag)
		Root->SetOffsetRootRotation(FQuat::Slerp(Current, Simulated, MaxTurnLag / Error));
}

void UMotionMatchingCapability::UpdateInputs(UAnimInstance* Primary)
{
	const auto* Character = Cast<ACharacter>(GetOwner());
	const auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement)
	{
		PreviousFallVelocity = FVector::ZeroVector;
		return;
	}
	const bool bNewPrimary = CachedPrimary.Get() != Primary;
	if (bNewPrimary)
	{
		CachedPrimary = Primary;
		PreviousFallVelocity = FVector::ZeroVector;
		bBound = Fields.Bind(Primary->GetClass());
		if (!bBound)
		{
			UE_LOG(LogProjectSkeletalCapabilities, Error, TEXT("[MotionMatching] Incompatible CharacterProperties or InputState on %s"),
				*GetNameSafe(Primary->GetClass()));
		}
	}
	if (!bBound) return;

	const auto* Component = Primary->GetSkelMeshComponent();
	auto* Driver = Component->GetSkeletalMeshAsset();
	const FVector Scale = Component->GetComponentScale();
	if (bNewPrimary || CachedDriver.Get() != Driver || !Scale.Equals(CachedScale))
	{
		CachedDriver = Driver;
		CachedScale = Scale;
		if (!Driver || !ConfigureFootPlacement(*Primary, *Driver, Scale))
		{
			UE_LOG(LogProjectSkeletalCapabilities, Warning, TEXT("[MotionMatching] Cannot derive foot sweep for %s on %s"),
				*GetNameSafe(Driver), *GetNameSafe(Primary->GetClass()));
		}
	}

	// Limit turn lag on the shared graph for controller-facing characters, including proxies.
	if (Movement->bUseControllerDesiredRotation)
		Fields.LimitTurnLag(*Primary, Component->GetComponentQuat());
	const FMotionInput State(*Character, *Movement, PreviousFallVelocity);
	PreviousFallVelocity = Movement->IsFalling() ? State.Velocity : FVector::ZeroVector;
	Fields.ThreadSafe->SetPropertyValue_InContainer(Primary, true);
	void* Data = Fields.Properties->ContainerPtrToValuePtr<void>(Primary);
	// The sample defines its own movement, stance, rotation and gait enums.
	Fields.Mode->SetPropertyValue_InContainer(Data, State.bInAir ? Fields.InAir : Fields.OnGround);
	Fields.Stance->SetPropertyValue_InContainer(Data, State.bCrouched ? Fields.CrouchPose : Fields.Stand);
	Fields.Rotation->SetPropertyValue_InContainer(Data, Fields.StrafeMode);
	Fields.Gait->SetPropertyValue_InContainer(Data, State.bSprint ? Fields.SprintGait : State.bWalk ? Fields.WalkGait : Fields.RunGait);
	*Fields.Transform->ContainerPtrToValuePtr<FTransform>(Data) = State.Transform;
	*Fields.Velocity->ContainerPtrToValuePtr<FVector>(Data) = State.Velocity;
	*Fields.Acceleration->ContainerPtrToValuePtr<FVector>(Data) = State.Acceleration;
	Fields.MaxAcceleration->SetFloatingPointPropertyValue(Fields.MaxAcceleration->ContainerPtrToValuePtr<void>(Data), State.MaxAcceleration);
	Fields.MaxDeceleration->SetFloatingPointPropertyValue(Fields.MaxDeceleration->ContainerPtrToValuePtr<void>(Data), State.MaxDeceleration);
	*Fields.Orientation->ContainerPtrToValuePtr<FRotator>(Data) = State.Transform.Rotator();
	*Fields.Aim->ContainerPtrToValuePtr<FRotator>(Data) = State.Aim;
	Fields.Landed->SetPropertyValue_InContainer(Data, State.bLanded);
	*Fields.LandVelocity->ContainerPtrToValuePtr<FVector>(Data) = State.Landing;
	*Fields.Floor->ContainerPtrToValuePtr<FVector>(Data) = State.Floor;

	void* Input = Fields.Input->ContainerPtrToValuePtr<void>(Data);
	Fields.Sprint->SetPropertyValue_InContainer(Input, State.bSprint);
	Fields.Walk->SetPropertyValue_InContainer(Input, State.bWalk);
	Fields.Strafe->SetPropertyValue_InContainer(Input, true);
	Fields.WantsAim->SetPropertyValue_InContainer(Input, true);
	Fields.Crouch->SetPropertyValue_InContainer(Input, State.bCrouched);
}
