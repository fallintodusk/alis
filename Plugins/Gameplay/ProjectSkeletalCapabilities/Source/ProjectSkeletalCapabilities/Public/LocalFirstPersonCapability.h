// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "UObject/PrimaryAssetId.h"
#include "Interfaces/AssemblyTypes.h"
#include "VisualContactProfile.h"
#include "LocalFirstPersonCapability.generated.h"

class USkeletalMeshComponent;
class ULocalBodyAnimInstance;

/** Binds the world head on assembly readiness and the owner pose on possession. */
UCLASS(ClassGroup = (ProjectCapabilities), meta = (BlueprintSpawnableComponent))
class PROJECTSKELETALCAPABILITIES_API ULocalFirstPersonCapability : public UActorComponent
{
	GENERATED_BODY()

public:
	ULocalFirstPersonCapability();

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

#if WITH_DEV_AUTOMATION_TESTS
	void BeginContactProfile() { ContactProfile = MakeUnique<FProjectContactProfile>(); }
	FProjectContactProfile EndContactProfile()
	{
		auto Captured = MoveTemp(ContactProfile);
		return Captured ? *Captured : FProjectContactProfile{};
	}
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
	TUniquePtr<FProjectContactProfile> ContactProfile;
#endif

	// Discover meshes by role tags
	void DiscoverMeshes();

	void BindPresentation();
	void ReleaseLocalPose();
	void AdjustVisualPose(USkeletalMeshComponent& Mesh, TArray<FTransform>& Pose);
	void ReleaseWorldPose();

	UFUNCTION()
	void OnControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

	UFUNCTION()
	void OnRestarted(APawn* Pawn);

	// Assembly state callback
	void OnAssemblyStateChanged(EAssemblyState NewState);

	// Comma-separated bone names to hide on LocalBody (e.g. "head,neck_01")
	UPROPERTY(EditAnywhere, Category = "FirstPerson")
	FString HiddenBones;

	// Discovered mesh references
	TWeakObjectPtr<USkeletalMeshComponent> LocalBodyMesh;
	TWeakObjectPtr<USkeletalMeshComponent> WorldBodyMesh;
	TWeakObjectPtr<USkeletalMeshComponent> HeadMesh;
	bool bInstalledAnim = false;
	bool bExtendedBounds = false;
	bool bOwnsTickDependency = false;

	// Assembly lifecycle binding
	TWeakObjectPtr<UActorComponent> CachedAssemblyComponent;
	FDelegateHandle AssemblyStateHandle;

	bool bReady = false;
};
