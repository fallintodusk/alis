// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "CoreMinimal.h"
#include "WorldPartition/WorldPartitionHandle.h"

class UWorld;

namespace ProjectWorldVerify
{
	/** The caller owns map admission and must retain References through the entire capture. */
	PROJECTWORLDEDITOR_API UWorld* LoadSavedMap(const FString& Map, TArray<FWorldPartitionReference>& References,
		FString& OutError);

	PROJECTWORLDEDITOR_API int32 WriteSavedProjection(UWorld& World, const FString& Map,
		const FString& ProfilePath, const FString& ResultPath,
		const FString* SamplesPath = nullptr, const FString* RuntimeHash = nullptr);
}
