// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "CoreMinimal.h"
#include "UObject/PrimaryAssetId.h"

class AActor;
class UObjectDefinition;
namespace ProjectObjectSpawn
{
	void CreateTriggers(AActor* SpawnedActor, const UObjectDefinition* Def);
	enum class EComponents { All, CharacterPresentation };
	bool IsPresentationCapability(FName Type);
	bool BuildComponents(AActor* SpawnedActor, const UObjectDefinition* Def, EComponents Mode, FText* OutError);
	bool ApplyComponents(AActor* SpawnedActor, const UObjectDefinition* Def, EComponents Mode, FText* OutError);
	UObjectDefinition* LoadDefinition(FPrimaryAssetId ObjectId, FText* OutError);
}
