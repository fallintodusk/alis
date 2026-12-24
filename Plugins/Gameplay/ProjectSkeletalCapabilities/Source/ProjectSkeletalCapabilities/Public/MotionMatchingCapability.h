// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "UObject/PrimaryAssetId.h"
#include "MotionMatchingCapability.generated.h"

class UAnimInstance;
class USkeletalMesh;

// Publishes the character snapshot from the primary animation update.
UCLASS(ClassGroup = (ProjectCapabilities), meta = (BlueprintSpawnableComponent))
class PROJECTSKELETALCAPABILITIES_API UMotionMatchingCapability : public UActorComponent
{
	GENERATED_BODY()

public:
	UMotionMatchingCapability();

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	UFUNCTION(BlueprintCallable, Category = "Motion Matching", meta = (DefaultToSelf = "Primary"))
	static void PublishMotionInputs(UAnimInstance* Primary);

private:
	void UpdateInputs(UAnimInstance* Primary);

	friend class FProjectMotionBridgeTest;
	static bool ConfigureFootPlacement(UAnimInstance& Primary, const USkeletalMesh& Mesh, const FVector& Scale);
	struct FGraphFields
	{
		FStructProperty* Properties = nullptr;
		FStructProperty* OffsetRoot = nullptr;
		FBoolProperty* ThreadSafe = nullptr;
		FByteProperty *Mode = nullptr, *Stance = nullptr, *Rotation = nullptr, *Gait = nullptr;
		FStructProperty *Transform = nullptr, *Velocity = nullptr, *Acceleration = nullptr;
		FNumericProperty *MaxAcceleration = nullptr, *MaxDeceleration = nullptr;
		FStructProperty *Orientation = nullptr, *Aim = nullptr, *LandVelocity = nullptr, *Floor = nullptr;
		FBoolProperty* Landed = nullptr;
		FStructProperty* Input = nullptr;
		FBoolProperty *Sprint = nullptr, *Walk = nullptr, *Strafe = nullptr, *WantsAim = nullptr, *Crouch = nullptr;

		uint8 OnGround, InAir, Stand, CrouchPose, StrafeMode, WalkGait, RunGait, SprintGait;
		static bool Resolve(const FByteProperty* Field, const TCHAR* Name, uint8& Value);
		bool Bind(UClass* Primary);
		void LimitTurnLag(UAnimInstance& Primary, const FQuat& Current) const;
	};

	FGraphFields Fields;
	TWeakObjectPtr<UAnimInstance> CachedPrimary;
	TWeakObjectPtr<USkeletalMesh> CachedDriver;
	FVector CachedScale = FVector::ZeroVector;
	bool bBound = false;
	FVector PreviousFallVelocity = FVector::ZeroVector;
};
