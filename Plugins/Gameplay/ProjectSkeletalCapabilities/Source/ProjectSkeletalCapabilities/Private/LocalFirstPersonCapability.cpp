// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "LocalFirstPersonCapability.h"
#include "ProjectSkeletalCapabilitiesModule.h"

#include "Interfaces/IAssemblyCapability.h"
#include "LocalBodyAnimInstance.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"

ULocalFirstPersonCapability::ULocalFirstPersonCapability()
{
	PrimaryComponentTick.bCanEverTick = false;
	bAutoActivate = false;
}

FPrimaryAssetId ULocalFirstPersonCapability::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(
		FPrimaryAssetType(TEXT("CapabilityComponent")),
		FName(TEXT("LocalFirstPerson")));
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

void ULocalFirstPersonCapability::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	auto* Provider = Owner->FindComponentByInterface(UAssemblyCapability::StaticClass());
	auto* AssemblyProvider = Cast<IAssemblyCapability>(Provider);
	CachedAssemblyComponent = Provider;

	if (APawn* Pawn = Cast<APawn>(Owner))
	{
		Pawn->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &ULocalFirstPersonCapability::OnControllerChanged);
		Pawn->ReceiveRestartedDelegate.AddUniqueDynamic(this, &ULocalFirstPersonCapability::OnRestarted);
	}
	if (AssemblyProvider)
	{
		AssemblyStateHandle = AssemblyProvider->AddAssemblyStateChanged(
			FOnAssemblyStateChangedNative::FDelegate::CreateUObject(
				this, &ULocalFirstPersonCapability::OnAssemblyStateChanged));
	}
	OnAssemblyStateChanged(AssemblyProvider ? AssemblyProvider->GetCurrentAssemblyState() : EAssemblyState::Ready);
}

void ULocalFirstPersonCapability::EndPlay(EEndPlayReason::Type EndPlayReason)
{
	if (APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		Pawn->ReceiveControllerChangedDelegate.RemoveDynamic(this, &ULocalFirstPersonCapability::OnControllerChanged);
		Pawn->ReceiveRestartedDelegate.RemoveDynamic(this, &ULocalFirstPersonCapability::OnRestarted);
	}
	OnAssemblyStateChanged(EAssemblyState::TearingDown);
	if (CachedAssemblyComponent.IsValid())
	{
		if (IAssemblyCapability* Asm = Cast<IAssemblyCapability>(CachedAssemblyComponent.Get()))
		{
			Asm->RemoveAssemblyStateChanged(AssemblyStateHandle);
		}
	}
	AssemblyStateHandle.Reset();

	Super::EndPlay(EndPlayReason);
}

// ---------------------------------------------------------------------------
// Assembly state callback
// ---------------------------------------------------------------------------

void ULocalFirstPersonCapability::OnAssemblyStateChanged(EAssemblyState NewState)
{
	bReady = NewState == EAssemblyState::Ready;
	if (bReady)
	{
		BindWorldPresentation();
		RefreshOwnerPresentation();
	}
	else
	{
		ReleaseLocalPose();
		ReleaseWorldPose();
	}
}

void ULocalFirstPersonCapability::OnControllerChanged(APawn*, AController*, AController*)
{
	RefreshOwnerPresentation();
}

void ULocalFirstPersonCapability::OnRestarted(APawn*)
{
	RefreshOwnerPresentation();
}

void ULocalFirstPersonCapability::ReleaseWorldPose()
{
	if (HeadMesh.IsValid() && HeadMesh->LeaderPoseComponent.Get() == WorldBodyMesh.Get())
	{
		HeadMesh->SetLeaderPoseComponent(nullptr);
	}
}

void ULocalFirstPersonCapability::ReleaseLocalPose()
{
	if (LocalBodyMesh.IsValid())
	{
		if (bExtendedBounds)
		{
			LocalBodyMesh->bIncludeComponentLocationIntoBounds = false;
		}
		if (bOwnsTickDependency && WorldBodyMesh.IsValid())
		{
			LocalBodyMesh->RemoveTickPrerequisiteComponent(WorldBodyMesh.Get());
		}
		if (bInstalledAnim && LocalBodyMesh->GetAnimClass() == ULocalBodyAnimInstance::StaticClass())
		{
			LocalBodyMesh->SetAnimInstanceClass(nullptr);
		}
	}
	bExtendedBounds = false;
	bOwnsTickDependency = false;
	bInstalledAnim = false;
}

// ---------------------------------------------------------------------------
// Mesh discovery
// ---------------------------------------------------------------------------

