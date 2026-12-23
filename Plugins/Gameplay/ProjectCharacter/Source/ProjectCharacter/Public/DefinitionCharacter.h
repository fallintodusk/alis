// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
// Data-driven character spawned from UObjectDefinition via ObjectSpawnUtility.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "GameplayTagAssetInterface.h"
#include "Interfaces/IMovementGaitSource.h"
#include "DefinitionCharacter.generated.h"

class UCameraComponent;
class UAbilitySystemComponent;
class UHealthAttributeSet;
class USurvivalAttributeSet;
class UStaminaAttributeSet;
class UStatusAttributeSet;
class UProjectAbilitySet;
struct FProjectAbilitySetHandles;
class UProjectVitalsComponent;
class UInputMappingContext;
class UInputAction;
struct FInputActionValue;
struct FOnAttributeChangeData;
enum class EAssemblyState : uint8;

DECLARE_LOG_CATEGORY_EXTERN(LogDefinitionCharacter, Log, All);

/**
 * Generic data-driven character class.
 *
 * Spawned by ObjectSpawnUtility::SpawnFromDefinition() from a UObjectDefinition.
 * NO hardcoded mesh subobjects -- meshes, capabilities, and assembly lifecycle
 * come from the definition. Character owns only the player pawn contract:
 * GAS, camera, input, movement, vitals.
 *
 * View section (camera offset) is applied when the assembly reaches Ready state
 * via OnAssemblyStateChanged delegate.
 */
UCLASS(config = Game)
class PROJECTCHARACTER_API ADefinitionCharacter : public ACharacter, public IAbilitySystemInterface, public IGameplayTagAssetInterface, public IMovementGaitSource
{
	GENERATED_BODY()

	// -------------------------------------------------------------------------
	// GAS (Gameplay Ability System)
	// -------------------------------------------------------------------------

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS", meta = (AllowPrivateAccess = "true"))
	UAbilitySystemComponent* AbilitySystemComponent;

	UPROPERTY()
	UHealthAttributeSet* HealthAttributes;

	UPROPERTY()
	USurvivalAttributeSet* SurvivalAttributes;

	UPROPERTY()
	UStaminaAttributeSet* StaminaAttributes;

	UPROPERTY()
	UStatusAttributeSet* StatusAttributes;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "GAS", meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<UProjectAbilitySet>> StartupAbilitySets;

	TArray<TSharedPtr<FProjectAbilitySetHandles>> StartupAbilitySetHandles;

	UPROPERTY(Transient)
	bool bStartupSetsGranted = false;

	// -------------------------------------------------------------------------
	// Vitals
	// -------------------------------------------------------------------------

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vitals", meta = (AllowPrivateAccess = "true"))
	UProjectVitalsComponent* VitalsComponent;

	// -------------------------------------------------------------------------
	// Camera
	// -------------------------------------------------------------------------

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera", meta = (AllowPrivateAccess = "true"))
	UCameraComponent* FirstPersonCamera;

	// -------------------------------------------------------------------------
	// Input (created programmatically -- no Blueprint required)
	// -------------------------------------------------------------------------

	UInputMappingContext* DefaultMappingContext;
	UInputAction* JumpAction;
	UInputAction* MoveAction;
	UInputAction* LookAction;
	UInputAction* SprintAction;
	UInputAction* CrouchAction;
	UInputAction* WalkAction;

	// -------------------------------------------------------------------------
	// Movement
	// -------------------------------------------------------------------------

	// Seeded from the historical Blueprint runtime baseline (RunSpeeds[0]=500).
	float WalkSpeed = 200.0f;
	float RunSpeed = 500.0f;
	float SprintSpeed = 700.0f;
	float CrouchSpeed = 225.0f;

	bool bIsSprinting = false;
	bool bIsWalking = false;
	bool bFlightBoostActive = false;
	float FlightBoostRestoreMaxFlySpeed = 0.0f;
	float FlightBoostRestoreMaxAcceleration = 0.0f;
	float FlightBoostRestoreBrakingDeceleration = 0.0f;
	double LastWalkToggleTime = 0.0;
	bool bMovementSpeedBound = false;

public:
	ADefinitionCharacter();

	virtual EProjectMovementGait GetMovementGait() const override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

	// IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	// IGameplayTagAssetInterface
	// Today: forwards to ASC. Later: may aggregate ASC + quest + trust + faction tags
	// without any change to consumers (e.g. ProjectDialogue).
	virtual void GetOwnedGameplayTags(FGameplayTagContainer& TagContainer) const override;

	FORCEINLINE UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }

#if WITH_DEV_AUTOMATION_TESTS
	uint64 LastStanceSweepHitFrame = 0;
#endif

protected:
	virtual void BeginPlay() override;
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void NotifyControllerChanged() override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void PawnClientRestart() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode) override;

private:
	// Input
	void CreateInputAssets();
	void RemoveDefaultInputMappingContext();
	void HandleJumpStarted();
	void HandleJumpTriggered();
	void HandleJumpCompleted();
	void HandleCrouchStarted();
	void HandleCrouchTriggered();
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void StartSprint();
	void StopSprint();
	void ToggleWalk();
	void RefreshMovementSpeed();
	void ApplyFlightBoost(bool bEnable);
	float GetMovementSpeedMultiplier() const;
	void BindMovementSpeedAttribute();
	void UnbindMovementSpeedAttribute();
	void OnMovementSpeedMultiplierChanged(const FOnAttributeChangeData& Data);
	void UpdateRotationPolicy();

	// GAS
	void GiveStartupAbilitySets();
	void RevokeStartupAbilitySets();

	// Assembly lifecycle (via ProjectCore interfaces)
	void BindAssemblyView();
	void OnAssemblyStateChanged(EAssemblyState NewState);
	void ApplyViewConfig();

	// Keep the authored standing reference independent of the current capsule.
	FVector StandingViewOffset = FVector::ZeroVector;
	FVector FittedViewOffset = FVector::ZeroVector;
	float ViewHalfHeight = 0.f;
	float EyeTravelSpeed = 0.f;
	float EyeHeight = 0.f;
	float NearPlaneScale = 1.f;

	UFUNCTION()
	void UpdateStanceView(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);

	/** Cached lifecycle provider for delegate unbinding. */
	TWeakObjectPtr<UActorComponent> CachedAssemblyComponent;
	FDelegateHandle AssemblyStateHandle;

	/** Cached data source (may be separate from lifecycle provider). */
	TWeakObjectPtr<UActorComponent> CachedDataSourceComponent;
};
