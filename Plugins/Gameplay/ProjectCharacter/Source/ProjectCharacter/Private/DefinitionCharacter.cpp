// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "DefinitionCharacter.h"
#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LatentActionManager.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputTriggers.h"
#include "AbilitySystemComponent.h"
#include "Attributes/HealthAttributeSet.h"
#include "Attributes/SurvivalAttributeSet.h"
#include "Attributes/StaminaAttributeSet.h"
#include "Attributes/StatusAttributeSet.h"
#include "Abilities/ProjectAbilitySet.h"
#include "ProjectVitalsComponent.h"
#include "Interfaces/IAssemblyCapability.h"
#include "Interfaces/IAssemblyViewConfigSource.h"
#include "Interfaces/AssemblyTypes.h"
#include "Interfaces/IDefinitionIdProvider.h"
#include "ProjectServiceLocator.h"
#include "Services/IObjectSpawnService.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"

DEFINE_LOG_CATEGORY(LogDefinitionCharacter);

ADefinitionCharacter::ADefinitionCharacter()
{
	PrimaryActorTick.bCanEverTick = false;

	// -------------------------------------------------------------------------
	// GAS
	// -------------------------------------------------------------------------
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	HealthAttributes = CreateDefaultSubobject<UHealthAttributeSet>(TEXT("HealthAttributes"));
	SurvivalAttributes = CreateDefaultSubobject<USurvivalAttributeSet>(TEXT("SurvivalAttributes"));
	StaminaAttributes = CreateDefaultSubobject<UStaminaAttributeSet>(TEXT("StaminaAttributes"));
	StatusAttributes = CreateDefaultSubobject<UStatusAttributeSet>(TEXT("StatusAttributes"));

	// NOTE (DIP exception - intentional composition ownership):
	// CreateDefaultSubobject<T> requires a concrete type at compile time. The
	// ProjectVitals dependency is therefore composition, not consumption.
	// Consumer plugins that only observe vitals events go through
	// IVitalsEventsSource in ProjectCore. See docs/architecture/plugin_rules.md
	// (Composition Ownership vs Consumption).
	VitalsComponent = CreateDefaultSubobject<UProjectVitalsComponent>(TEXT("VitalsComponent"));

	// -------------------------------------------------------------------------
	// Capsule -- match the historical AProjectCharacter baseline (23, 88).
	// CDO shows 30/86 but runtime uses 23/88 for tight corridor navigation
	// -------------------------------------------------------------------------
	GetCapsuleComponent()->InitCapsuleSize(23.f, 88.0f);
	// Pawn profile ignores Visibility by default. Override so interaction
	// traces (ECC_Visibility) can hit NPC characters for dialogue/pickup.
	// Player's InteractionComponent ignores self via AddIgnoredActor.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	// First-person rotation: GASP MM ABP owns body yaw via RootYawOffset
	// and turn-in-place. Capsule must NOT snap to camera yaw instantly.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// -------------------------------------------------------------------------
	// Movement defaults seeded from the historical Blueprint runtime baseline.
	// The former Blueprint path set these dynamically from gait/strafe.
	// The definition-driven runtime uses the Run gait steady-state values directly.
	// -------------------------------------------------------------------------
	// First-person controller-yaw: treat the actor as the target rotation and
	// let the movement component rotate it toward the controller, matching the
	// historical Blueprint UpdateRotation_PreCMC contract.
	GetCharacterMovement()->bUseControllerDesiredRotation = true;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	// UE sentinel: negative Yaw = instant rotation (no interpolation).
	// Overridden dynamically in UpdateRotationPolicy for air vs ground.
	GetCharacterMovement()->RotationRate = FRotator(0.0f, -1.0f, 0.0f);
	GetCharacterMovement()->JumpZVelocity = 420.f;
	GetCharacterMovement()->AirControl = 0.35f;
	GetCharacterMovement()->MaxWalkSpeed = 500.f;
	GetCharacterMovement()->MinAnalogWalkSpeed = 20.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2000.f;
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;
	GetCharacterMovement()->MaxFlySpeed = 12000.0f;
	GetCharacterMovement()->BrakingDecelerationFlying = 6000.0f;
	GetCharacterMovement()->GroundFriction = 5.f;

	// Physics interaction (door blocking)
	GetCharacterMovement()->bEnablePhysicsInteraction = true;
	GetCharacterMovement()->bPushForceScaledToMass = true;
	GetCharacterMovement()->PushForceFactor = 50000.0f;
	GetCharacterMovement()->InitialPushForceFactor = 500.0f;
	GetCharacterMovement()->TouchForceFactor = 0.0f;
	GetCharacterMovement()->RepulsionForce = 2.0f;

	// Crouch
	GetCharacterMovement()->NavAgentProps.bCanCrouch = true;
	GetCharacterMovement()->SetCrouchedHalfHeight(60.0f);
	// Historical Blueprint runtime: CrouchSpeeds[1]=200 * strafe multiplier ~= 225.
	GetCharacterMovement()->MaxWalkSpeedCrouched = 225.f;

	// Driver mesh: capsule bottom, face forward (same as AProjectCharacter)
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -90.f));
	GetMesh()->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));

	// Camera is created dynamically in ApplyViewConfig when the definition
	// contains a view section. NPCs (no view) get no camera component.
	FirstPersonCamera = nullptr;

	// NO WorldBodyMesh/LocalBodyMesh -- definition meshes come from ObjectSpawnUtility
}

