// Fit the copied torso below the view while preserving arm directions.
#pragma once

#include "ILocalBodyCorrection.h"
#include "BoneControllers/AnimNode_ModifyBone.h"
#include "LocalBodyCorrectionAngleClamp.generated.h"

USTRUCT()
struct FAngleClampSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, meta=(ClampMin="0", ClampMax="75")) float MaxTiltDeg = 75.f;
};

class FLocalBodyCorrectionAngleClamp : public ILocalBodyCorrection
{
public:
	FAngleClampSettings Settings;

	virtual void InitializeNodes(UAnimInstance* AnimInstance, FAnimNode_Base* InputNode) override;
	virtual FAnimNode_Base* GetOutputNode() override;
	virtual void GetNodes(TArray<FAnimNode_Base*>& OutNodes) override;
	virtual void Update(const FSpineLockData& Data) override;
	virtual void EvaluateGameThread(const FLocalBodyFrameContext& Context, FSpineLockData& OutData) override;

private:
	FAnimNode_ModifyBone FacingNode;
	FAnimNode_ModifyBone TorsoNode;
	FAnimNode_ModifyBone ArmLeftNode;
	FAnimNode_ModifyBone ArmRightNode;
	FAnimNode_ModifyBone NeckNode;
};
