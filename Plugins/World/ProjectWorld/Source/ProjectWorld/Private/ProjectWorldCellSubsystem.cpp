#include "ProjectWorldCellSubsystem.h"

#include "Contracts/ProjectMessagingSubsystem.h"
#include "Engine/World.h"
#include "ProjectWorldBuildingSitesComponent.h"

bool UProjectWorldCellSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

EProjectMessagePublishResult UProjectWorldCellSubsystem::CommitCellChange(FName CellId, bool bAvailable)
{
    check(IsInGameThread());
    if (CellId.IsNone() || SiteOwners.Contains(CellId))
    {
        return EProjectMessagePublishResult::InvalidMessage;
    }
    return CommitCellRevision(CellId, bAvailable);
}

bool UProjectWorldCellSubsystem::RegisterBuildingSites(UProjectWorldBuildingSitesComponent& Owner,
    const FProjectWorldBuildingCellSites& Sites)
{
    check(IsInGameThread());
    if (SiteOwners.Contains(Sites.CellId) || Snapshot.AvailableCells.Contains(Sites.CellId))
    {
        return false;
    }
    SiteOwners.Add(Sites.CellId, &Owner);
    Snapshot.BuildingSites.Add(Sites.CellId, MakeShared<const FProjectWorldBuildingCellSites>(Sites));
    CommitCellRevision(Sites.CellId, true);
    return true;
}

void UProjectWorldCellSubsystem::UnregisterBuildingSites(UProjectWorldBuildingSitesComponent& Owner, FName CellId)
{
    check(IsInGameThread());
    const TWeakObjectPtr<UProjectWorldBuildingSitesComponent>* Registered = SiteOwners.Find(CellId);
    if (Registered && Registered->HasSameIndexAndSerialNumber(TWeakObjectPtr<UProjectWorldBuildingSitesComponent>(&Owner)))
    {
        SiteOwners.Remove(CellId);
        Snapshot.BuildingSites.Remove(CellId);
        CommitCellRevision(CellId, false);
    }
}

EProjectMessagePublishResult UProjectWorldCellSubsystem::CommitCellRevision(FName CellId, bool bAvailable)
{
    ++Snapshot.Revision;
    if (bAvailable)
    {
        Snapshot.AvailableCells.Add(CellId, Snapshot.Revision);
    }
    else
    {
        Snapshot.AvailableCells.Remove(CellId);
    }

    if (UProjectMessagingSubsystem* Messaging = GetWorld()->GetSubsystem<UProjectMessagingSubsystem>())
    {
        FProjectWorldCellNotice Notice;
        Notice.bAvailable = bAvailable;
        FProjectWorldMessage Message;
        Message.Topic = FProjectWorldCellNotice::Topic();
        Message.Subject = CellId;
        Message.Revision = Snapshot.Revision;
        Message.Payload = FInstancedStruct::Make(Notice);
        return Messaging->Publish(Message);
    }
    return EProjectMessagePublishResult::Unavailable;
}

bool UProjectWorldCellSubsystem::ReadIfChanged(int64 PreviousRevision, FProjectWorldCellSnapshot& OutSnapshot) const
{
    check(IsInGameThread());
    if (PreviousRevision == Snapshot.Revision)
    {
        return false;
    }
    OutSnapshot = Snapshot;
    return true;
}
