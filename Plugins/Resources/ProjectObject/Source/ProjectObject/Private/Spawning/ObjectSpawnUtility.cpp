// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "Spawning/ObjectSpawnUtility.h"
#include "Spawning/ObjectSpawnInternal.h"
#include "Data/ObjectCapabilityPropertyResolver.h"
#include "Data/ObjectDefinition.h"
#include "Data/LootProfileDefinition.h"
#include "Template/Interactable/InteractableActor.h"
#include "ObjectDefinitionHostHelpers.h"
#include "ProjectObjectModule.h"
#include "CapabilityRegistry.h"
#include "ProjectVisualBodyMeshComponent.h"
#include "Interfaces/IAssemblyCapability.h"
#include "Interfaces/IAssemblyViewConfigSource.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GroomComponent.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "Components/SceneComponent.h"
#include "GameplayTagContainer.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "Interfaces/IInteractableTarget.h"
#include "Types/WorldContainerKey.h"
#include "UObject/SoftObjectPtr.h"
#include "Engine/AssetManager.h"
#include "GameFramework/Character.h"

namespace
{
	static const FName NAME_DefaultObjectAttachRootTag(TEXT("ObjectAttachRoot"));

	// Null-safe error setter with logging
	void SetError(FText* OutError, const FText& Msg)
	{
		if (OutError)
		{
			*OutError = Msg;
		}
		UE_LOG(LogProjectObject, Error, TEXT("ObjectSpawn: %s"), *Msg.ToString());
	}

	bool ValidateSpawnClass(UClass* ActorClass, FString& OutReason)
	{
		if (!ActorClass)
		{
			OutReason = TEXT("Class is null");
			return false;
		}

		if (!ActorClass->IsChildOf(AActor::StaticClass()))
		{
			OutReason = TEXT("Class is not an AActor");
			return false;
		}

		if (ActorClass->HasAnyClassFlags(CLASS_Abstract))
		{
			OutReason = TEXT("Class is abstract");
			return false;
		}

		if (ActorClass->HasAnyClassFlags(CLASS_NotPlaceable))
		{
			OutReason = TEXT("Class is not placeable");
			return false;
		}

		if (ActorClass->HasAnyClassFlags(CLASS_Deprecated))
		{
			OutReason = TEXT("Class is deprecated");
			return false;
		}

		if (ActorClass->IsChildOf(AController::StaticClass()))
		{
			OutReason = TEXT("Controller-derived classes are forbidden");
			return false;
		}

		if (ActorClass->IsChildOf(AWorldSettings::StaticClass()))
		{
			OutReason = TEXT("WorldSettings-derived classes are forbidden");
			return false;
		}

		if (ActorClass->IsChildOf(AGameModeBase::StaticClass()))
		{
			OutReason = TEXT("GameMode-derived classes are forbidden");
			return false;
		}

		return true;
	}

	USceneComponent* ResolveDefinitionAttachRoot(AActor* Actor, const UObjectDefinition* Def)
	{
		if (!Actor)
		{
			return nullptr;
		}

		// Definition-specific override tag has highest priority
		const FName AttachTag = (Def && !Def->AttachToComponentTag.IsNone())
			? Def->AttachToComponentTag
			: NAME_DefaultObjectAttachRootTag;

		if (!AttachTag.IsNone())
		{
			TInlineComponentArray<USceneComponent*> SceneComponents(Actor);
			for (USceneComponent* SceneComp : SceneComponents)
			{
				if (SceneComp && SceneComp->ComponentHasTag(AttachTag))
				{
					return SceneComp;
				}
			}

			// If definition requested explicit tag and it's not found, emit warning and continue to root.
			if (Def && !Def->AttachToComponentTag.IsNone())
			{
				UE_LOG(LogProjectObject, Warning,
					TEXT("ObjectSpawn: attachToComponentTag '%s' not found on actor class '%s' for '%s'. Falling back to root."),
					*Def->AttachToComponentTag.ToString(),
					*GetNameSafe(Actor->GetClass()),
					*Def->ObjectId.ToString());
			}
		}

		if (USceneComponent* Root = Actor->GetRootComponent())
		{
			return Root;
		}

		// Root is missing - create a simple scene root as fallback.
		USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
		Actor->SetRootComponent(Root);
		Actor->AddInstanceComponent(Root);
		Root->RegisterComponent();
		return Root;
	}

	FName MakeDefinitionMeshTag(const FName MeshId)
	{
		return FName(*FString::Printf(TEXT("DefMeshId=%s"), *MeshId.ToString()));
	}

	bool HasDefinitionMeshTag(const UMeshComponent* MeshComponent, const FName MeshId)
	{
		return MeshComponent && MeshComponent->ComponentTags.Contains(MakeDefinitionMeshTag(MeshId));
	}

	bool HasAssemblyRoleTag(const UMeshComponent* MeshComponent)
	{
		if (!MeshComponent)
		{
			return false;
		}

		for (const FName& Tag : MeshComponent->ComponentTags)
		{
			if (Tag.ToString().StartsWith(TEXT("AssemblyRole=")))
			{
				return true;
			}
		}

		return false;
	}

	bool IsCompatibleMeshComponent(const UObject* LoadedAsset, const UMeshComponent* MeshComponent)
	{
		if (!LoadedAsset || !MeshComponent)
		{
			return false;
		}

		if (LoadedAsset->IsA<UStaticMesh>())
		{
			return MeshComponent->IsA<UStaticMeshComponent>();
		}

		if (LoadedAsset->IsA<USkeletalMesh>())
		{
			return MeshComponent->IsA<USkeletalMeshComponent>();
		}

		return false;
	}

