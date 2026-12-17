#pragma once

#include "Components/ActorComponent.h"
#include "WorldPartition/WorldPartitionStreamingSource.h"
#include "ProjectBuildingProximityComponent.generated.h"

class UInstancedStaticMeshComponent;
class UPCGComponent;
class UPCGGraph;
struct FStreamableHandle;

UCLASS(Transient)
class UProjectBuildingProximityComponent final : public UActorComponent, public IWorldPartitionStreamingSourceProvider
{
    GENERATED_BODY()

public:
    void Configure(UActorComponent& Host, UPCGGraph& DemandGraph);
    bool MatchesHost(const UActorComponent& Host) const;

protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    void RequestDetail(UPCGComponent*);
    void RetireDetail(UPCGComponent*);
    void Realize(uint64 Request);
    void Release();
    void CheckOccupancy();
    FBox OccupancyBounds() const;
    bool IsOccupied() const;
    virtual bool GetStreamingSource(FWorldPartitionStreamingSource& Source) const override;
    virtual const UObject* GetStreamingSourceOwner() const override { return this; }
    bool bRegisteredSource = false;

    FTimerHandle OccupancyTimer;

    UPROPERTY(Transient) TObjectPtr<UPCGComponent> Demand;
    TWeakObjectPtr<UActorComponent> HostComponent;
    FString Revision;
    uint64 Generation = 0;
    TSharedPtr<FStreamableHandle> Loading;
    UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Detail;
};
