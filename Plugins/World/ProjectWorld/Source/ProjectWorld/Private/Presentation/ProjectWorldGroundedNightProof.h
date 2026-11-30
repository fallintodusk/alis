#pragma once

#include "Containers/Ticker.h"

#if UE_BUILD_DEVELOPMENT
#include "Containers/UnrealString.h"

namespace ProjectWorldGroundedNightProof
{
	bool WriteTourComparisonReceipt(const FString& Image, const FString& Report, FString& OutError);
}

FTSTicker::FDelegateHandle StartProjectWorldGroundedNightProof();
#endif