//////////////////////////////////////////////////////////////////////////
// IAbilitySystemInterface

UAbilitySystemComponent* ADefinitionCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

//////////////////////////////////////////////////////////////////////////
// IGameplayTagAssetInterface

void ADefinitionCharacter::GetOwnedGameplayTags(FGameplayTagContainer& TagContainer) const
{
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->GetOwnedGameplayTags(TagContainer);
	}
}

//////////////////////////////////////////////////////////////////////////
// Lifecycle

void ADefinitionCharacter::BeginPlay()
{
	Super::BeginPlay();

	UpdateRotationPolicy();

	// Client ASC init (idempotent)
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
	}

	CreateInputAssets();
	BindMovementSpeedAttribute();

	// The initial actor bunch contains the definition host. Its dynamically
	// constructed presentation meshes and animation adapters are client-local.
	if (GetNetMode() == NM_Client && !HasAuthority())
	{
		auto* Host = FindComponentByInterface(UDefinitionIdProvider::StaticClass());
		const auto Service = FProjectServiceLocator::Resolve<IObjectSpawnService>();
		if (!Host || !Service || !Service->AssembleCharacterPresentation(this,
			IDefinitionIdProvider::Execute_GetObjectDefinitionId(Host)))
		{
			UE_LOG(LogDefinitionCharacter, Error, TEXT("Client assembly failed for %s (host=%s service=%d)"),
				*GetName(), *GetNameSafe(Host), Service.IsValid());
		}
	}
	BindAssemblyView();
}

void ADefinitionCharacter::NotifyControllerChanged()
{
	// A runtime spawn can enter BeginPlay before its definition installs the assembly.
	// Resolve the view before the local pose and interaction listeners use the pawn.
	if (HasActorBegunPlay() && IsPlayerControlled())
	{
		BindAssemblyView();
	}
	Super::NotifyControllerChanged();
}

