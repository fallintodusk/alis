// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "Components/SkeletalMeshComponent.h"
#include "ProjectVisualBodyMeshComponent.generated.h"

/** A visual layer can adjust a freshly evaluated pose before followers and rendering read it. */
UCLASS()
class PROJECTOBJECTCAPABILITIES_API UProjectVisualBodyMeshComponent : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	DECLARE_DELEGATE_TwoParams(FAdjustPose, USkeletalMeshComponent&, TArray<FTransform>&);
	FAdjustPose AdjustPose;

	virtual void FinalizeBoneTransform() override
	{
		if (bNeedToFlipSpaceBaseBuffers && IsInGameThread() && !IsSimulatingPhysics())
		{
			AdjustPose.ExecuteIfBound(*this, GetEditableComponentSpaceTransforms());
		}
		Super::FinalizeBoneTransform();
	}
};
