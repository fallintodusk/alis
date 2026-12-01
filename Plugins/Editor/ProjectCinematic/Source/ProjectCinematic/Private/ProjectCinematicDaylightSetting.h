// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "MoviePipelineSetting.h"
#include "ProjectCinematicDaylightSetting.generated.h"

class ACinematicGameMode;

UCLASS()
class UProjectCinematicDaylightSetting : public UMoviePipelineSetting
{
	GENERATED_BODY()

public:
	static double GetDaylightAdvance(int32 Frame, double Fps, double Rate, double Hold, double Duration);

	UPROPERTY(EditAnywhere, Category = "Daylight")
	FString StartUtc;

	UPROPERTY(EditAnywhere, Category = "Daylight")
	double Rate = 0.0;

	UPROPERTY(EditAnywhere, Category = "Daylight")
	double AdvanceStartSeconds = 0.0;

	UPROPERTY(EditAnywhere, Category = "Daylight")
	double AdvanceDurationSeconds = 0.0;

protected:
	virtual bool IsValidOnPrimary() const override { return true; }
	virtual bool IsValidOnShots() const override { return false; }
	virtual void SetupForPipelineImpl(UMoviePipeline* InPipeline) override;
	virtual void TeardownForPipelineImpl(UMoviePipeline* InPipeline) override;

private:
	void ApplyFrameTime(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	void Reject(const TCHAR* Reason);

	TWeakObjectPtr<ACinematicGameMode> GameMode;
	FDelegateHandle TickHandle;
	FDateTime Start;
	TOptional<FDateTime> LastApplied;
	double FramesPerSecond = 0.0;
};