void ADefinitionCharacter::BindAssemblyView()
{
	// Resolve assembly interfaces independently -- lifecycle and data
	// may live on different components in future implementations.
	TArray<UActorComponent*> Components;
	GetComponents(Components);
	for (UActorComponent* Comp : Components)
	{
		if (!CachedAssemblyComponent.IsValid())
		{
			if (IAssemblyCapability* Assembly = Cast<IAssemblyCapability>(Comp))
			{
				CachedAssemblyComponent = Comp;
				AssemblyStateHandle = Assembly->AddAssemblyStateChanged(
					FOnAssemblyStateChangedNative::FDelegate::CreateUObject(
						this, &ADefinitionCharacter::OnAssemblyStateChanged));
			}
		}
		if (!CachedDataSourceComponent.IsValid())
		{
			if (Cast<IAssemblyViewConfigSource>(Comp))
			{
				CachedDataSourceComponent = Comp;
			}
		}
	}

	// Both initial play and possession can arrive after the Ready notification.
	if (CachedAssemblyComponent.IsValid())
	{
		if (IAssemblyCapability* Assembly = Cast<IAssemblyCapability>(CachedAssemblyComponent.Get()))
		{
			if (Assembly->GetCurrentAssemblyState() == EAssemblyState::Ready)
			{
				ApplyViewConfig();
			}
		}
	}
}

void ADefinitionCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// First vitals start. Re-possession path is in PossessedBy.
	// VitalsComponent::Start() is idempotent (bIsRunning guard).
	if (HasAuthority() && VitalsComponent)
	{
		VitalsComponent->Start();
	}
}

void ADefinitionCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);
	ApplyFlightBoost(GetCharacterMovement()->IsFlying() && bIsSprinting);
	UpdateRotationPolicy();
}

void ADefinitionCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
		BindMovementSpeedAttribute();

		if (HasAuthority())
		{
			GiveStartupAbilitySets();

			// Re-possession restart (after UnPossessed->Stop).
			if (VitalsComponent && AbilitySystemComponent->HasBeenInitialized())
			{
				VitalsComponent->Start();
			}
		}
	}

	UpdateRotationPolicy();

	UE_LOG(LogDefinitionCharacter, Log, TEXT("PossessedBy: ASC initialized"));
}

void ADefinitionCharacter::UnPossessed()
{
	ApplyFlightBoost(false);
	if (VitalsComponent)
	{
		VitalsComponent->Stop();
	}

	RemoveDefaultInputMappingContext();
	RevokeStartupAbilitySets();
	Super::UnPossessed();
}

void ADefinitionCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Blueprint delays belong to the animation instance and can outlive its character mesh.
	if (UAnimInstance* Animation = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
	{
		GetWorld()->GetLatentActionManager().RemoveActionsForObject(Animation);
	}
	ApplyFlightBoost(false);
	// Unbind assembly state delegate
	if (CachedAssemblyComponent.IsValid() && AssemblyStateHandle.IsValid())
	{
		if (IAssemblyCapability* Assembly = Cast<IAssemblyCapability>(CachedAssemblyComponent.Get()))
		{
			Assembly->RemoveAssemblyStateChanged(AssemblyStateHandle);
		}
		AssemblyStateHandle.Reset();
	}

	UnbindMovementSpeedAttribute();

	if (VitalsComponent)
	{
		VitalsComponent->Stop();
	}

	RemoveDefaultInputMappingContext();
	RevokeStartupAbilitySets();
	Super::EndPlay(EndPlayReason);
}

//////////////////////////////////////////////////////////////////////////
// GAS Ability Sets

void ADefinitionCharacter::GiveStartupAbilitySets()
{
	if (!AbilitySystemComponent || bStartupSetsGranted)
	{
		return;
	}
	bStartupSetsGranted = true;

	for (UProjectAbilitySet* AbilitySet : StartupAbilitySets)
	{
		if (!AbilitySet)
		{
			continue;
		}

		TSharedPtr<FProjectAbilitySetHandles> Handles = MakeShared<FProjectAbilitySetHandles>();
		AbilitySet->GiveToAbilitySystem(AbilitySystemComponent, Handles.Get());
		StartupAbilitySetHandles.Add(Handles);

		UE_LOG(LogDefinitionCharacter, Log, TEXT("Granted startup AbilitySet: %s"), *AbilitySet->GetName());
	}
}

