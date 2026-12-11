#pragma once

#include "AsyncMessageSystemBase.h"
#include "Contracts/ProjectMessagingSubsystem.h"
#include "ProjectAsyncMessagingSubsystem.generated.h"

UCLASS()
class UProjectAsyncMessagingSubsystem final : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;

protected:
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
    EProjectMessagePublishResult Enqueue(const FProjectWorldMessage& Message);

    UPROPERTY(Transient)
    TObjectPtr<UProjectMessagingSubsystem> Messaging;

    UPROPERTY(Transient)
    TArray<FProjectWorldMessage> Pending;

    TWeakPtr<FAsyncMessageSystemBase> Backend;
    FAsyncMessageHandle NativeSubscription;
};
