#pragma once

#include "Contracts/ProjectWorldMessage.h"
#include "Subsystems/WorldSubsystem.h"
#include "ProjectMessagingSubsystem.generated.h"

UCLASS()
class PROJECTMESSAGING_API UProjectMessagingSubsystem final : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    using FListener = TFunction<void(const FProjectWorldMessage&)>;
    using FTransport = TFunction<EProjectMessagePublishResult(const FProjectWorldMessage&)>;

    FDelegateHandle Subscribe(FName Topic, const UScriptStruct* PayloadType, FListener Listener);
    void Unsubscribe(FName Topic, FDelegateHandle Handle);
    EProjectMessagePublishResult Publish(const FProjectWorldMessage& Message) const;

    bool RegisterTransport(UWorldSubsystem& Owner, FTransport Transport);
    void UnregisterTransport(const UWorldSubsystem& Owner);
    void Deliver(const UWorldSubsystem& Owner, const FProjectWorldMessage& Message);

    virtual void Deinitialize() override;

protected:
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
    struct FSubscription
    {
        const UScriptStruct* PayloadType;
        FListener Listener;
    };

    using FTopicListeners = TMap<FDelegateHandle, TSharedPtr<FSubscription>>;
    TMap<FName, FTopicListeners> Listeners;
    TWeakObjectPtr<UWorldSubsystem> TransportOwner;
    FTransport Send;
    bool bClosed = false;
};
