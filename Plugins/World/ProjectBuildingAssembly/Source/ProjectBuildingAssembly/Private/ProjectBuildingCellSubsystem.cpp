#include "ProjectBuildingCellSubsystem.h"

#include "Contracts/ProjectMessagingSubsystem.h"
#include "Engine/World.h"
#include "Interfaces/ProjectBuildingDetailHost.h"
#include "ProjectBuildingProximityComponent.h"
#include "PCGGraph.h"
#include "PCGWorldActor.h"
#include "Subsystems/PCGSubsystem.h"
#include "Modules/ModuleManager.h"
#include "ProjectServiceLocator.h"
#include "Subsystems/SubsystemCollection.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, ProjectBuildingAssembly)

bool UProjectBuildingCellSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    // A monolithic game can register this reflected class even with the plugin disabled.
    return FModuleManager::Get().IsModuleLoaded(TEXT("ProjectBuildingAssembly")) && Super::ShouldCreateSubsystem(Outer);
}

bool UProjectBuildingCellSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UProjectBuildingCellSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (auto* Messaging = Collection.InitializeDependency<UProjectMessagingSubsystem>())
    {
        const TWeakObjectPtr<UProjectBuildingCellSubsystem> WeakThis(this);
        Subscription = Messaging->Subscribe(FProjectWorldCellNotice::Topic(), FProjectWorldCellNotice::StaticStruct(),
            [WeakThis](const FProjectWorldMessage& Message)
            {
                if (auto* Self = WeakThis.Get(); Self && Message.Revision > Self->Cells.Revision)
                {
                    Self->Reconcile();
                }
            });
    }
}

void UProjectBuildingCellSubsystem::Deinitialize()
{
    if (auto* Messaging = GetWorld()->GetSubsystem<UProjectMessagingSubsystem>())
    {
        Messaging->Unsubscribe(FProjectWorldCellNotice::Topic(), Subscription);
    }
    Subscription.Reset();
    Cells = {};
    UpdateDetailHosts();
    Super::Deinitialize();
}

void UProjectBuildingCellSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    TimeToReconcile -= DeltaTime;
    if (TimeToReconcile <= 0.0f)
    {
        Reconcile();
    }
}

void UProjectBuildingCellSubsystem::Reconcile()
{
    constexpr float ReconciliationIntervalSeconds = 0.25f;
    TimeToReconcile = ReconciliationIntervalSeconds;
    if (const auto Feed = FProjectServiceLocator::Resolve<IProjectWorldCellFeed>())
    {
        if (Feed->ReadIfChanged(*GetWorld(), Cells.Revision, Cells)) UpdateDetailHosts();
    }
}

void UProjectBuildingCellSubsystem::UpdateDetailHosts()
{
    for (auto It = Proximity.CreateIterator(); It; ++It)
    {
        auto* Component = It.Value().Get();
        const auto* Host = Cells.DetailHosts.Find(It.Key());
        if (!Component || !Host || !Host->IsValid() || !Component->MatchesHost(*Host->Get()))
        {
            if (Component) Component->DestroyComponent();
            It.RemoveCurrent();
        }
    }
    for (const auto& Entry : Cells.DetailHosts)
    {
        auto* Host = Entry.Value.Get();
        if (Proximity.Contains(Entry.Key) || !Host || !Cast<IProjectBuildingDetailHost>(Host)) continue;
        if (!DemandGraph)
        {
            DemandGraph = NewObject<UPCGGraph>(this);
            auto* PCG = GetWorld()->GetSubsystem<UPCGSubsystem>();
            if (PCG && !PCG->GetPCGWorldActor())
            {
                FActorSpawnParameters Params;
                Params.OverrideLevel = GetWorld()->PersistentLevel;
                Params.ObjectFlags = RF_Transient;
                GetWorld()->SpawnActor<APCGWorldActor>(Params);
            }
        }
        auto* Component = NewObject<UProjectBuildingProximityComponent>(Host->GetOwner(), NAME_None, RF_Transient);
        Component->Configure(*Host, *DemandGraph);
        Component->RegisterComponent();
        Proximity.Add(Entry.Key, Component);
    }
}

TStatId UProjectBuildingCellSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UProjectBuildingCellSubsystem, STATGROUP_Tickables);
}
