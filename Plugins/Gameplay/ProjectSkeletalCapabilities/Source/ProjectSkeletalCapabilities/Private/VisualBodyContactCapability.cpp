// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "VisualBodyContactCapability.h"
#include "Interfaces/IAssemblyCapability.h"
#include "ProjectSkeletalCapabilitiesModule.h"
#include "ProjectVisualBodyMeshComponent.h"
#include "GameFramework/Character.h"

UVisualBodyContactCapability::UVisualBodyContactCapability()
{
	PrimaryComponentTick.bCanEverTick = false;
	bAutoActivate = false;
}

FPrimaryAssetId UVisualBodyContactCapability::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(FPrimaryAssetType(TEXT("CapabilityComponent")), FName(TEXT("VisualBodyContact")));
}

void UVisualBodyContactCapability::BeginPlay()
{
	Super::BeginPlay();
	auto* Character = Cast<ACharacter>(GetOwner());
	if (!Character || Character->GetNetMode() == NM_DedicatedServer) return;

	Provider = Character->FindComponentByInterface(UAssemblyCapability::StaticClass());
	if (auto* Assembly = Cast<IAssemblyCapability>(Provider.Get()))
	{
		StateChanged = Assembly->AddAssemblyStateChanged(
			FOnAssemblyStateChangedNative::FDelegate::CreateUObject(this, &ThisClass::OnAssemblyStateChanged));
		OnAssemblyStateChanged(Assembly->GetCurrentAssemblyState());
	}
	else
	{
		UE_LOG(LogProjectSkeletalCapabilities, Error, TEXT("VisualBodyContact requires skeletal assembly on %s"), *GetNameSafe(Character));
	}
}

void UVisualBodyContactCapability::EndPlay(EEndPlayReason::Type Reason)
{
	if (auto* Assembly = Cast<IAssemblyCapability>(Provider.Get()))
		Assembly->RemoveAssemblyStateChanged(StateChanged);
	OnAssemblyStateChanged(EAssemblyState::TearingDown);
	Super::EndPlay(Reason);
}

void UVisualBodyContactCapability::OnAssemblyStateChanged(EAssemblyState State)
{
	for (auto* Mesh : {WorldBody.Get(), LocalBody.Get()})
		if (Mesh && Mesh->AdjustPose.IsBoundToObject(this)) Mesh->AdjustPose.Unbind();
	WorldBody.Reset();
	ShoeMesh.Reset();
	bHaveShoes = false;
	LocalBody.Reset();
	if (State != EAssemblyState::Ready) return;

	auto* World = GetOwner()->FindComponentByTag<UProjectVisualBodyMeshComponent>(TEXT("AssemblyRole=WorldBody"));
	auto* Local = GetOwner()->FindComponentByTag<UProjectVisualBodyMeshComponent>(TEXT("AssemblyRole=LocalBody"));
	if (!World || World->AdjustPose.IsBound() || (Local && Local->AdjustPose.IsBound()))
	{
		UE_LOG(LogProjectSkeletalCapabilities, Error, TEXT("Missing world body or conflicting pose writer on %s"), *GetNameSafe(GetOwner()));
		return;
	}
	WorldBody = World;
	World->AdjustPose.BindUObject(this, &ThisClass::AdjustWorldPose);
	if (Local)
	{
		LocalBody = Local;
		Local->AdjustPose.BindUObject(this, &ThisClass::AdjustOwnerPose);
	}
}