void ADefinitionCharacter::RevokeStartupAbilitySets()
{
	if (!HasAuthority() || !AbilitySystemComponent || !bStartupSetsGranted)
	{
		return;
	}

	for (TSharedPtr<FProjectAbilitySetHandles>& Handles : StartupAbilitySetHandles)
	{
		if (Handles.IsValid())
		{
			UProjectAbilitySet::TakeFromAbilitySystem(AbilitySystemComponent, Handles.Get());
		}
	}
	StartupAbilitySetHandles.Empty();
	bStartupSetsGranted = false;

	UE_LOG(LogDefinitionCharacter, Log, TEXT("Revoked all startup AbilitySets"));
}

//////////////////////////////////////////////////////////////////////////
// Assembly Lifecycle -> View Config (via IAssemblyCapability contract)

void ADefinitionCharacter::OnAssemblyStateChanged(EAssemblyState NewState)
{
	UE_LOG(LogDefinitionCharacter, Log, TEXT("Assembly state -> %d"),
		static_cast<uint8>(NewState));

	if (NewState == EAssemblyState::Ready)
	{
		ApplyViewConfig();
	}
}

void ADefinitionCharacter::ApplyViewConfig()
{
	if (!CachedDataSourceComponent.IsValid())
	{
		UE_LOG(LogDefinitionCharacter, Verbose,
			TEXT("ApplyViewConfig: No data source -- no camera"));
		return;
	}

	IAssemblyViewConfigSource* DataSource = Cast<IAssemblyViewConfigSource>(CachedDataSourceComponent.Get());
	if (!DataSource)
	{
		return;
	}

	FAssemblyViewConfig ViewConfig;
	if (!DataSource->GetViewConfig(ViewConfig))
	{
		UE_LOG(LogDefinitionCharacter, Verbose,
			TEXT("ApplyViewConfig: No view config -- no camera"));
		return;
	}

	// Create camera on demand (only for characters with a view section)
	if (!FirstPersonCamera)
	{
		FirstPersonCamera = NewObject<UCameraComponent>(this, TEXT("FirstPersonCamera"));
		FirstPersonCamera->SetupAttachment(RootComponent);
		FirstPersonCamera->bUsePawnControlRotation = true;
		FirstPersonCamera->FieldOfView = 90.0f;
		FirstPersonCamera->RegisterComponent();

		UE_LOG(LogDefinitionCharacter, Log,
			TEXT("ApplyViewConfig: Camera created (definition has view section)"));
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->ViewPitchMin = -79.f;
			PC->PlayerCameraManager->ViewPitchMax = 80.f;
		}
	}

	if (!ViewConfig.RelativeOffset.IsNearlyZero() && !StandingViewOffset.Equals(ViewConfig.RelativeOffset))
	{
		StandingViewOffset = ViewConfig.RelativeOffset;
		ViewHalfHeight = 0.f;
		UpdateStanceView(0.f, FVector::ZeroVector, FVector::ZeroVector);
		OnCharacterMovementUpdated.AddUniqueDynamic(this, &ADefinitionCharacter::UpdateStanceView);
	}
}

//////////////////////////////////////////////////////////////////////////
// Input

