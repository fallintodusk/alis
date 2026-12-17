#pragma once

#include "Interfaces/ProjectBuildingDesignProvider.h"

class FObjectBuildingDesignProvider final : public IProjectBuildingDesignProvider
{
public:
    bool ReadDesign(const FPrimaryAssetId& Id, FProjectBuildingDesign& Out, FString& Error) const override;
};
