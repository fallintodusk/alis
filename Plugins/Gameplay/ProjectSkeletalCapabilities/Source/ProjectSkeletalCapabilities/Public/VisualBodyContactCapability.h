// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "UObject/PrimaryAssetId.h"
#include "Interfaces/AssemblyTypes.h"
#include "VisualContactProfile.h"
#include "VisualBodyContactCapability.generated.h"

class USkeletalMeshComponent;
class UProjectVisualBodyMeshComponent;

/** Definition opt-in for environmental contact on published character poses. */
UCLASS(ClassGroup = (ProjectCapabilities), meta = (BlueprintSpawnableComponent))
class PROJECTSKELETALCAPABILITIES_API UVisualBodyContactCapability : public UActorComponent
{
	GENERATED_BODY()

public:
	UVisualBodyContactCapability();

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

#if WITH_DEV_AUTOMATION_TESTS
	void BeginContactProfile(bool bCaptureStages = false)
	{
		ContactProfile = MakeUnique<FProjectContactProfile>();
		if (bCaptureStages) ContactProfile->Stages.Emplace();
	}
	const FProjectContactStages* WorldStages(uint64 Frame) const
	{
		if (!ContactProfile || !ContactProfile->Stages.IsSet()) return nullptr;
		const auto& Stages = ContactProfile->Stages.GetValue();
		return Stages.Frame == Frame ? &Stages : nullptr;
	}
	bool HasUnresolvedWorldContact(uint64 Frame) const
	{
		return ContactProfile && ContactProfile->World.LastUnresolvedFrame == Frame;
	}
	bool HasUnresolvedOwnerContact(uint64 Frame) const
	{
		return ContactProfile && ContactProfile->Owner.LastUnresolvedFrame == Frame;
	}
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
	friend class FProjectVisualShoeTest;
	struct FShoe
	{
		struct FPart
		{
			FVector Center{}, Extent{};
			FQuat Orientation = FQuat::Identity;
		};
		FPart Part[2];
		int32 Hip = INDEX_NONE, Knee = INDEX_NONE, Ankle = INDEX_NONE, Toe = INDEX_NONE;
		TOptional<FVector> Anchor;
		bool bReleasing = false;
	};
	TWeakObjectPtr<USkeletalMesh> ShoeMesh;
	FShoe Shoes[2];
	bool bHaveShoes = false;
	void ApplyBodyContact(USkeletalMeshComponent& Mesh, TArray<FTransform>& Pose,
		const USkeletalMeshComponent* Source);
	bool BuildShoes(const USkeletalMesh& Mesh);
	void FitShoes(USkeletalMeshComponent& Mesh, TArray<FTransform>& Pose);
	friend class FProjectVisualBlockerFilterTest;
#if WITH_DEV_AUTOMATION_TESTS
	TUniquePtr<FProjectContactProfile> ContactProfile;
#endif

	void OnAssemblyStateChanged(EAssemblyState State);
	void AdjustWorldPose(USkeletalMeshComponent& Mesh, TArray<FTransform>& Pose);
	void AdjustOwnerPose(USkeletalMeshComponent& Mesh, TArray<FTransform>& Pose);

	TWeakObjectPtr<UActorComponent> Provider;
	FDelegateHandle StateChanged;
	TWeakObjectPtr<UProjectVisualBodyMeshComponent> WorldBody;
	TWeakObjectPtr<UProjectVisualBodyMeshComponent> LocalBody;
};
