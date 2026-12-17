#pragma once
#include "CoreMinimal.h"
#include "ProjectBuildingAssemblyPlan.h"
class AActor;
class UWorld;
class UMaterialInterface;
class UStaticMesh;
struct FProjectBuildingDetailSpec;

namespace ProjectBuildingAssembly
{

    PROJECTBUILDINGASSEMBLYEDITOR_API FProjectBuildingDetailSpec DescribeDetail(const FInput& Input, const FVector4d& Approach, const FString& Revision);
    PROJECTBUILDINGASSEMBLYEDITOR_API bool ReadKit(const FString& Path, FKit& Out, FString& Error);
    PROJECTBUILDINGASSEMBLYEDITOR_API bool ApplyDesign(const FPrimaryAssetId& Id, FKit& Kit, FString& Error);
    PROJECTBUILDINGASSEMBLYEDITOR_API FString GeometryIdentity(const FString& FeatureId,
        const FPlan& Plan, const FKit& Kit, const FTransform& Transform);
    PROJECTBUILDINGASSEMBLYEDITOR_API bool Apply(UWorld& World, const FString& FeatureId,
        const FPlan& Plan, const FKit& Kit, const FTransform& Transform, UMaterialInterface* Material,
        AActor*& OutActor, bool& Reused, FString& Error);
    PROJECTBUILDINGASSEMBLYEDITOR_API bool Matches(const AActor& Actor, const FString& Identity,
        const FPlan& Plan, const FKit& Kit, const FTransform& Transform, UMaterialInterface* Material);
}