void ADefinitionCharacter::CreateInputAssets()
{
	if (DefaultMappingContext)
	{
		return;
	}

	DefaultMappingContext = NewObject<UInputMappingContext>(this, TEXT("DefaultMappingContext"));

	// Move (WASD -> Axis2D)
	MoveAction = NewObject<UInputAction>(this, TEXT("IA_Move"));
	MoveAction->ValueType = EInputActionValueType::Axis2D;

	FEnhancedActionKeyMapping& MoveForward = DefaultMappingContext->MapKey(MoveAction, EKeys::W);
	MoveForward.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(this));

	FEnhancedActionKeyMapping& MoveBack = DefaultMappingContext->MapKey(MoveAction, EKeys::S);
	MoveBack.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(this));
	MoveBack.Modifiers.Add(NewObject<UInputModifierNegate>(this));

	DefaultMappingContext->MapKey(MoveAction, EKeys::D);
	FEnhancedActionKeyMapping& MoveLeft = DefaultMappingContext->MapKey(MoveAction, EKeys::A);
	MoveLeft.Modifiers.Add(NewObject<UInputModifierNegate>(this));

	// Look (Mouse -> Axis2D)
	LookAction = NewObject<UInputAction>(this, TEXT("IA_Look"));
	LookAction->ValueType = EInputActionValueType::Axis2D;

	FEnhancedActionKeyMapping& LookMapping = DefaultMappingContext->MapKey(LookAction, EKeys::Mouse2D);
	UInputModifierNegate* NegateY = NewObject<UInputModifierNegate>(this);
	NegateY->bX = false;
	NegateY->bY = true;
	NegateY->bZ = false;
	LookMapping.Modifiers.Add(NegateY);

	// Jump (Space)
	JumpAction = NewObject<UInputAction>(this, TEXT("IA_Jump"));
	JumpAction->ValueType = EInputActionValueType::Boolean;
	DefaultMappingContext->MapKey(JumpAction, EKeys::SpaceBar);

	// Sprint (Left Shift)
	SprintAction = NewObject<UInputAction>(this, TEXT("IA_Sprint"));
	SprintAction->ValueType = EInputActionValueType::Boolean;
	DefaultMappingContext->MapKey(SprintAction, EKeys::LeftShift);

	// Crouch (Left Ctrl)
	CrouchAction = NewObject<UInputAction>(this, TEXT("IA_Crouch"));
	CrouchAction->ValueType = EInputActionValueType::Boolean;
	DefaultMappingContext->MapKey(CrouchAction, EKeys::LeftControl);

	// Walk (CapsLock toggle)
	WalkAction = NewObject<UInputAction>(this, TEXT("IA_Walk"));
	WalkAction->ValueType = EInputActionValueType::Boolean;
	DefaultMappingContext->MapKey(WalkAction, EKeys::CapsLock);

	UE_LOG(LogDefinitionCharacter, Log, TEXT("Created Enhanced Input assets"));
}

void ADefinitionCharacter::RemoveDefaultInputMappingContext()
{
	if (!DefaultMappingContext || !IsLocallyControlled())
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(Controller);
	if (!PC || !PC->GetLocalPlayer())
	{
		return;
	}

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
	{
		Subsystem->RemoveMappingContext(DefaultMappingContext);
		UE_LOG(LogDefinitionCharacter, Log, TEXT("Removed DefaultMappingContext"));
	}
}

void ADefinitionCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
		BindMovementSpeedAttribute();
	}

	if (!IsLocallyControlled())
	{
		return;
	}

	CreateInputAssets();

	APlayerController* PC = Cast<APlayerController>(Controller);
	if (!PC || !PC->GetLocalPlayer())
	{
		return;
	}

	UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer());
	if (Subsystem)
	{
		Subsystem->RemoveMappingContext(DefaultMappingContext);
		Subsystem->AddMappingContext(DefaultMappingContext, 0);
	}
}

//////////////////////////////////////////////////////////////////////////
// Movement Speed

void ADefinitionCharacter::StartSprint()
{
	bIsSprinting = true;
	ApplyFlightBoost(true);
	RefreshMovementSpeed();
}

void ADefinitionCharacter::StopSprint()
{
	ApplyFlightBoost(false);
	bIsSprinting = false;
	RefreshMovementSpeed();
}

void ADefinitionCharacter::ToggleWalk()
{
	double Now = FPlatformTime::Seconds();
	if (Now - LastWalkToggleTime < 0.3) return;
	LastWalkToggleTime = Now;

	bIsWalking = !bIsWalking;
	RefreshMovementSpeed();
}