	UMeshComponent* FindReusableMeshComponent(
		AActor* SpawnedActor,
		const FObjectMeshEntry& Entry,
		const UObject* LoadedAsset,
		USceneComponent* DefaultAttachRoot,
		const TArray<UMeshComponent*>& ExistingMeshComponents,
		const TSet<UMeshComponent*>& ClaimedExistingMeshComponents)
	{
		if (!SpawnedActor || !LoadedAsset)
		{
			return nullptr;
		}

		// Highest priority: explicit mesh id binding.
		for (UMeshComponent* ExistingMesh : ExistingMeshComponents)
		{
			if (!ExistingMesh || ClaimedExistingMeshComponents.Contains(ExistingMesh))
			{
				continue;
			}

			if (!IsCompatibleMeshComponent(LoadedAsset, ExistingMesh))
			{
				continue;
			}

			if (HasDefinitionMeshTag(ExistingMesh, Entry.Id))
			{
				return ExistingMesh;
			}
		}

		// Character path: body mesh should normally reuse CharacterMesh0.
		if (LoadedAsset->IsA<USkeletalMesh>() && Entry.Parent.IsNone())
		{
			if (ACharacter* Character = Cast<ACharacter>(SpawnedActor))
			{
				if (USkeletalMeshComponent* CharacterMesh = Character->GetMesh())
				{
					if (!ClaimedExistingMeshComponents.Contains(CharacterMesh)
						&& IsCompatibleMeshComponent(LoadedAsset, CharacterMesh))
					{
						return CharacterMesh;
					}
				}
			}
		}

		// Attach-root hint path.
		if (Entry.Parent.IsNone())
		{
			if (UMeshComponent* RootMesh = Cast<UMeshComponent>(DefaultAttachRoot))
			{
				if (!ClaimedExistingMeshComponents.Contains(RootMesh)
					&& IsCompatibleMeshComponent(LoadedAsset, RootMesh))
				{
					return RootMesh;
				}
			}
		}

		// Fallback: only reuse when there is exactly one compatible mesh component.
		UMeshComponent* SingleCompatible = nullptr;
		for (UMeshComponent* ExistingMesh : ExistingMeshComponents)
		{
			if (!ExistingMesh || ClaimedExistingMeshComponents.Contains(ExistingMesh))
			{
				continue;
			}

			if (!IsCompatibleMeshComponent(LoadedAsset, ExistingMesh))
			{
				continue;
			}

			if (SingleCompatible)
			{
				return nullptr;
			}

			SingleCompatible = ExistingMesh;
		}

		return SingleCompatible;
	}

	// Consumed by object definitions (lootProfileId, seedEntries).
	// Renaming profile IDs or object IDs breaks cross-references silently.
	// Validate: scripts/ue/check/data/validate_all.py
	ULootProfileDefinition* ResolveLootProfileDefinition(const FPrimaryAssetId& ProfileId)
	{
		if (!ProfileId.IsValid())
		{
			return nullptr;
		}

		UAssetManager& AssetManager = UAssetManager::Get();
		if (ULootProfileDefinition* Profile = AssetManager.GetPrimaryAssetObject<ULootProfileDefinition>(ProfileId))
		{
			return Profile;
		}

		const FSoftObjectPath AssetPath = AssetManager.GetPrimaryAssetPath(ProfileId);
		if (!AssetPath.IsValid())
		{
			return nullptr;
		}

		UObject* Loaded = AssetManager.GetStreamableManager().LoadSynchronous(AssetPath, false);
		return Cast<ULootProfileDefinition>(Loaded);
	}
}

namespace ProjectObjectSpawn
{

uint32 ComputeStructureHash(const UObjectDefinition* Def)
{
	if (!Def)
	{
		return 0;
	}

	uint32 Hash = 0;

	// Collect and sort mesh IDs
	TArray<FName> MeshIds;
	for (const FObjectMeshEntry& Mesh : Def->Meshes)
	{
		MeshIds.Add(Mesh.Id);
	}
	MeshIds.Sort(FNameLexicalLess());
	for (const FName& Id : MeshIds)
	{
		Hash = HashCombine(Hash, GetTypeHash(Id));
	}

	// Collect and sort capability signatures
	TArray<FString> CapSignatures;
	for (const FObjectCapabilityEntry& Cap : Def->Capabilities)
	{
		TArray<FName> SortedScopes = Cap.Scope;
		SortedScopes.Sort(FNameLexicalLess());
		FString Sig = Cap.Type.ToString();
		for (const FName& S : SortedScopes)
		{
			Sig += TEXT(":") + S.ToString();
		}
		CapSignatures.Add(Sig);
	}
	CapSignatures.Sort();
	for (const FString& Sig : CapSignatures)
	{
		Hash = HashCombine(Hash, GetTypeHash(Sig));
	}

	return Hash;
}

bool SetPropertyByName(UObject* Object, FName PropertyName, const FString& Value)
{
	return ProjectObjectCapabilityProperties::ApplyProperty(
		Object, PropertyName, Value);
}

bool SetPropertyByName(UObject* Object, FName PropertyName, UObject* ObjectValue)
{
	if (!Object)
	{
		return false;
	}

	FProperty* Property = Object->GetClass()->FindPropertyByName(PropertyName);
	if (!Property)
	{
		return false;
	}

	// Handle TObjectPtr and raw pointer properties
	if (FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Property))
	{
		void* PropertyAddr = Property->ContainerPtrToValuePtr<void>(Object);
		ObjProp->SetObjectPropertyValue(PropertyAddr, ObjectValue);
		return true;
	}

	return false;
}

