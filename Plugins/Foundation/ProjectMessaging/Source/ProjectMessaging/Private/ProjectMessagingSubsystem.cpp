#include "Contracts/ProjectMessagingSubsystem.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, ProjectMessaging)

bool UProjectMessagingSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

FDelegateHandle UProjectMessagingSubsystem::Subscribe(FName Topic, const UScriptStruct* PayloadType, FListener Listener)
{
    check(IsInGameThread());
    if (bClosed || Topic.IsNone() || !PayloadType || !Listener)
    {
        return {};
    }
    const FDelegateHandle Handle(FDelegateHandle::GenerateNewHandle);
    Listeners.FindOrAdd(Topic).Add(Handle, MakeShared<FSubscription>(FSubscription{PayloadType, MoveTemp(Listener)}));
    return Handle;
}

void UProjectMessagingSubsystem::Unsubscribe(FName Topic, FDelegateHandle Handle)
{
    check(IsInGameThread());
    if (FTopicListeners* TopicListeners = Listeners.Find(Topic))
    {
        TopicListeners->Remove(Handle);
        if (TopicListeners->IsEmpty())
        {
            Listeners.Remove(Topic);
        }
    }
}

EProjectMessagePublishResult UProjectMessagingSubsystem::Publish(const FProjectWorldMessage& Message) const
{
    check(IsInGameThread());
    if (Message.Topic.IsNone() || Message.Subject.IsNone() || Message.Revision <= 0 || !Message.Payload.IsValid())
    {
        return EProjectMessagePublishResult::InvalidMessage;
    }
    if (bClosed || !TransportOwner.IsValid() || !Send)
    {
        return EProjectMessagePublishResult::Unavailable;
    }
    if (const FTopicListeners* TopicListeners = Listeners.Find(Message.Topic))
    {
        for (const auto& Entry : *TopicListeners)
        {
            if (Entry.Value->PayloadType == Message.Payload.GetScriptStruct())
            {
                return Send(Message);
            }
        }
    }
    return EProjectMessagePublishResult::NoSubscribers;
}

bool UProjectMessagingSubsystem::RegisterTransport(UWorldSubsystem& Owner, FTransport Transport)
{
    check(IsInGameThread());
    if (bClosed || Owner.GetWorld() != GetWorld() || TransportOwner.IsValid() || !Transport)
    {
        return false;
    }
    TransportOwner = &Owner;
    Send = MoveTemp(Transport);
    return true;
}

void UProjectMessagingSubsystem::UnregisterTransport(const UWorldSubsystem& Owner)
{
    check(IsInGameThread());
    if (TransportOwner.Get() == &Owner)
    {
        TransportOwner.Reset();
        Send.Reset();
    }
}

void UProjectMessagingSubsystem::Deliver(const UWorldSubsystem& Owner, const FProjectWorldMessage& Message)
{
    check(IsInGameThread());
    if (bClosed || TransportOwner.Get() != &Owner)
    {
        return;
    }
    TArray<FDelegateHandle> Handles;
    if (const FTopicListeners* TopicListeners = Listeners.Find(Message.Topic))
    {
        TopicListeners->GenerateKeyArray(Handles);
    }
    for (const FDelegateHandle Handle : Handles)
    {
        if (bClosed || TransportOwner.Get() != &Owner)
        {
            return;
        }
        const FTopicListeners* TopicListeners = Listeners.Find(Message.Topic);
        const TSharedPtr<FSubscription>* Entry = TopicListeners ? TopicListeners->Find(Handle) : nullptr;
        if (Entry && (*Entry)->PayloadType == Message.Payload.GetScriptStruct())
        {
            // The callback can unsubscribe itself or another listener.
            const TSharedPtr<FSubscription> Active = *Entry;
            Active->Listener(Message);
        }
    }
}

void UProjectMessagingSubsystem::Deinitialize()
{
    bClosed = true;
    TransportOwner.Reset();
    Send.Reset();
    Listeners.Reset();
    Super::Deinitialize();
}
