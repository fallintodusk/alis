// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "LocalFirstPersonCapability.h"
#include "ProjectVisualBodyMeshComponent.h"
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

	// Find assembly provider and bind to state delegate
	TArray<UActorComponent*> Components;
	Owner->GetComponents(Components);

	IAssemblyCapability* AssemblyProvider = nullptr;
	for (UActorComponent* Comp : Components)
	{
		if (Comp == this)
		{
			continue;
		}

		AssemblyProvider = Cast<IAssemblyCapability>(Comp);
		if (AssemblyProvider)
		{
			CachedAssemblyComponent = Comp;
			break;
		}
	}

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
		BindPresentation();
	}
	else
	{
		ReleaseLocalPose();
		ReleaseWorldPose();
	}
}

void ULocalFirstPersonCapability::OnControllerChanged(APawn*, AController*, AController*)
{
	BindPresentation();
}

void ULocalFirstPersonCapability::OnRestarted(APawn*)
{
	BindPresentation();
}

void ULocalFirstPersonCapability::ReleaseWorldPose()
{
	if (auto* Mesh = Cast<UProjectVisualBodyMeshComponent>(WorldBodyMesh.Get()))
	{
		if (Mesh->AdjustPose.IsBoundToObject(this)) Mesh->AdjustPose.Unbind();
	}
	if (HeadMesh.IsValid() && HeadMesh->LeaderPoseComponent.Get() == WorldBodyMesh.Get())
	{
		HeadMesh->SetLeaderPoseComponent(nullptr);
	}
}

void ULocalFirstPersonCapability::ReleaseLocalPose()
{
	if (LocalBodyMesh.IsValid())
	{
		if (auto* Mesh = Cast<UProjectVisualBodyMeshComponent>(LocalBodyMesh.Get()))
		{
			if (Mesh->AdjustPose.IsBoundToObject(this)) Mesh->AdjustPose.Unbind();
		}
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

static const FString RoleTagPrefix(TEXT("AssemblyRole="));

static USkeletalMeshComponent* FindMeshByRole(AActor* Actor, const FString& RoleName)
{
	TArray<USkeletalMeshComponent*> SkeletalComps;
	Actor->GetComponents<USkeletalMeshComponent>(SkeletalComps);

	const FString WantedTag = RoleTagPrefix + RoleName;
	for (USkeletalMeshComponent* SKC : SkeletalComps)
	{
		for (const FName& Tag : SKC->ComponentTags)
		{
			if (Tag.ToString() == WantedTag)
			{
				return SKC;
			}
		}
	}
	return nullptr;
}

void ULocalFirstPersonCapability::DiscoverMeshes()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	auto* Local = FindMeshByRole(Owner, TEXT("LocalBody"));
	auto* World = FindMeshByRole(Owner, TEXT("WorldBody"));
	auto* Head = FindMeshByRole(Owner, TEXT("Head"));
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

void ULocalFirstPersonCapability::BindPresentation()
{
	if (!bReady || !GetOwner() || GetOwner()->GetNetMode() == NM_DedicatedServer) return;

	DiscoverMeshes();
	auto* WorldBody = WorldBodyMesh.Get();
	if (auto* Visual = Cast<UProjectVisualBodyMeshComponent>(WorldBody))
	{
		Visual->AdjustPose.BindUObject(this, &ULocalFirstPersonCapability::AdjustVisualPose);
	}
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
		if (auto* Visual = Cast<UProjectVisualBodyMeshComponent>(LB))
		{
			Visual->AdjustPose.BindUObject(this, &ULocalFirstPersonCapability::AdjustVisualPose);
		}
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