AActor* SpawnFromDefinition(
	UWorld* World,
	const UObjectDefinition* Def,
	const FTransform& Transform,
	const FActorSpawnParameters& InSpawnParams,
	FText* OutError,
	TSubclassOf<AActor> ActorClass)
{
	if (!World)
	{
		SetError(OutError, NSLOCTEXT("ObjectSpawn", "NoWorld", "World is null"));
		return nullptr;
	}

	if (!Def)
	{
		SetError(OutError, NSLOCTEXT("ObjectSpawn", "NoDef", "ObjectDefinition is null"));
		return nullptr;
	}

	const FPrimaryAssetId DefinitionId = Def->GetPrimaryAssetId();
	if (Def->HasSection(ObjectSectionIds::Building))
	{
		SetError(OutError, NSLOCTEXT("ObjectSpawn", "SiteFittedBuilding", "This building definition requires a fitted site."));
		return nullptr;
	}
	if (!DefinitionId.IsValid())
	{
		SetError(OutError, FText::Format(
			NSLOCTEXT("ObjectSpawn", "InvalidDefinitionId",
				"ObjectDefinition '{0}' has empty id. Regenerate definition before placement."),
			FText::FromString(GetNameSafe(Def))));
		return nullptr;
	}

	FString CapabilityValidationError;
	if (!ProjectObjectCapabilityProperties::ValidateDefinition(
		Def, CapabilityValidationError))
	{
		SetError(OutError, FText::Format(
			NSLOCTEXT("ObjectSpawn", "InvalidCapabilityDefinition",
				"Invalid capability definition for '{0}': {1}"),
			FText::FromName(Def->ObjectId),
			FText::FromString(CapabilityValidationError)));
		return nullptr;
	}

	// Resolve spawn class: explicit override -> definition SpawnClass -> legacy default.
	UClass* ResolvedSpawnClass = ActorClass.Get();
	if (!ResolvedSpawnClass && !Def->SpawnClass.IsNull())
	{
		ResolvedSpawnClass = Def->SpawnClass.LoadSynchronous();
		if (!ResolvedSpawnClass)
		{
			UE_LOG(LogProjectObject, Error,
				TEXT("ObjectSpawn: Failed to load spawnClass '%s' for '%s'. Falling back to legacy default."),
				*Def->SpawnClass.ToString(),
				*Def->ObjectId.ToString());
		}
	}

	if (!ResolvedSpawnClass)
	{
		// LEGACY_OBJECT_PARENT_GENERALIZATION(L001): Default spawn class remains AInteractableActor for definitions
		// without spawnClass. Remove when all targeted definitions use explicit parent/host path and fallback-free
		// smoke tests pass.
		ResolvedSpawnClass = AInteractableActor::StaticClass();
	}

	// Validate class safety. If invalid, fallback to legacy class when possible.
	FString ClassValidationReason;
	if (!ValidateSpawnClass(ResolvedSpawnClass, ClassValidationReason))
	{
		UE_LOG(LogProjectObject, Error,
			TEXT("ObjectSpawn: Rejected spawn class '%s' for '%s' (%s). Falling back to AInteractableActor."),
			*GetNameSafe(ResolvedSpawnClass),
			*Def->ObjectId.ToString(),
			*ClassValidationReason);

		ResolvedSpawnClass = AInteractableActor::StaticClass();
		if (!ValidateSpawnClass(ResolvedSpawnClass, ClassValidationReason))
		{
			SetError(OutError, FText::Format(
				NSLOCTEXT("ObjectSpawn", "InvalidSpawnClass", "Spawn class is invalid for '{0}'"),
				FText::FromName(Def->ObjectId)));
			return nullptr;
		}
	}

	// 1. Spawn base actor (use provided params, set collision handling if not specified)
	FActorSpawnParameters SpawnParams = InSpawnParams;
	if (SpawnParams.SpawnCollisionHandlingOverride == ESpawnActorCollisionHandlingMethod::Undefined)
	{
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	}

	AActor* SpawnedActor = World->SpawnActor(ResolvedSpawnClass, &Transform, SpawnParams);
	if (!SpawnedActor)
	{
		SetError(OutError, FText::Format(
			NSLOCTEXT("ObjectSpawn", "SpawnFailed", "Failed to spawn actor for ObjectDefinition '{0}'"),
			FText::FromName(Def->ObjectId)));
		return nullptr;
	}

	// Apply optional actor tags from definition for scenario-level wiring.
	for (const FName& ActorTag : Def->ActorTags)
	{
		if (ActorTag.IsNone())
		{
			continue;
		}

		if (!SpawnedActor->Tags.Contains(ActorTag))
		{
			SpawnedActor->Tags.Add(ActorTag);
		}
	}

	// Apply optional uniform actor scale.
	if (!FMath::IsNearlyEqual(Def->ActorScale, 1.0f) && Def->ActorScale > 0.0f)
	{
		SpawnedActor->SetActorScale3D(FVector(Def->ActorScale));
	}

	// Write definition tracking metadata through host abstraction.
	const FSoftObjectPath DefAssetPath(Def);
	if (!ProjectWorldDefinitionHost::WriteHostState(
		SpawnedActor,
		DefinitionId,
		Def->DefinitionStructureHash,
		Def->DefinitionContentHash,
		true,
		DefAssetPath))
	{
		SetError(OutError, FText::Format(
			NSLOCTEXT("ObjectSpawn", "MissingDefinitionHost",
				"Spawned actor '{0}' has no definition host (interface/component unavailable)"),
			FText::FromString(GetNameSafe(SpawnedActor->GetClass()))));
		SpawnedActor->Destroy();
		return nullptr;
	}

	UE_LOG(LogProjectObject, Log,
		TEXT("ObjectSpawn: Host state set for '%s' (DefinitionId=%s)"),
		*GetNameSafe(SpawnedActor),
		*DefinitionId.ToString());

	// Guardrail: validate host state write by immediate readback.
	// If this fails, placement must fail loudly with:
	// "Failed to persist definition host state ..."
	// This prevents silently placed actors that look valid in viewport but are detached from definition sync.
	{
		FPrimaryAssetId ReadbackDefinitionId;
		FString ReadbackStructureHash;
		FString ReadbackContentHash;
		const bool bReadbackOk = ProjectWorldDefinitionHost::ReadHostState(
			SpawnedActor,
			ReadbackDefinitionId,
			ReadbackStructureHash,
			ReadbackContentHash);

		if (!bReadbackOk || ReadbackDefinitionId != DefinitionId)
		{
			SetError(OutError, FText::Format(
				NSLOCTEXT("ObjectSpawn", "HostReadbackFailed",
					"Failed to persist definition host state for '{0}' (expected '{1}', got '{2}')"),
				FText::FromString(GetNameSafe(SpawnedActor)),
				FText::FromString(DefinitionId.ToString()),
				FText::FromString(ReadbackDefinitionId.ToString())));
			SpawnedActor->Destroy();
			return nullptr;
		}
	}

	if (!ApplyComponents(SpawnedActor, Def, EComponents::All, OutError))
	{
		SpawnedActor->Destroy();
		return nullptr;
	}
	return SpawnedActor;
}

