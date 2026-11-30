#pragma once

#include "CoreMinimal.h"

class UProjectAmbientPassageAsset;
class UStaticMesh;
class UNiagaraSystem;

namespace ProjectVFXPassage
{
	UStaticMesh* BuildMesh(UObject& Owner, float CullDistanceCm);
	bool BuildSystem(UNiagaraSystem& System, const UProjectAmbientPassageAsset& Recipe, float CullDistanceCm);
}