void ULocalFirstPersonCapability::DiscoverMeshes()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	auto* Local = Owner->FindComponentByTag<USkeletalMeshComponent>(TEXT("AssemblyRole=LocalBody"));
	auto* World = Owner->FindComponentByTag<USkeletalMeshComponent>(TEXT("AssemblyRole=WorldBody"));
	auto* Head = Owner->FindComponentByTag<USkeletalMeshComponent>(TEXT("AssemblyRole=Head"));
	if (LocalBodyMesh.Get() != Local || WorldBodyMesh.Get() != World)
	{
		ReleaseLocalPose();
	}
	if (WorldBodyMesh.Get() != World || HeadMesh.Get() != Head)
	{
		ReleaseWorldPose();
	}
	LocalBodyMesh = Local;
	WorldBodyMesh = World;
	HeadMesh = Head;

	UE_LOG(LogProjectSkeletalCapabilities, Log,
		TEXT("[LocalFirstPerson] Discovered on '%s': LocalBody=%s WorldBody=%s Head=%s"),
		*GetNameSafe(Owner),
		LocalBodyMesh.IsValid() ? TEXT("yes") : TEXT("no"),
		WorldBodyMesh.IsValid() ? TEXT("yes") : TEXT("no"),
		HeadMesh.IsValid() ? TEXT("yes") : TEXT("no"));
}

// ---------------------------------------------------------------------------
// Visibility application
// ---------------------------------------------------------------------------

void ULocalFirstPersonCapability::BindWorldPresentation()
{
	if (!bReady || !GetOwner() || GetOwner()->GetNetMode() == NM_DedicatedServer) return;

	DiscoverMeshes();
	auto* WorldBody = WorldBodyMesh.Get();
	if (auto* Head = HeadMesh.Get())
	{
		if (Head->LeaderPoseComponent.Get() != WorldBody)
		{
			Head->SetLeaderPoseComponent(WorldBody);
		}
		TArray<USceneComponent*> Children;
		Head->GetChildrenComponents(true, Children);
		for (auto* Child : Children)
		{
			if (auto* Primitive = Cast<UPrimitiveComponent>(Child))
			{
				Primitive->SetOwnerNoSee(true);
				Primitive->SetCastHiddenShadow(true);
			}
		}
	}
}

void ULocalFirstPersonCapability::RefreshOwnerPresentation()
{
	if (!bReady || !GetOwner() || GetOwner()->GetNetMode() == NM_DedicatedServer) return;
	auto* WorldBody = WorldBodyMesh.Get();
	const auto* Pawn = Cast<APawn>(GetOwner());
	if (!WorldBody || !WorldBody->GetSkeletalMeshAsset() || !Pawn || !Pawn->IsLocallyControlled()
		|| !Pawn->IsPlayerControlled())
	{
		ReleaseLocalPose();
		return;
	}

	// LocalBody owns the player-visible fixed mesh and its CopyPose animation.
	auto HideBonesOnMesh = [this](USkeletalMeshComponent* Mesh)
	{
		if (!Mesh || HiddenBones.IsEmpty())
		{
			return;
		}

		TArray<FString> BoneNames;
		HiddenBones.ParseIntoArray(BoneNames, TEXT(","));
		for (const FString& BoneName : BoneNames)
		{
			const FName Bone(*BoneName.TrimStartAndEnd());
			Mesh->HideBoneByName(Bone, PBO_None);
		}
	};

	if (USkeletalMeshComponent* LB = LocalBodyMesh.Get())
	{
		// CopyPose snapshots a sibling before evaluation starts.
		const FTickPrerequisite Dependency(WorldBody, WorldBody->PrimaryComponentTick);
		if (!LB->PrimaryComponentTick.GetPrerequisites().Contains(Dependency))
		{
			LB->AddTickPrerequisiteComponent(WorldBody);
			bOwnsTickDependency = true;
		}
		// Root motion can put the asset bounds entirely behind the owner's view.
		if (!LB->bIncludeComponentLocationIntoBounds)
		{
			LB->bIncludeComponentLocationIntoBounds = true;
			bExtendedBounds = true;
		}
		HideBonesOnMesh(LB);
		if (LB->LeaderPoseComponent.IsValid())
		{
			LB->SetLeaderPoseComponent(nullptr);
		}

		if (LB->GetSkeletalMeshAsset())
		{
			UAnimInstance* Anim = LB->GetAnimInstance();
			if (!Anim || !Anim->IsA(ULocalBodyAnimInstance::StaticClass()))
			{
				LB->SetAnimInstanceClass(ULocalBodyAnimInstance::StaticClass());
				bInstalledAnim = true;

				UE_LOG(LogProjectSkeletalCapabilities, Log,
					TEXT("[LocalFirstPerson] Installed LocalBodyAnimInstance on '%s'"),
					*GetNameSafe(LB));
			}
		}
	}
}