bool BuildComponents(AActor* SpawnedActor, const UObjectDefinition* Def, EComponents Mode, FText* OutError)
{
	const bool bPresentation = Mode == EComponents::CharacterPresentation;
	USceneComponent* DefaultAttachRoot = ResolveDefinitionAttachRoot(SpawnedActor, Def);

	// 2. Collect mesh IDs that have motion capabilities (only these need Movable)
	TSet<FName> MotionMeshIds;
	for (const FObjectCapabilityEntry& CapEntry : Def->Capabilities)
	{
		if (FCapabilityRegistry::IsMotionCapability(CapEntry.Type))
		{
			for (const FName& ScopeId : CapEntry.Scope)
			{
				if (ScopeId != NAME_CapabilityScope_Actor)
				{
					MotionMeshIds.Add(ScopeId);
				}
			}
		}
	}

	// 3. Create meshes (attach to parent mesh if specified, otherwise to root)
	// UMeshComponent* is the common base of UStaticMeshComponent and USkeletalMeshComponent.
	// Asset field is TSoftObjectPtr<UObject> - runtime cast determines which component to create.
	TMap<FName, UMeshComponent*> MeshMap;
	TArray<UMeshComponent*> ExistingMeshComponents;
	SpawnedActor->GetComponents(ExistingMeshComponents);
	TSet<UMeshComponent*> ClaimedExistingMeshComponents;

	for (const FObjectMeshEntry& Entry : Def->Meshes)
	{
		if (bPresentation && (Entry.Role.IsNone() || Entry.Visibility.IsNone())) continue;
		UObject* LoadedAsset = Entry.Asset.IsNull() ? nullptr : Entry.Asset.LoadSynchronous();
		if (!LoadedAsset && Entry.Kind.IsNone() && Entry.Role.IsNone())
		{
			// No asset and no Kind/Role hint -- can't determine component type
			UE_LOG(LogProjectObject, Warning,
				TEXT("Failed to load mesh '%s' for ObjectDefinition '%s'"),
				*Entry.Asset.ToString(),
				*Def->ObjectId.ToString());
			continue;
		}

		UMeshComponent* MeshComp = bPresentation
			? (Entry.Role == TEXT("DriverBody") ? CastChecked<ACharacter>(SpawnedActor)->GetMesh() : nullptr)
			: FindReusableMeshComponent(SpawnedActor, Entry, LoadedAsset, DefaultAttachRoot,
				ExistingMeshComponents, ClaimedExistingMeshComponents);
		bool bReusedExistingComponent = (MeshComp != nullptr);

		static const FName KindGroom(TEXT("Groom"));

		if (Entry.Kind == KindGroom)
		{
			// Groom: create UGroomComponent attached to parent skeletal mesh.
			// Asset = UGroomAsset, BindingAsset = UGroomBindingAsset.
			UGroomAsset* GroomAsset = Cast<UGroomAsset>(LoadedAsset);
			if (!GroomAsset)
			{
				UE_LOG(LogProjectObject, Warning,
					TEXT("Groom mesh '%s' asset is not a UGroomAsset in '%s'"),
					*Entry.Id.ToString(), *Def->ObjectId.ToString());
				continue;
			}

			UGroomComponent* GroomComp = NewObject<UGroomComponent>(SpawnedActor);
			GroomComp->SetGroomAsset(GroomAsset);

			UE_LOG(LogProjectObject, Log,
				TEXT("[Groom] Created '%s' on '%s' (asset=%s)"),
				*Entry.Id.ToString(), *Def->ObjectId.ToString(),
				*GroomAsset->GetPathName());

			if (!Entry.BindingAsset.IsNull())
			{
				if (UGroomBindingAsset* Binding = Cast<UGroomBindingAsset>(Entry.BindingAsset.LoadSynchronous()))
				{
					GroomComp->BindingAsset = Binding;
					UE_LOG(LogProjectObject, Log,
						TEXT("[Groom] '%s' binding set: %s"),
						*Entry.Id.ToString(), *Binding->GetPathName());
				}
				else
				{
					UE_LOG(LogProjectObject, Warning,
						TEXT("Failed to load GroomBindingAsset '%s' for groom '%s' in '%s'"),
						*Entry.BindingAsset.ToString(), *Entry.Id.ToString(), *Def->ObjectId.ToString());
				}
			}
			else
			{
				UE_LOG(LogProjectObject, Warning,
					TEXT("[Groom] '%s' on '%s' has NO binding asset"),
					*Entry.Id.ToString(), *Def->ObjectId.ToString());
			}

			// Attach to parent mesh (Face skeletal mesh)
			USceneComponent* GroomAttachParent = DefaultAttachRoot;
			if (!Entry.Parent.IsNone())
			{
				if (UMeshComponent** ParentMesh = MeshMap.Find(Entry.Parent))
				{
					GroomAttachParent = *ParentMesh;
				}
				else
				{
					UE_LOG(LogProjectObject, Warning,
						TEXT("[Groom] '%s' parent mesh '%s' not found in MeshMap"),
						*Entry.Id.ToString(), *Entry.Parent.ToString());
				}
			}
			// Hide groom from owner camera (first-person). For NPCs this is
			// harmless (no owner). Prevents 1-frame flash before
			// LocalFirstPersonCapability reinforces the same flags.
			GroomComp->SetOwnerNoSee(true);
			GroomComp->SetCastShadow(false);

			GroomComp->AttachToComponent(GroomAttachParent, FAttachmentTransformRules::KeepRelativeTransform);
			SpawnedActor->AddInstanceComponent(GroomComp);
			GroomComp->RegisterComponent();

			UE_LOG(LogProjectObject, Log,
				TEXT("[Groom] '%s' attached to '%s', registered=%s, visible=%s"),
				*Entry.Id.ToString(),
				GroomAttachParent ? *GroomAttachParent->GetName() : TEXT("NULL"),
				GroomComp->IsRegistered() ? TEXT("true") : TEXT("false"),
				GroomComp->IsVisible() ? TEXT("true") : TEXT("false"));

			// Grooms are not UMeshComponent -- skip MeshMap registration but continue loop
			continue;
		}
		else if (UStaticMesh* StaticMesh = Cast<UStaticMesh>(LoadedAsset))
		{
			UStaticMeshComponent* SMC = bReusedExistingComponent
				? Cast<UStaticMeshComponent>(MeshComp)
				: NewObject<UStaticMeshComponent>(SpawnedActor);
			if (!SMC)
			{
				SMC = NewObject<UStaticMeshComponent>(SpawnedActor);
				bReusedExistingComponent = false;
			}
			SMC->SetStaticMesh(StaticMesh);
			MeshComp = SMC;
		}
		else if (USkeletalMesh* SkeletalMesh = Cast<USkeletalMesh>(LoadedAsset))
		{
			auto* SKC = bReusedExistingComponent ? Cast<USkeletalMeshComponent>(MeshComp) : nullptr;
			if (!SKC)
			{
				SKC = ((Entry.Visibility == TEXT("SkipOwner") && Entry.Role == TEXT("WorldBody"))
					|| (Entry.Visibility == TEXT("OwnerOnly") && Entry.Role == TEXT("LocalBody")))
					? NewObject<UProjectVisualBodyMeshComponent>(SpawnedActor)
					: NewObject<USkeletalMeshComponent>(SpawnedActor);
				bReusedExistingComponent = false;
			}
			SKC->SetSkeletalMesh(SkeletalMesh);

			// Optional AnimBlueprint - sets animation mode + anim class
			if (!Entry.AnimClass.IsNull())
			{
				if (UClass* AnimBPClass = Entry.AnimClass.LoadSynchronous())
				{
					SKC->SetAnimationMode(EAnimationMode::AnimationBlueprint);
					SKC->SetAnimInstanceClass(AnimBPClass);
				}
				else
				{
					UE_LOG(LogProjectObject, Warning,
						TEXT("Failed to load AnimClass '%s' for mesh '%s' in '%s'"),
						*Entry.AnimClass.ToString(), *Entry.Id.ToString(), *Def->ObjectId.ToString());
				}
			}

			MeshComp = SKC;
		}
		else if (!LoadedAsset && !Entry.Kind.IsNone())
		{
			// No asset but Kind is specified -- create empty component of the right type.
			// Used for meshes populated by another runtime owner.
			static const FName KindSkeletal(TEXT("SkeletalMesh"));
			static const FName KindStatic(TEXT("StaticMesh"));

			if (Entry.Kind == KindSkeletal)
			{
				USkeletalMeshComponent* SKC = bReusedExistingComponent
					? Cast<USkeletalMeshComponent>(MeshComp)
					: NewObject<USkeletalMeshComponent>(SpawnedActor);
				if (!SKC)
				{
					SKC = NewObject<USkeletalMeshComponent>(SpawnedActor);
					bReusedExistingComponent = false;
				}

				if (!Entry.AnimClass.IsNull())
				{
					if (UClass* AnimBPClass = Entry.AnimClass.LoadSynchronous())
					{
						SKC->SetAnimationMode(EAnimationMode::AnimationBlueprint);
						SKC->SetAnimInstanceClass(AnimBPClass);
						UE_LOG(LogProjectObject, Log,
							TEXT("Empty-mesh '%s': AnimClass set to '%s'"),
							*Entry.Id.ToString(), *AnimBPClass->GetName());
					}
					else
					{
						UE_LOG(LogProjectObject, Warning,
							TEXT("Empty-mesh '%s': Failed to load AnimClass '%s'"),
							*Entry.Id.ToString(), *Entry.AnimClass.ToString());
					}
				}
				else
				{
					UE_LOG(LogProjectObject, Verbose,
						TEXT("Empty-mesh '%s': No AnimClass specified"),
						*Entry.Id.ToString());
				}

				MeshComp = SKC;
			}
			else
			{
				UE_LOG(LogProjectObject, Warning,
					TEXT("Mesh '%s' has Kind '%s' with no asset -- unsupported for empty mesh creation in '%s'"),
					*Entry.Id.ToString(),
					*Entry.Kind.ToString(),
					*Def->ObjectId.ToString());
				continue;
			}
		}
		else if (LoadedAsset)
		{
			UE_LOG(LogProjectObject, Error,
				TEXT("Mesh '%s' loaded as unsupported type '%s' (expected StaticMesh or SkeletalMesh) in '%s'"),
				*Entry.Id.ToString(),
				*LoadedAsset->GetClass()->GetName(),
				*Def->ObjectId.ToString());
			continue;
		}
		else
		{
			// No asset, no Kind -- already filtered at top of loop
			continue;
		}

		if (bReusedExistingComponent)
		{
			ClaimedExistingMeshComponents.Add(MeshComp);
		}

		// Material overrides - SetMaterial is on UMeshComponent base, works for both types
		if (Entry.Materials.Num() > 0)
		{
			for (int32 SlotIndex = 0; SlotIndex < Entry.Materials.Num(); ++SlotIndex)
			{
				const TSoftObjectPtr<UMaterialInterface>& MaterialPtr = Entry.Materials[SlotIndex];

				if (MaterialPtr.IsNull())
				{
					continue;
				}

				if (UMaterialInterface* Material = MaterialPtr.LoadSynchronous())
				{
					MeshComp->SetMaterial(SlotIndex, Material);
				}
				else
				{
					UE_LOG(LogProjectObject, Warning,
						TEXT("Failed to load material for mesh '%s' slot %d: %s (ObjectDefinition '%s')"),
						*Entry.Id.ToString(),
						SlotIndex,
						*MaterialPtr.ToString(),
						*Def->ObjectId.ToString());
				}
			}
		}

		// Attach to parent mesh if specified, otherwise attach to resolved default root.
		USceneComponent* AttachParent = DefaultAttachRoot;
		if (!Entry.Parent.IsNone())
		{
			if (UMeshComponent** ParentMesh = MeshMap.Find(Entry.Parent))
			{
				AttachParent = *ParentMesh;
			}
			else
			{
				UE_LOG(LogProjectObject, Warning,
					TEXT("Mesh '%s' specifies unknown parent '%s' in ObjectDefinition '%s' - attaching to root"),
					*Entry.Id.ToString(),
					*Entry.Parent.ToString(),
					*Def->ObjectId.ToString());
			}
		}
		MeshComp->AttachToComponent(AttachParent, FAttachmentTransformRules::KeepRelativeTransform);

		if (!Entry.Transform.IsIdentity())
		{
			MeshComp->SetRelativeTransform(Entry.Transform.ToTransform());
		}

		if (MotionMeshIds.Contains(Entry.Id))
		{
			MeshComp->SetMobility(EComponentMobility::Movable);
		}

		// Physics settings - SetSimulatePhysics/damping/gravity are on UPrimitiveComponent base
		if (Entry.Physics.IsValid())
		{
			MeshComp->SetMobility(EComponentMobility::Movable);
			MeshComp->SetSimulatePhysics(true);

			if (!Entry.Physics.CollisionProfile.IsNone())
			{
				MeshComp->SetCollisionProfileName(Entry.Physics.CollisionProfile);
			}
			else
			{
				MeshComp->SetCollisionProfileName(TEXT("PhysicsActor"));
			}

			if (Entry.Physics.MassKg > 0.0f)
			{
				MeshComp->BodyInstance.bOverrideMass = true;
				MeshComp->BodyInstance.SetMassOverride(Entry.Physics.MassKg, true);
			}

			MeshComp->SetLinearDamping(Entry.Physics.LinearDamping);
			MeshComp->SetAngularDamping(Entry.Physics.AngularDamping);
			MeshComp->SetEnableGravity(Entry.Physics.EnableGravity);
		}

		const FName DefMeshTag = MakeDefinitionMeshTag(Entry.Id);
		if (!MeshComp->ComponentTags.Contains(DefMeshTag))
		{
			MeshComp->ComponentTags.Add(DefMeshTag);
		}

		// Assembly role tag -- used by USkeletalAssemblyComponent to identify mesh purpose
		if (!Entry.Role.IsNone())
		{
			const FName RoleTag = FName(*FString::Printf(TEXT("AssemblyRole=%s"), *Entry.Role.ToString()));
			if (!MeshComp->ComponentTags.Contains(RoleTag))
			{
				MeshComp->ComponentTags.Add(RoleTag);
			}
		}

		// Assembly visibility policy
		if (!Entry.Visibility.IsNone())
		{
			static const FName OwnerOnly(TEXT("OwnerOnly"));
			static const FName SkipOwner(TEXT("SkipOwner"));
			static const FName Hidden(TEXT("Hidden"));

			if (Entry.Visibility == Hidden)
			{
				// Fully hidden from all players, no shadow.
				// Driver mesh exists only for skeleton/animation, not rendering.
				MeshComp->SetHiddenInGame(true);
				MeshComp->SetCastShadow(false);
			}
			else if (Entry.Visibility == OwnerOnly)
			{
				MeshComp->SetOnlyOwnerSee(true);
				MeshComp->SetCastShadow(true);
				MeshComp->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
			}
			else if (Entry.Visibility == SkipOwner)
			{
				MeshComp->SetOwnerNoSee(true);
				if (Entry.Role == TEXT("WorldBody") || Entry.Role == TEXT("Head"))
				{
					MeshComp->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
				}
				else
				{
					MeshComp->SetCastHiddenShadow(true);
				}
			}
		}

		// Visibility-driven skeletal mesh setup.
		// Only applied when a visibility policy is set (first-person layer system).
		// Without explicit visibility, meshes keep engine defaults (simple NPCs, objects).
		if (!Entry.Visibility.IsNone())
		{
			if (USkeletalMeshComponent* SKC = Cast<USkeletalMeshComponent>(MeshComp))
			{
				// Bones must tick every frame even when mesh is hidden by visibility policy.
				// Required for: HideBoneByName, LeaderPose, CopyPose, groom attachment.
				SKC->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			}

			// Commit the existing driver collision policy only after the assembly succeeds.
			if (!bPresentation || !bReusedExistingComponent) MeshComp->SetCollisionProfileName(TEXT("NoCollision"));
		}

		if (!bReusedExistingComponent)
		{
			SpawnedActor->AddInstanceComponent(MeshComp);
			MeshComp->RegisterComponent();
		}

		MeshMap.Add(Entry.Id, MeshComp);
	}

	if (!bPresentation) CreateTriggers(SpawnedActor, Def);

	// Register the coordinator before adapters subscribe to its readiness.
	static const FName SkeletalAssemblyType(TEXT("SkeletalAssembly"));

	TArray<const FObjectCapabilityEntry*> OrderedCapabilities;
	OrderedCapabilities.Reserve(Def->Capabilities.Num());

	// Assembly first
	for (const FObjectCapabilityEntry& CapEntry : Def->Capabilities)
	{
		if (bPresentation && !IsPresentationCapability(CapEntry.Type)) continue;
		if (CapEntry.Type == SkeletalAssemblyType)
		{
			OrderedCapabilities.Insert(&CapEntry, 0);
		}
		else
		{
			OrderedCapabilities.Add(&CapEntry);
		}
	}

	// Resolve the full provider set after registration, before activating managed layers.
	IAssemblyCapability* AssemblyComp = nullptr;
	IAssemblyViewConfigSource* AssemblyData = nullptr;
	TArray<UActorComponent*> SpawnedCapabilityComponents;
	TArray<UActorComponent*> PendingManagedCapabilities;

	bool bCapabilityPropertyFailure = false;
	FString FirstCapabilityPropertyFailure;

	for (const FObjectCapabilityEntry* CapEntryPtr : OrderedCapabilities)
	{
		const FObjectCapabilityEntry& CapEntry = *CapEntryPtr;
		// Resolve capability type -> component class via registry (CDO scan)
		UClass* CapClass = FCapabilityRegistry::GetCapabilityClass(CapEntry.Type);
		if (!CapClass)
		{
			bCapabilityPropertyFailure = true;
			if (FirstCapabilityPropertyFailure.IsEmpty())
			{
				FirstCapabilityPropertyFailure = FString::Printf(
					TEXT("Unknown capability '%s'"),
					*CapEntry.Type.ToString());
			}
			UE_LOG(LogProjectObject, Error,
				TEXT("Unknown capability type '%s' in ObjectDefinition '%s'"),
				*CapEntry.Type.ToString(),
				*Def->ObjectId.ToString());
			continue;
		}

		// Expand scope (always array: ["actor"], ["panel"], ["left", "right"])
		// UMeshComponent* because TargetMesh can be static or skeletal
		TArray<UMeshComponent*> TargetMeshes;
		for (const FName& ScopeId : CapEntry.Scope)
		{
			if (ScopeId == NAME_CapabilityScope_Actor)
			{
				TargetMeshes.Add(nullptr); // nullptr = per-actor, no TargetMesh
			}
			else if (UMeshComponent** Found = MeshMap.Find(ScopeId))
			{
				TargetMeshes.Add(*Found);
			}
			else
			{
				UE_LOG(LogProjectObject, Warning,
					TEXT("Capability scope '%s' not found in meshes for ObjectDefinition '%s'"),
					*ScopeId.ToString(),
					*Def->ObjectId.ToString());
			}
		}

		// Spawn component per target
		for (UMeshComponent* TargetMesh : TargetMeshes)
		{
			UActorComponent* Comp = NewObject<UActorComponent>(SpawnedActor, CapClass);

			// Strict path: mesh-scoped capabilities must use interaction interface target contract.
			if (TargetMesh)
			{
				if (Comp->Implements<UInteractableComponentTargetInterface>())
				{
					IInteractableComponentTargetInterface::Execute_SetInteractTargetMesh(Comp, TargetMesh);
					if (!IInteractableComponentTargetInterface::Execute_GetInteractTargetMesh(Comp))
					{
						UE_LOG(LogProjectObject, Warning,
							TEXT("Capability '%s' did not accept mesh scope '%s' for ObjectDefinition '%s'"),
							*CapEntry.Type.ToString(),
							*GetNameSafe(TargetMesh),
							*Def->ObjectId.ToString());
					}
				}
				else
				{
					UE_LOG(LogProjectObject, Warning,
						TEXT("Capability '%s' uses mesh scope '%s' but does not implement interaction target interface (ObjectDefinition '%s')"),
						*CapEntry.Type.ToString(),
						*GetNameSafe(TargetMesh),
						*Def->ObjectId.ToString());
				}
			}

			// Apply properties from JSON (override CDO defaults)
			FString PropertyError;
			if (!ProjectObjectCapabilityProperties::ApplyEntryProperties(
				Comp, CapEntry, PropertyError))
			{
				bCapabilityPropertyFailure = true;
				if (FirstCapabilityPropertyFailure.IsEmpty())
				{
					FirstCapabilityPropertyFailure = PropertyError;
				}
				UE_LOG(LogProjectObject, Error,
					TEXT("Failed to apply capability '%s' for ObjectDefinition '%s': %s"),
					*CapEntry.Type.ToString(),
					*Def->ObjectId.ToString(),
					*PropertyError);
			}

			// Special handling: LootContainer gets InstanceLoot from canonical
			// storage seed entries plus optional shared loot profile contents.
			// seedEntries.objectId and lootProfileId are cross-plugin references.
			// Validate: scripts/ue/check/data/validate_all.py
			if (CapEntry.Type == FName(TEXT("LootContainer")))
			{
				const FStorageSection* StorageSection = Def->GetStorageSection();
				if (StorageSection && StorageSection->HasInitialContents())
				{
					TArray<FLootEntryView> InitialEntries;
					FRandomStream RandomStream(FMath::Rand());
					StorageSection->BuildSeedLootEntries(InitialEntries);

					if (StorageSection->HasLootProfile())
					{
						if (ULootProfileDefinition* LootProfile = ResolveLootProfileDefinition(StorageSection->LootProfileId))
						{
							LootProfile->BuildLootEntries(InitialEntries, &RandomStream);
						}
						else
						{
							UE_LOG(LogProjectObject, Warning,
								TEXT("LootContainer: Failed to resolve loot profile '%s' for '%s'"),
								*StorageSection->LootProfileId.ToString(),
								*Def->ObjectId.ToString());
						}
					}

					// Set InstanceLoot array via reflection
					FArrayProperty* ArrayProp = CastField<FArrayProperty>(
						Comp->GetClass()->FindPropertyByName(TEXT("InstanceLoot")));
					if (ArrayProp)
					{
						void* ArrayPtr = ArrayProp->ContainerPtrToValuePtr<void>(Comp);
						FScriptArrayHelper ArrayHelper(ArrayProp, ArrayPtr);
						ArrayHelper.Resize(InitialEntries.Num());

						for (int32 i = 0; i < InitialEntries.Num(); ++i)
						{
							const FLootEntryView& SrcEntry = InitialEntries[i];
							FLootEntryView* DstEntry = reinterpret_cast<FLootEntryView*>(ArrayHelper.GetRawPtr(i));
							*DstEntry = SrcEntry;
						}

						UE_LOG(LogProjectObject, Log,
							TEXT("LootContainer: Set %d entries from sections.storage contents for '%s'"),
							InitialEntries.Num(),
							*Def->ObjectId.ToString());
					}
				}

				if (FStructProperty* KeyProp = CastField<FStructProperty>(
					Comp->GetClass()->FindPropertyByName(TEXT("ContainerKey"))))
				{
					if (KeyProp->Struct == FWorldContainerKey::StaticStruct())
					{
						if (FWorldContainerKey* Key = KeyProp->ContainerPtrToValuePtr<FWorldContainerKey>(Comp))
						{
							if (StorageSection && !StorageSection->ContainerSlotId.IsNone())
							{
								Key->ContainerSlotId = StorageSection->ContainerSlotId;
							}
						}
					}
				}

				if (StorageSection)
				{
					if (FStructProperty* GridProp = CastField<FStructProperty>(
						Comp->GetClass()->FindPropertyByName(TEXT("RuntimeGridSize"))))
					{
						if (GridProp->Struct == TBaseStructure<FIntPoint>::Get())
						{
							if (FIntPoint* GridSize = GridProp->ContainerPtrToValuePtr<FIntPoint>(Comp))
							{
								*GridSize = StorageSection->GridSize;
							}
						}
					}

					if (FFloatProperty* MaxWeightProp = CastField<FFloatProperty>(
						Comp->GetClass()->FindPropertyByName(TEXT("RuntimeMaxWeight"))))
					{
						MaxWeightProp->SetPropertyValue_InContainer(Comp, StorageSection->MaxWeight);
					}

					if (FFloatProperty* MaxVolumeProp = CastField<FFloatProperty>(
						Comp->GetClass()->FindPropertyByName(TEXT("RuntimeMaxVolume"))))
					{
						MaxVolumeProp->SetPropertyValue_InContainer(Comp, StorageSection->MaxVolume);
					}

					if (FIntProperty* MaxCellsProp = CastField<FIntProperty>(
						Comp->GetClass()->FindPropertyByName(TEXT("RuntimeMaxCells"))))
					{
						MaxCellsProp->SetPropertyValue_InContainer(Comp, StorageSection->MaxCells);
					}

					if (FIntProperty* CellDepthUnitsProp = CastField<FIntProperty>(
						Comp->GetClass()->FindPropertyByName(TEXT("RuntimeCellDepthUnits"))))
					{
						CellDepthUnitsProp->SetPropertyValue_InContainer(Comp, StorageSection->CellDepthUnits);
					}

					if (FBoolProperty* AllowRotationProp = CastField<FBoolProperty>(
						Comp->GetClass()->FindPropertyByName(TEXT("bRuntimeAllowRotation"))))
					{
						AllowRotationProp->SetPropertyValue_InContainer(Comp, StorageSection->AllowRotation);
					}

					if (FStructProperty* AllowedTagsProp = CastField<FStructProperty>(
						Comp->GetClass()->FindPropertyByName(TEXT("RuntimeAllowedTags"))))
					{
						if (AllowedTagsProp->Struct == FGameplayTagContainer::StaticStruct())
						{
							if (FGameplayTagContainer* AllowedTags =
								AllowedTagsProp->ContainerPtrToValuePtr<FGameplayTagContainer>(Comp))
							{
								*AllowedTags = StorageSection->AllowedTags;
							}
						}
					}
				}
			}

			// Defer mesh-scoped adapters until Ready. A provider cannot manage itself.
			auto* Provider = Cast<IAssemblyCapability>(Comp);
			if (TargetMesh && HasAssemblyRoleTag(TargetMesh) && !Provider)
			{
				Comp->bAutoActivate = false;
				PendingManagedCapabilities.Add(Comp);
			}

			SpawnedActor->AddInstanceComponent(Comp);
			Comp->RegisterComponent();
			SpawnedCapabilityComponents.Add(Comp);
			// A client pawn has already begun play. Reject a bad coordinator
			// before adapters can observe a stale Ready state during registration.
			if (bPresentation && Provider)
			{
				if (!Provider->RequestAssembly() || Provider->GetCurrentAssemblyState() != EAssemblyState::Assembling)
				{
					if (OutError) *OutError = FText::FromString(TEXT("RequestAssembly failed"));
					return false;
				}
			}
		}
	}

	// Reject partially applied properties before activating any managed capabilities.
	if (bCapabilityPropertyFailure)
	{
		SetError(OutError, FText::Format(
			NSLOCTEXT("ObjectSpawn", "CapabilityPropertyApplyFailed",
				"Capability property apply failed for '{0}' (first failure: {1}). Fix definition JSON and regenerate."),
			FText::FromName(Def->ObjectId),
			FText::FromString(FirstCapabilityPropertyFailure)));
		return false;
	}

	// Resolve assembly providers after all capability components exist so
	// lifecycle and data-source discovery are not coupled to iteration order.
	int32 AssemblyProviderCount = 0;
	int32 ViewConfigProviderCount = 0;

	for (UActorComponent* Comp : SpawnedCapabilityComponents)
	{
		if (IAssemblyCapability* Asm = Cast<IAssemblyCapability>(Comp))
		{
			++AssemblyProviderCount;
			if (!AssemblyComp) AssemblyComp = Asm;
		}

		if (IAssemblyViewConfigSource* Data = Cast<IAssemblyViewConfigSource>(Comp))
		{
			++ViewConfigProviderCount;
			if (!AssemblyData) AssemblyData = Data;
		}
	}

	if (bPresentation && (AssemblyProviderCount != 1 || ViewConfigProviderCount != 1))
	{
		if (OutError) *OutError = FText::FromString(TEXT("Missing or ambiguous assembly or view provider"));
		return false;
	}
	if (AssemblyProviderCount > 1)
	{
		UE_LOG(LogProjectObject, Warning,
			TEXT("ObjectDefinition '%s' resolved %d IAssemblyCapability providers; using the first one."),
			*Def->ObjectId.ToString(),
			AssemblyProviderCount);
	}

	if (ViewConfigProviderCount > 1)
	{
		UE_LOG(LogProjectObject, Warning,
			TEXT("ObjectDefinition '%s' resolved %d IAssemblyViewConfigSource providers; using the first one."),
			*Def->ObjectId.ToString(),
			ViewConfigProviderCount);
	}

	if (AssemblyComp)
	{
		for (UActorComponent* ManagedComp : PendingManagedCapabilities)
		{
			if (ManagedComp && !Cast<IAssemblyCapability>(ManagedComp))
			{
				AssemblyComp->RegisterManagedCapability(ManagedComp);
			}
		}

		// Composition boundary: map definition-specific FViewSection to the
		// domain contract FAssemblyViewConfig via IAssemblyViewConfigSource.
		if (AssemblyData)
		{
			if (const FViewSection* View = Def->GetSection<FViewSection>(ObjectSectionIds::View))
			{
				FAssemblyViewConfig ViewConfig;
				ViewConfig.RelativeOffset = View->RelativeOffset;
				ViewConfig.NeckOffsetFromCamera = View->NeckOffset;
				AssemblyData->SetViewConfig(ViewConfig);
			}
		}

		const bool bStarted = (bPresentation || AssemblyComp->RequestAssembly())
			&& AssemblyComp->GetCurrentAssemblyState() == EAssemblyState::Assembling;
		if (!bStarted || !AssemblyComp->CompleteAssembly() || AssemblyComp->GetCurrentAssemblyState() != EAssemblyState::Ready)
		{
			const FText Failure = FText::FromString(bStarted ? TEXT("CompleteAssembly failed") : TEXT("RequestAssembly failed"));
			if (bPresentation && OutError) *OutError = Failure;
			else SetError(OutError, Failure);
			return false;
		}
	}
	else if (PendingManagedCapabilities.Num() > 0)
	{
		UE_LOG(LogProjectObject, Warning,
			TEXT("ObjectDefinition '%s' has %d assembly-managed capabilities but no IAssemblyCapability provider. Activating capabilities immediately."),
			*Def->ObjectId.ToString(),
			PendingManagedCapabilities.Num());

		for (UActorComponent* ManagedComp : PendingManagedCapabilities)
		{
			if (ManagedComp)
			{
				ManagedComp->Activate(true);
			}
		}
	}

	// 6. Rebuild interaction component cache for compatibility actor path.
	if (AInteractableActor* InteractableActor = Cast<AInteractableActor>(SpawnedActor))
	{
		InteractableActor->RefreshInteractableComponents();
	}

	return true;
}

