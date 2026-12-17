#pragma once

#include "Math/Transform.h"
#include "ProjectBuildingAssemblyPlan.h"

namespace ProjectBuildingAssembly
{
    inline FTransform InstanceTransform(const FInstance& Item)
    {
        return FTransform(FRotator(0, Item.Yaw, 0), FVector(Item.X, Item.Y, Item.Z) * 100,
            FVector(Item.Width, Item.Depth, Item.Height));
    }
}
