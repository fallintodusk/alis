// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "CoreMinimal.h"

class FAutomationTestBase;
class USkeletalMeshComponent;

namespace ClipMatrixHelpers
{
class FSplineContactProbe
{
	struct FData;
	TSharedPtr<FData> Data;
public:
	void Capture(uint64 Frame, FName Phase, USkeletalMeshComponent& Body, USkeletalMeshComponent& Owner,
		bool bWorldRejected, bool bOwnerRejected);
	bool Verify(FAutomationTestBase& Test);
};
}