AActor* SpawnFromDefinition(
	UWorld* World,
	FPrimaryAssetId ObjectId,
	const FTransform& Transform,
	const FActorSpawnParameters& SpawnParams,
	FText* OutError,
	TSubclassOf<AActor> ActorClass)
{
	const UObjectDefinition* Def = LoadDefinition(ObjectId, OutError);
	return Def ? SpawnFromDefinition(World, Def, Transform, SpawnParams, OutError, ActorClass) : nullptr;
}

UObjectDefinition* LoadDefinition(FPrimaryAssetId ObjectId, FText* OutError)
{
	if (!ObjectId.IsValid())
	{
		SetError(OutError, NSLOCTEXT("ObjectSpawn", "InvalidId", "ObjectId is invalid"));
		return nullptr;
	}

	UAssetManager& AM = UAssetManager::Get();

	// Fast path: already loaded
	UObjectDefinition* Def = AM.GetPrimaryAssetObject<UObjectDefinition>(ObjectId);

	// Slow path: sync load if not in memory
	if (!Def)
	{
		FSoftObjectPath AssetPath = AM.GetPrimaryAssetPath(ObjectId);
		if (!AssetPath.IsValid())
		{
			SetError(OutError, FText::Format(
				NSLOCTEXT("ObjectSpawn", "DefNotFound", "ObjectDefinition '{0}' not found in AssetManager"),
				FText::FromString(ObjectId.ToString())));
			return nullptr;
		}

		UObject* Loaded = AM.GetStreamableManager().LoadSynchronous(AssetPath, false);
		Def = Cast<UObjectDefinition>(Loaded);
	}

	if (!Def)
	{
		SetError(OutError, FText::Format(
			NSLOCTEXT("ObjectSpawn", "DefLoadFailed", "Failed to load ObjectDefinition '{0}'"),
			FText::FromString(ObjectId.ToString())));
		return nullptr;
	}

	return Def;
}

} // namespace ProjectObjectSpawn
