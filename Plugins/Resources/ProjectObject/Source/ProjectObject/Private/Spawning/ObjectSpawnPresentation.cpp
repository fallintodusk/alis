// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Spawning/ObjectSpawnInternal.h"

#include "Animation/AnimClassInterface.h"
#include "Animation/AnimInstance.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Data/ObjectCapabilityPropertyResolver.h"
#include "Data/ObjectDefinition.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "GameFramework/Character.h"
#include "Interfaces/IAssemblyCapability.h"
#include "Materials/MaterialInterface.h"

namespace ProjectObjectSpawn
{
bool IsPresentationCapability(FName Type)
{
	return Type == TEXT("SkeletalAssembly") || Type == TEXT("MotionMatching")
		|| Type == TEXT("VisualBodyContact") || Type == TEXT("LocalFirstPerson");
}

static bool ValidatePresentation(const UObjectDefinition& Def, FText& Error)
{
	auto Reject = [&](FName Id, const FString& Reason)
	{
		Error = FText::FromString(FString::Printf(TEXT("%s: %s"), *Id.ToString(), *Reason));
		return false;
	};
	TSet<FName> Layers;
	bool bDriver = false;
	for (const auto& Entry : Def.Meshes)
	{
		if (Entry.Role.IsNone() || Entry.Visibility.IsNone()) continue;
		if (Entry.Id.IsNone() || Layers.Contains(Entry.Id) || (!Entry.Parent.IsNone() && !Layers.Contains(Entry.Parent)))
			return Reject(Entry.Id, TEXT("Missing parent or duplicate layer"));
		Layers.Add(Entry.Id);
		// An unset skeletal asset is a runtime-populated slot. An unresolved
		// explicit path must never acquire those semantics.
		UObject* Asset = Entry.Asset.LoadSynchronous();
		const auto* Mesh = Cast<USkeletalMesh>(Asset);
		const bool bEmptySlot = Entry.Asset.IsNull() && Entry.Kind == TEXT("SkeletalMesh");
		const bool bSkeletal = (Mesh && (Entry.Kind.IsNone() || Entry.Kind == TEXT("SkeletalMesh"))) || bEmptySlot;
		const bool bStatic = Cast<UStaticMesh>(Asset) && (Entry.Kind.IsNone() || Entry.Kind == TEXT("StaticMesh"));
		const bool bGroom = Cast<UGroomAsset>(Asset) && Entry.Kind == TEXT("Groom");
		if ((!bSkeletal && !bStatic && !bGroom) || Entry.Physics.IsValid() ||
			(!Entry.BindingAsset.IsNull() && !Cast<UGroomBindingAsset>(Entry.BindingAsset.LoadSynchronous())))
			return Reject(Entry.Id, TEXT("Invalid presentation mesh ") + Entry.Asset.ToString());
		if (Entry.Role == TEXT("DriverBody"))
		{
			if (bDriver || !bSkeletal || !Entry.Parent.IsNone() || Entry.Visibility != TEXT("Hidden"))
				return Reject(Entry.Id, TEXT("Expected one hidden driver at the root"));
			bDriver = true;
		}
		if (!Entry.AnimClass.IsNull())
		{
			UClass* Anim = Entry.AnimClass.LoadSynchronous();
			if (!bSkeletal || !Anim || !Anim->IsChildOf(UAnimInstance::StaticClass()) || Anim->HasAnyClassFlags(CLASS_Abstract))
				return Reject(Entry.Id, TEXT("Invalid animation class ") + Entry.AnimClass.ToString());
			if (auto* Interface = IAnimClassInterface::GetFromClass(Anim); Mesh && Interface)
			{
				const auto* Skeleton = Interface->GetTargetSkeleton();
				if (!Skeleton || !Skeleton->IsCompatibleMesh(Mesh, false))
					return Reject(Entry.Id, TEXT("Incompatible animation skeleton"));
			}
		}
		for (const auto& Material : Entry.Materials)
		{
			if (!Material.IsNull() && !Material.LoadSynchronous()) return Reject(Entry.Id, Material.ToString());
		}
	}

	TSet<FName> Providers;
	for (const auto& Entry : Def.Capabilities)
	{
		if (!IsPresentationCapability(Entry.Type)) continue;
		if (Providers.Contains(Entry.Type) || Entry.Scope.Num() != 1 || Entry.Scope[0] != TEXT("actor"))
			return Reject(Entry.Type, TEXT("Presentation requires a single actor provider"));
		Providers.Add(Entry.Type);
		FString Reason;
		TArray<FTopLevelAssetPath> Dependencies;
		if (!ProjectObjectCapabilityProperties::ValidateEntry(Entry, Reason)
			|| !ProjectObjectCapabilityProperties::CollectSoftReferences(Entry, Dependencies, Reason))
			return Reject(Entry.Type, Reason);
		for (const auto& Path : Dependencies)
		{
			UObject* Loaded = FSoftObjectPath(Path).TryLoad();
			const UClass* Anim = Cast<UClass>(Loaded);
			if (!Loaded || (Entry.Type == TEXT("MotionMatching") && (!Anim || !Anim->IsChildOf(UAnimInstance::StaticClass()))))
				return Reject(Entry.Type, TEXT("Invalid presentation dependency ") + Path.ToString());
		}
	}
	if (!bDriver) return Reject(Def.ObjectId, TEXT("Missing driver"));
	if (!Providers.Contains(TEXT("SkeletalAssembly"))) return Reject(Def.ObjectId, TEXT("Missing assembly provider"));
	return true;
}

bool ApplyComponents(AActor* Actor, const UObjectDefinition* Def, EComponents Mode, FText* OutError)
{
	if (Mode == EComponents::All) return BuildComponents(Actor, Def, Mode, OutError);
	FText LocalError;
	FText& Error = OutError ? *OutError : LocalError;
	auto* Character = Cast<ACharacter>(Actor);
	auto* Driver = Character ? Character->GetMesh() : nullptr;
	if (!Driver || !Def || Character->FindComponentByInterface<IAssemblyCapability>() ||
		Driver->GetSkeletalMeshAsset() || Driver->GetAnimClass() || Driver->GetAnimInstance() ||
		Driver->GetPostProcessInstance() || Driver->GetPostProcessAnimBPClassToBeUsed() || Driver->HasOverrideMaterials())
	{
		Error = FText::FromString(TEXT("Character requires an unassembled driver"));
		return false;
	}
	if (!ValidatePresentation(*Def, Error)) return false;

	// CMC owns CharacterMesh0 and its network smoothing. Only the hidden
	// driver may reuse it. All other presentation layers are new components.
	const auto Tags = Driver->ComponentTags;
	const auto Transform = Driver->GetRelativeTransform();
	auto* Parent = Driver->GetAttachParent();
	const FName Socket = Driver->GetAttachSocketName();
	const auto Tick = Driver->VisibilityBasedAnimTickOption;
	const auto Animation = Driver->GetAnimationMode();
	const auto Mobility = Driver->Mobility;
	const bool bHidden = Driver->bHiddenInGame, bShadow = Driver->CastShadow;
	TInlineComponentArray<UActorComponent*> Before(Character);
	if (BuildComponents(Actor, Def, Mode, &Error))
	{
		Driver->SetCollisionProfileName(TEXT("NoCollision"));
		return true;
	}

	TInlineComponentArray<UActorComponent*> After(Character);
	for (auto* Component : After)
	{
		if (IsValid(Component) && !Before.Contains(Component)) Component->DestroyComponent();
	}
	Driver->SetOverridePostProcessAnimBP(nullptr, false);
	Driver->SetAnimInstanceClass(nullptr);
	Driver->SetSkeletalMesh(nullptr);
	// UE skips post-process instance cleanup in InitializeAnimScriptInstance
	// when there is no asset. SetSkeletalMesh has drained parallel evaluation.
	if (auto* Post = Driver->GetPostProcessInstance())
	{
		Post->UninitializeAnimation();
		Driver->PostProcessAnimInstance = nullptr;
	}
	Driver->SetAnimationMode(Animation);
	Driver->EmptyOverrideMaterials();
	Driver->ComponentTags = Tags;
	Driver->VisibilityBasedAnimTickOption = Tick;
	Driver->SetHiddenInGame(bHidden);
	Driver->SetCastShadow(bShadow);
	Driver->SetMobility(Mobility);
	if (Parent) Driver->AttachToComponent(Parent, FAttachmentTransformRules::KeepRelativeTransform, Socket);
	else Driver->DetachFromComponent(FDetachmentTransformRules::KeepRelativeTransform);
	Driver->SetRelativeTransform(Transform);
	return false;
}
}
