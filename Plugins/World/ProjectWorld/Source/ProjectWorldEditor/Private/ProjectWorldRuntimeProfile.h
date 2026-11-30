// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "CoreMinimal.h"

struct FProjectWorldRuntimeBudgets
{
	int64 GeneratedSourceBytes = 0;
	int64 ProceduralMeshBufferBytes = 0;
	int32 GeneratedActorCount = 0;
	int32 MeshSectionDrawCallUpperBound = 0;
	double RegenerationSeconds = 0.0;
	double P95FrameTimeMilliseconds = 0.0;
};

struct FProjectWorldRuntimeProfile
{
	FString ProfileId;
	FString ProfileHash;
	FString ProfileKind;
	bool bEnvironmentTimeEnabled = false;
	bool bCosmeticStars = false;
	FString EnvironmentTimeZone;
	FString GridId;
	FString RuntimePartitionClass;
	int32 RuntimeCellSizeMeters = 0;
	int32 RuntimeLoadingRangeMeters = 0;
	bool bBlockOnSlowStreaming = false;
	FString RouteId;
	FString RouteFeatureId;
	double EndpointInsetMeters = 0.0;
	double RouteSurfaceOffsetMeters = 0.0;
	double NavigationPaddingMeters = 0.0;
	double NavigationHeightMeters = 0.0;
	FString ProductSpawnAnchor;
	double ProductSpawnHeightAboveTerrainMeters = 0.0;
	double ProductSpawnYawDegrees = 0.0;
	double ProductSpawnPitchDegrees = 0.0;
	FString NanitePolicy;
	FString InstancingPolicy;
	FString HlodPolicy;
	FProjectWorldRuntimeBudgets Budgets;
};

namespace ProjectWorldRuntimeProfile
{
	bool Load(
		const FString& Path,
		FProjectWorldRuntimeProfile& OutProfile,
		FString& OutErrorCode,
		FString& OutError);
}
