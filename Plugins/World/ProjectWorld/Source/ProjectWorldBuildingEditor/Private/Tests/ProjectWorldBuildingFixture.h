#pragma once
#include "CoreMinimal.h"
#include "MeshDescription.h"

class UMaterialInterface;
class UStaticMeshComponent;
class FJsonObject;
struct FProjectWorldCanonicalCell;
struct FProjectWorldCanonicalBundle;

#if WITH_DEV_AUTOMATION_TESTS
namespace ProjectWorldBuildingFixture
{
    UStaticMesh* Mesh(UObject* Outer, FMeshDescription& Description, UMaterialInterface* Material, const UStaticMesh* Reference = nullptr);
    UStaticMeshComponent* Put(UWorld& World, FMeshDescription& Mesh, const FVector& Origin,
        UMaterialInterface* Material, const TCHAR* Name);
    FMeshDescription GroundMesh(const FProjectWorldCanonicalCell& Cell, const FBox2D& Bounds,
        const FProjectWorldCanonicalBundle& Bundle, const FVector& Origin, FString& Error);
    bool Capture(UWorld& World, const AActor& Building, const FVector& Target, const FString& Path, FJsonObject& Evidence);
}
#endif
