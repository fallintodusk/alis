#pragma once

#include "ProjectWorldBuildingAssembly.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS
class AStaticMeshActor;
class FAutomationTestBase;
class UStaticMesh;
// A disposable exchange of the selected collision in an actual streamed PIE cell.
struct FProjectBuildingNeighborhood
{
    ProjectWorldBuildingAssembly::FPrepared Fit;
    FString CellId, OriginalDigest;
    FVector NeighborRoof, TargetRoof;
    TWeakObjectPtr<AActor> Detail;
    TStrongObjectPtr<UStaticMesh> OriginalMesh;
    int32 Visits = 0;

    bool LocateProbes(const FProjectWorldBuildingMeshBuildResult& Full);
    AStaticMeshActor* FindMassing(UWorld& World) const;
    bool Enter(UWorld& World, FAutomationTestBase& Test);
    bool Leave(UWorld& World, FAutomationTestBase& Test);
};
#endif
