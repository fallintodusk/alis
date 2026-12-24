// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

class IAutomationLatentCommand;
class FAutomationTestBase;
class UAnimInstance;
class USkeletalMeshComponent;

namespace ClipMatrixHelpers
{
struct FPlantSignal;
TSharedRef<IAutomationLatentCommand> CaptureMotion(FAutomationTestBase& Test);

// Observe the blend tree without forcing the primary instance into immediate update.
class FGroundingAudit
{
	int32 Leg = INDEX_NONE, Placement = INDEX_NONE;
	TWeakObjectPtr<UAnimInstance> Instance;
	TArray<int32> Controls;
public:
	bool Begin(USkeletalMeshComponent& Mesh, const FString& Role, const FString& Root);
	bool Sample(FJsonObject& Row, const FString& Role) const;
	void ReadPlantSignals(FPlantSignal (&Feet)[2]) const;
};
}
