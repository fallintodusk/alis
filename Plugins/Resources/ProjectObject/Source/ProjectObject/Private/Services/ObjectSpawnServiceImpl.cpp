// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "Services/ObjectSpawnServiceImpl.h"
#include "Data/ObjectDefinition.h"
#include "Spawning/ObjectSpawnUtility.h"
#include "Spawning/ObjectSpawnInternal.h"
#include "ProjectObjectModule.h"
#include "GameFramework/Character.h"

#include "Engine/AssetManager.h"

AActor* FObjectSpawnServiceImpl::SpawnFromDefinition(
	UWorld* World,
	FPrimaryAssetId ObjectId,
	const FTransform& Transform,
	FText* OutError)
{
	return ProjectObjectSpawn::SpawnFromDefinition(World, ObjectId, Transform, FActorSpawnParameters(), OutError);
}

#if WITH_EDITOR
AActor* FObjectSpawnServiceImpl::SpawnFromDefinitionWithIdentity(
	UWorld* World,
	FPrimaryAssetId ObjectId,
	const FTransform& Transform,
	FName ActorName,
	const FGuid& ActorGuid,
	FText* OutError)
{
	FActorSpawnParameters Parameters;
	Parameters.Name = ActorName;
	Parameters.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Required_ErrorAndReturnNull;
	Parameters.OverrideActorGuid = ActorGuid;
	return ProjectObjectSpawn::SpawnFromDefinition(World, ObjectId, Transform, Parameters, OutError);
}
#endif

bool FObjectSpawnServiceImpl::AssembleCharacterPresentation(ACharacter* Character, FPrimaryAssetId ObjectId)
{
	if (!Character || Character->HasAuthority() || Character->GetNetMode() != NM_Client) return false;
	const auto* Def = ProjectObjectSpawn::LoadDefinition(ObjectId, nullptr);
	if (!Def || Def->GetPrimaryAssetId() != ObjectId || Def->SpawnClass.LoadSynchronous() != Character->GetClass()) return false;
	// Only definitions with an explicit owner view construct client-local presentation layers.
	if (!Def->HasSection(ObjectSectionIds::View)) return true;
	FText Error;
	if (ProjectObjectSpawn::ApplyComponents(Character, Def, ProjectObjectSpawn::EComponents::CharacterPresentation, &Error)) return true;
	UE_LOG(LogProjectObject, Error, TEXT("Cannot assemble %s: %s"), *ObjectId.ToString(), *Error.ToString());
	return false;
}

bool FObjectSpawnServiceImpl::GetDefinitionIdentity(
	FPrimaryAssetId ObjectId,
	FString& OutIdentity,
	FText* OutError)
{
	UAssetManager& AssetManager = UAssetManager::Get();
	UObjectDefinition* Definition = AssetManager.GetPrimaryAssetObject<UObjectDefinition>(ObjectId);
	if (Definition == nullptr)
	{
		Definition = Cast<UObjectDefinition>(
			AssetManager.GetStreamableManager().LoadSynchronous(AssetManager.GetPrimaryAssetPath(ObjectId), false));
	}
	if (Definition == nullptr || Definition->DefinitionStructureHash.IsEmpty() || Definition->DefinitionContentHash.IsEmpty())
	{
		if (OutError != nullptr)
		{
			*OutError = FText::FromString(TEXT("ObjectDefinition identity is unavailable: ") + ObjectId.ToString());
		}
		return false;
	}
	OutIdentity = Definition->DefinitionStructureHash + TEXT("|") + Definition->DefinitionContentHash;
	return true;
}
