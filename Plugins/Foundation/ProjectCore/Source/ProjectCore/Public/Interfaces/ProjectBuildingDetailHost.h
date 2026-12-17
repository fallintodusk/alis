#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "ProjectBuildingDetailHost.generated.h"

class UMaterialInterface;
class UStaticMesh;

// Cooked inputs for an admitted rectangular site. Lengths are metres in its actor frame.
USTRUCT()
struct PROJECTCORE_API FProjectBuildingDetailSpec
{
    GENERATED_BODY()

    UPROPERTY() FString FeatureId;
    UPROPERTY() FString Revision;
    UPROPERTY() FVector Dimensions = FVector::ZeroVector;
    UPROPERTY() double SupportSpan = 0;
    UPROPERTY() double PanelWidth = 0;
    UPROPERTY() double FloorHeight = 0;
    UPROPERTY() double WallThickness = 0;
    UPROPERTY() double SlabThickness = 0;
    UPROPERTY() double FoundationEmbed = 0;
    UPROPERTY() double MaximumSupportSpan = 0;
    UPROPERTY() int32 WindowEvery = 0;
    UPROPERTY() int32 MaximumInstances = 0;
    UPROPERTY() int32 EntranceBay = 0;
    UPROPERTY() double ThresholdGround = 0;
    UPROPERTY() double ApproachLow = 0;
    UPROPERTY() double ApproachHigh = 0;
    UPROPERTY() double ApproachGrade = 0;
    // Ordered wall, window, floor and roof. References stay soft until near demand.
    UPROPERTY() TArray<TSoftObjectPtr<UStaticMesh>> Modules;
};

enum class EProjectBuildingDetailState : uint8 { Distant, AwaitingCollision, Ready, Refused };

UINTERFACE(MinimalAPI)
class UProjectBuildingDetailHost : public UInterface
{
    GENERATED_BODY()
};

class PROJECTCORE_API IProjectBuildingDetailHost
{
    GENERATED_BODY()

public:
    virtual const FProjectBuildingDetailSpec& GetDetailSpec() const = 0;
    virtual UMaterialInterface* GetDetailMaterial() const = 0;
    virtual bool SetDetailState(const FString& Revision, EProjectBuildingDetailState State) = 0;
};
