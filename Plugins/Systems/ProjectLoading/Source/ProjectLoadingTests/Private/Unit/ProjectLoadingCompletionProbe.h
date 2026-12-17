// License terms: see repository root LICENSE.

#pragma once

#include "ProjectLoadingSubsystem.h"
#include "ProjectLoadingCompletionProbe.generated.h"

UCLASS(Transient)
class UProjectLoadingCompletionProbe : public UObject
{
	GENERATED_BODY()

public:
	TSharedPtr<ILoadingHandle> ObservedHandle;
	FLoadRequest NextRequest;
	bool bSawFinalProgress = false;
	bool bAdmittedDuringProgress = false;
	bool bAdmittedDuringCompletion = false;
	FName CompletedExperience;

	UFUNCTION()
	void OnProgress(float Progress)
	{
		if (!bSawFinalProgress && Progress == 1.0f && ObservedHandle.IsValid() && ObservedHandle->IsCompleted())
		{
			bSawFinalProgress = true;
			bAdmittedDuringProgress = GetTypedOuter<UProjectLoadingSubsystem>()->StartLoad(NextRequest).IsValid();
		}
	}

	UFUNCTION()
	void OnCompleted(const FLoadRequest& Request, const FProjectLoadTelemetry& Telemetry)
	{
		CompletedExperience = Request.ExperienceName;
		bAdmittedDuringCompletion = GetTypedOuter<UProjectLoadingSubsystem>()->StartLoad(NextRequest).IsValid();
	}
};
