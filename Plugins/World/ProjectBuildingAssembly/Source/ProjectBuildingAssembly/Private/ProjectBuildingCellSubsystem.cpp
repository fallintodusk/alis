#include "ProjectBuildingCellSubsystem.h"

#include "Contracts/ProjectMessagingSubsystem.h"
#include "Engine/World.h"
#include "Modules/ModuleManager.h"
#include "ProjectServiceLocator.h"
#include "Subsystems/SubsystemCollection.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, ProjectBuildingAssembly)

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
        Feed->ReadIfChanged(*GetWorld(), Cells.Revision, Cells);
    }
}

TStatId UProjectBuildingCellSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UProjectBuildingCellSubsystem, STATGROUP_Tickables);
}
