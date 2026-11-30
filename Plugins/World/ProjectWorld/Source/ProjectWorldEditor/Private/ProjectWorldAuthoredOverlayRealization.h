// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "CoreMinimal.h"

struct FProjectWorldAuthoredOverlaySet;
struct FProjectWorldAuthoredAnchorEvidence;
struct FProjectWorldCanonicalBundle;
struct FProjectWorldRealizationResult;
class AActor;
class UWorld;

namespace ProjectWorldAuthoredOverlayRealization
{
	bool IsPlacementAnchor(const AActor& Actor);

	bool ReconcilePlacements(
		UWorld* World, const FString& MapPackage,
		const TArray<FProjectWorldAuthoredAnchorEvidence>& Anchors, bool bApply,
		FProjectWorldRealizationResult& OutResult, TArray<FString>& OutPackages, FString& OutError);

	bool Resolve(
		const FProjectWorldCanonicalBundle& Bundle,
		const FString& ProfilePath,
		FProjectWorldAuthoredOverlaySet& OutSet,
		FProjectWorldRealizationResult& OutResult,
		FString& OutErrorCode,
		FString& OutError);

	bool Apply(
		UWorld* World,
		const FProjectWorldCanonicalBundle& Bundle,
		const FProjectWorldAuthoredOverlaySet& Set,
		FProjectWorldRealizationResult& OutResult,
		FString& OutError);
}