EProjectMovementGait ADefinitionCharacter::GetMovementGait() const
{
	if (bIsCrouched) return EProjectMovementGait::Walk;
	if (IsLocallyControlled())
	{
		if (bIsSprinting) return EProjectMovementGait::Sprint;
		return bIsWalking ? EProjectMovementGait::Walk : EProjectMovementGait::Run;
	}

	// Simulated movement has velocity but no local input. Compare with this pawn's current caps.
	const double Speed = GetVelocity().Size2D();
	const float Multiplier = GetMovementSpeedMultiplier();
	if (Speed > RunSpeed * Multiplier) return EProjectMovementGait::Sprint;
	return Speed > 0. && Speed <= WalkSpeed * Multiplier ? EProjectMovementGait::Walk : EProjectMovementGait::Run;
}

void ADefinitionCharacter::RefreshMovementSpeed()
{
	const float BaseSpeed = bIsSprinting ? SprintSpeed
	                      : bIsWalking   ? WalkSpeed
	                      :                RunSpeed;
	const float Multiplier = GetMovementSpeedMultiplier();

	GetCharacterMovement()->MaxWalkSpeed = BaseSpeed * Multiplier;
	GetCharacterMovement()->MaxWalkSpeedCrouched = CrouchSpeed * Multiplier;
}

void ADefinitionCharacter::ApplyFlightBoost(bool bEnable)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (Movement == nullptr)
	{
		return;
	}

	if (bEnable && Movement->IsFlying())
	{
		if (bFlightBoostActive)
		{
			return;
		}
		constexpr float FlightBoostMultiplier = 5.0f;
		FlightBoostRestoreMaxFlySpeed = Movement->MaxFlySpeed;
		FlightBoostRestoreMaxAcceleration = Movement->MaxAcceleration;
		FlightBoostRestoreBrakingDeceleration = Movement->BrakingDecelerationFlying;
		Movement->MaxFlySpeed *= FlightBoostMultiplier;
		Movement->MaxAcceleration *= FlightBoostMultiplier;
		Movement->BrakingDecelerationFlying *= FlightBoostMultiplier;
		bFlightBoostActive = true;
		return;
	}

	if (!bFlightBoostActive)
	{
		return;
	}
	Movement->MaxFlySpeed = FlightBoostRestoreMaxFlySpeed;
	Movement->MaxAcceleration = FlightBoostRestoreMaxAcceleration;
	Movement->BrakingDecelerationFlying = FlightBoostRestoreBrakingDeceleration;
	bFlightBoostActive = false;
}

float ADefinitionCharacter::GetMovementSpeedMultiplier() const
{
	if (StatusAttributes)
	{
		return StatusAttributes->GetMovementSpeedMultiplier();
	}
	return 1.0f;
}

void ADefinitionCharacter::BindMovementSpeedAttribute()
{
	if (bMovementSpeedBound || !AbilitySystemComponent || !StatusAttributes)
	{
		return;
	}

	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UStatusAttributeSet::GetMovementSpeedMultiplierAttribute()
	).AddUObject(this, &ADefinitionCharacter::OnMovementSpeedMultiplierChanged);

	bMovementSpeedBound = true;
	RefreshMovementSpeed();
}

void ADefinitionCharacter::UnbindMovementSpeedAttribute()
{
	if (!AbilitySystemComponent)
	{
		return;
	}

	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UStatusAttributeSet::GetMovementSpeedMultiplierAttribute()
	).RemoveAll(this);

	bMovementSpeedBound = false;
}

void ADefinitionCharacter::OnMovementSpeedMultiplierChanged(const FOnAttributeChangeData& Data)
{
	RefreshMovementSpeed();
}

void ADefinitionCharacter::UpdateRotationPolicy()
{
	UCharacterMovementComponent* CMC = GetCharacterMovement();
	if (!CMC)
	{
		return;
	}

	// UE sentinel: negative RotationRate.Yaw = instant rotation (no interpolation)
	static constexpr float InstantRotationRate = -1.0f;
	static constexpr float FallingRotationRate = 200.0f;

	CMC->bUseControllerDesiredRotation = true;
	CMC->bOrientRotationToMovement = false;
	CMC->RotationRate = CMC->IsFalling()
		? FRotator(0.0f, FallingRotationRate, 0.0f)
		: FRotator(0.0f, InstantRotationRate, 0.0f);
}
