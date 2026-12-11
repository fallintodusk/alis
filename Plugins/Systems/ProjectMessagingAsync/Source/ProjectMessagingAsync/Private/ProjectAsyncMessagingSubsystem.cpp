#include "ProjectAsyncMessagingSubsystem.h"

#include "AsyncMessage.h"
#include "AsyncMessageWorldSubsystem.h"
#include "Modules/ModuleManager.h"
#include "NativeGameplayTags.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Subsystems/SubsystemCollection.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, ProjectMessagingAsync)

UE_DEFINE_GAMEPLAY_TAG_STATIC(ProjectMessageEnvelopeTag, "Project.Messaging.World.Envelope");

namespace
{
    constexpr int32 MaxPending = 512;
    constexpr int32 MaxPerTick = 128;
}

bool UProjectAsyncMessagingSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UProjectAsyncMessagingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Messaging = Collection.InitializeDependency<UProjectMessagingSubsystem>();
    Collection.InitializeDependency<UAsyncMessageWorldSubsystem>();
    const TSharedPtr<FAsyncMessageSystemBase> System = UAsyncMessageWorldSubsystem::GetSharedMessageSystem(GetWorld());
    if (!System || !Messaging)
    {
        return;
    }

    const FAsyncMessageId Route(ProjectMessageEnvelopeTag);
    const TWeakObjectPtr<UProjectAsyncMessagingSubsystem> WeakThis(this);
    NativeSubscription = System->BindListener(Route, [WeakThis, Route](const FAsyncMessage& Notice)
    {
        UProjectAsyncMessagingSubsystem* Self = WeakThis.Get();
        if (Self && Self->Messaging && Notice.GetMessageSourceId() == Route)
        {
            if (const auto* Message = Notice.GetPayloadData<const FProjectWorldMessage>())
            {
                Self->Messaging->Deliver(*Self, *Message);
            }
        }
    }, FAsyncMessageBindingOptions(TG_PrePhysics));

    if (NativeSubscription.IsValid() && Messaging->RegisterTransport(*this, [WeakThis](const FProjectWorldMessage& Message)
    {
        if (UProjectAsyncMessagingSubsystem* Self = WeakThis.Get())
        {
            return Self->Enqueue(Message);
        }
        return EProjectMessagePublishResult::Unavailable;
    }))
    {
        Backend = System;
    }
    else if (NativeSubscription.IsValid())
    {
        System->UnbindListener(NativeSubscription);
        NativeSubscription = {};
    }
}

EProjectMessagePublishResult UProjectAsyncMessagingSubsystem::Enqueue(const FProjectWorldMessage& Message)
{
    if (!Backend.IsValid())
    {
        return EProjectMessagePublishResult::Unavailable;
    }
    if (FProjectWorldMessage* Existing = Pending.FindByPredicate([&](const FProjectWorldMessage& Entry)
    {
        return Entry.Topic == Message.Topic && Entry.Subject == Message.Subject
            && Entry.Payload.GetScriptStruct() == Message.Payload.GetScriptStruct();
    }))
    {
        if (Message.Revision > Existing->Revision)
        {
            *Existing = Message;
        }
        return EProjectMessagePublishResult::Queued;
    }
    if (Pending.Num() == MaxPending)
    {
        return EProjectMessagePublishResult::Backpressured;
    }
    Pending.Add(Message);
    return EProjectMessagePublishResult::Queued;
}

void UProjectAsyncMessagingSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    TRACE_CPUPROFILER_EVENT_SCOPE(ProjectAsyncMessaging_Flush);
    const TSharedPtr<FAsyncMessageSystemBase> System = Backend.Pin();
    if (!System || Pending.IsEmpty())
    {
        return;
    }
    const FAsyncMessageId Route(ProjectMessageEnvelopeTag);
    int32 Sent = 0;
    const int32 Count = FMath::Min(Pending.Num(), MaxPerTick);
    while (Sent < Count && System->QueueMessageForBroadcast(Route, FConstStructView::Make(Pending[Sent])))
    {
        ++Sent;
    }
    Pending.RemoveAt(0, Sent, EAllowShrinking::No);
}

TStatId UProjectAsyncMessagingSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UProjectAsyncMessagingSubsystem, STATGROUP_Tickables);
}

void UProjectAsyncMessagingSubsystem::Deinitialize()
{
    if (Messaging)
    {
        Messaging->UnregisterTransport(*this);
        Messaging = nullptr;
    }
    if (const TSharedPtr<FAsyncMessageSystemBase> System = Backend.Pin())
    {
        System->UnbindListener(NativeSubscription);
    }
    Backend.Reset();
    Pending.Reset();
    Super::Deinitialize();
}
