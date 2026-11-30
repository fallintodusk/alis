#pragma once

#include "Commandlets/Commandlet.h"
#include "ProjectVFXGeneratePassageCommandlet.generated.h"

UCLASS()
class UProjectVFXGeneratePassageCommandlet final : public UCommandlet
{
	GENERATED_BODY()

public:
	UProjectVFXGeneratePassageCommandlet();
	int32 Main(const FString& Params) override;
};
