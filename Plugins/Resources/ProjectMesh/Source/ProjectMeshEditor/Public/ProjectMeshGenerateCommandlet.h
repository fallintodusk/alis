#pragma once

#include "Commandlets/Commandlet.h"
#include "ProjectMeshGenerateCommandlet.generated.h"

UCLASS()
class UProjectMeshGenerateCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UProjectMeshGenerateCommandlet();
    int32 Main(const FString& Params) override;
};
