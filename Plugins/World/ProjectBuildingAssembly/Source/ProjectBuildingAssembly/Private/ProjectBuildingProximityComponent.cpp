#include "ProjectBuildingProximityComponent.h"

#include "Interfaces/ProjectBuildingDetailHost.h"
#include "ProjectBuildingInstanceTransform.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/World.h"
#include "WorldPartition/WorldPartitionSubsystem.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Helpers/PCGHelpers.h"
#include "PCGGraph.h"
#include "PCGComponent.h"
#include "RuntimeGen/SchedulingPolicies/PCGSchedulingPolicyBase.h"
#include "Misc/App.h"
#include "PhysicsEngine/BodySetup.h"
#include "Physics/PhysicsInterfaceCore.h"
#include "Physics/PhysicsInterfaceUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogProjectBuildingDetail, Log, All);

void UProjectBuildingProximityComponent::Configure(UActorComponent& Host, UPCGGraph& DemandGraph)
{
    HostComponent = &Host;
    auto* Site = CastChecked<IProjectBuildingDetailHost>(&Host);
    Revision = Site->GetDetailSpec().Revision;
    Site->SetDetailState(Revision, EProjectBuildingDetailState::Distant);
    struct FSiteRadii : FPCGRuntimeGenerationRadii
    {
        FSiteRadii()
        {
            RadiusUnbounded.Default = 3500;
            CleanupRadiusScalar.Default = 1.5f;
            ComputeHash();
        }
    };
    Demand = NewObject<UPCGComponent>(GetOwner(), NAME_None, RF_Transient);
    Demand->GenerationTrigger = EPCGComponentGenerationTrigger::GenerateAtRuntime;
    // Dynamic components skip PostLoad. The setter instantiates the native scheduling policy.
    Demand->SetSchedulingPolicyClass(Demand->SchedulingPolicyClass);
    Demand->bIsComponentPartitioned = false;
    Demand->bOverrideGenerationRadii = true;
    Demand->GenerationRadii = FSiteRadii();
    Demand->OnPCGGraphGeneratedDelegate.AddUObject(this, &ThisClass::RequestDetail);
    Demand->OnPCGGraphCleanedDelegate.AddUObject(this, &ThisClass::RetireDetail);
    Demand->SetGraphLocal(&DemandGraph);
    Demand->RegisterComponent();
}

bool UProjectBuildingProximityComponent::MatchesHost(const UActorComponent& Host) const
{
    const auto* Site = Cast<IProjectBuildingDetailHost>(&Host);
    return IsValid(Demand) && Demand->IsRegistered() && HostComponent.Get() == &Host && Site && Site->GetDetailSpec().Revision == Revision;
}

void UProjectBuildingProximityComponent::RequestDetail(UPCGComponent*)
{
    GetWorld()->GetTimerManager().ClearTimer(OccupancyTimer);
    auto* Host = Cast<IProjectBuildingDetailHost>(HostComponent.Get());
    if (!Host || Loading || !Detail.IsEmpty() || !MatchesHost(*HostComponent.Get())) return;
    if (!Host->SetDetailState(Revision, EProjectBuildingDetailState::AwaitingCollision)) return;
    const auto& Site = Host->GetDetailSpec();
    TArray<FSoftObjectPath> Paths;
    for (const auto& Mesh : Site.Modules) Paths.AddUnique(Mesh.ToSoftObjectPath());
    if (Site.Modules.Num() != 4 || Paths.Contains(FSoftObjectPath()))
    {
        Host->SetDetailState(Revision, EProjectBuildingDetailState::Refused);
        UE_LOG(LogProjectBuildingDetail, Warning, TEXT("Incomplete module references for %s"), *Site.FeatureId);
        return;
    }
    const uint64 Request = ++Generation;
    Loading = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
        FStreamableDelegate::CreateUObject(this, &ThisClass::Realize, Request));
    if (!Loading)
    {
        Host->SetDetailState(Revision, EProjectBuildingDetailState::Refused);
        UE_LOG(LogProjectBuildingDetail, Warning, TEXT("Cannot request modules for %s"), *Site.FeatureId);
    }
}

void UProjectBuildingProximityComponent::Realize(uint64 Request)
{
    if (Request != Generation) return;
    auto Handle = MoveTemp(Loading);
    auto* Host = Cast<IProjectBuildingDetailHost>(HostComponent.Get());
    if (!Host || !IsRegistered() || Host->GetDetailSpec().Revision != Revision) return;
    const auto& S = Host->GetDetailSpec();
    using namespace ProjectBuildingAssembly;
    FInput Input;
    Input.FeatureId = TCHAR_TO_UTF8(*S.FeatureId);
    Input.Width = S.Dimensions.X;
    Input.Depth = S.Dimensions.Y;
    Input.Height = S.Dimensions.Z;
    Input.SupportSpan = S.SupportSpan;
    auto& Kit = Input.Kit;
    Kit.PanelWidth = S.PanelWidth;
    Kit.FloorHeight = S.FloorHeight;
    Kit.WallThickness = S.WallThickness;
    Kit.SlabThickness = S.SlabThickness;
    Kit.FoundationEmbed = S.FoundationEmbed;
    Kit.MaximumSupportSpan = S.MaximumSupportSpan;
    Kit.WindowEvery = S.WindowEvery;
    Kit.MaximumInstances = S.MaximumInstances;
    Kit.EntranceBay = S.EntranceBay;

    FPlan Plan;
    std::string Error;
    if (!Build(Input, Plan, Error) || !FitEntrance(Input, S.ThresholdGround, S.ApproachLow, S.ApproachHigh,
        S.ApproachGrade, Plan, Error))
    {
        Host->SetDetailState(Revision, EProjectBuildingDetailState::Refused);
        UE_LOG(LogProjectBuildingDetail, Warning, TEXT("Refused detail for %s: %s"), *S.FeatureId, UTF8_TO_TCHAR(Error.c_str()));
        return;
    }
    auto* Material = Host->GetDetailMaterial();
    if (!Material || S.Modules.ContainsByPredicate([](const auto& Ref)
        { return !Ref.Get() || (FApp::CanEverRender() && !Ref.Get()->HasValidRenderData()) || !Ref.Get()->GetBodySetup(); }))
    {
        Host->SetDetailState(Revision, EProjectBuildingDetailState::Refused);
        UE_LOG(LogProjectBuildingDetail, Warning, TEXT("Missing render or collision resource for %s"), *S.FeatureId);
        return;
    }
    for (int32 Part = 0; Part < S.Modules.Num(); ++Part)
    {
        TArray<FTransform> Instances;
        for (const auto& Item : Plan.Instances)
        {
            if (static_cast<int32>(Item.Part) == Part)
                Instances.Add(InstanceTransform(Item));
        }
        if (Instances.IsEmpty()) continue;
        auto* Group = NewObject<UInstancedStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
        Group->ComponentTags.Add(PCGHelpers::DefaultPCGTag);
        Group->SetMobility(EComponentMobility::Static);
        Group->SetupAttachment(GetOwner()->GetRootComponent());
        Group->SetCanEverAffectNavigation(false);
        Group->SetStaticMesh(S.Modules[Part].Get());
        Group->SetMaterial(0, Material);
        Group->SetCollisionProfileName(TEXT("BlockAll"));
        Group->AddInstances(Instances, false, false, false);
        Group->RegisterComponent();
        Detail.Add(Group);
        const auto& Bodies = Group->GetInstanceBodies();
        const bool bReady = Bodies.Num() == Instances.Num() && !Bodies.ContainsByPredicate([](const FBodyInstance* Body)
        {
            if (!Body || !Body->IsValidBodyInstance()) return true;
            bool bQueryShape = false;
            FPhysicsCommand::ExecuteRead(Body->GetPhysicsActor(), [&](const FPhysicsActorHandle&)
            {
                TArray<FPhysicsShapeHandle> Shapes;
                Body->GetAllShapes_AssumesLocked(Shapes);
                bQueryShape = Shapes.ContainsByPredicate([](const FPhysicsShapeHandle& Shape) { return FPhysicsInterface::IsQueryShape(Shape); });
            });
            return !bQueryShape;
        });
        if (!Group->IsRegistered() || (FApp::CanEverRender() && !Group->IsRenderStateCreated()) || !Group->IsPhysicsStateCreated() || !bReady)
        {
            UE_LOG(LogProjectBuildingDetail, Warning, TEXT("Unready collision for %s part %d"), *S.FeatureId, Part);
            Release();
            Host->SetDetailState(Revision, EProjectBuildingDetailState::Refused);
            return;
        }
    }
    if (!Host->SetDetailState(Revision, EProjectBuildingDetailState::Ready))
    {
        Release();
        return;
    }
    if (GetWorld()->GetWorldPartition())
    {
        GetWorld()->GetSubsystem<UWorldPartitionSubsystem>()->RegisterStreamingSourceProvider(this);
        bRegisteredSource = true;
    }
}

void UProjectBuildingProximityComponent::RetireDetail(UPCGComponent*)
{
    ++Generation;
    if (Loading) { Loading->CancelHandle(); Loading.Reset(); }
    if (!Detail.IsEmpty() && IsOccupied())
    {
        GetWorld()->GetTimerManager().SetTimer(OccupancyTimer, this, &ThisClass::CheckOccupancy, .25f, true);
        return;
    }
    Release();
}

FBox UProjectBuildingProximityComponent::OccupancyBounds() const
{
    const auto* Host = Cast<IProjectBuildingDetailHost>(HostComponent.Get());
    if (!Host) return FBox(ForceInit);
    const auto& S = Host->GetDetailSpec();
    return FBox(FVector(0, -100 * ProjectBuildingAssembly::EntranceApproachDepth, -100*S.SupportSpan),
        FVector(S.Dimensions.X,S.Dimensions.Y,S.Dimensions.Z)*100);
}

bool UProjectBuildingProximityComponent::IsOccupied() const
{
    const FBox Bounds = OccupancyBounds();
    if (!Bounds.IsValid) return false;
    const FTransform ToLocal = GetOwner()->GetActorTransform().Inverse();
    for (TActorIterator<APawn> It(GetWorld()); It; ++It)
        if (Bounds.Intersect(It->GetComponentsBoundingBox().TransformBy(ToLocal))) return true;
    return false;
}

bool UProjectBuildingProximityComponent::GetStreamingSource(FWorldPartitionStreamingSource& Source) const
{
    if (!IsOccupied()) return false;
    const FBox Bounds = OccupancyBounds();
    Source.Name = GetOwner()->GetFName();
    Source.Location = GetOwner()->GetActorTransform().TransformPosition(Bounds.GetCenter());
    Source.TargetState = EStreamingSourceTargetState::Activated;
    auto& Shape = Source.Shapes.AddDefaulted_GetRef();
    Shape.bUseGridLoadingRange = false;
    Shape.Radius = Bounds.GetExtent().Size();
    return true;
}

void UProjectBuildingProximityComponent::CheckOccupancy()
{
    if (!IsOccupied()) Release();
}

void UProjectBuildingProximityComponent::Release()
{
    if (bRegisteredSource)
    {
        if (auto* Partition = GetWorld()->GetSubsystem<UWorldPartitionSubsystem>())
            Partition->UnregisterStreamingSourceProvider(this);
        bRegisteredSource = false;
    }
    GetWorld()->GetTimerManager().ClearTimer(OccupancyTimer);
    if (auto* Host = Cast<IProjectBuildingDetailHost>(HostComponent.Get())) Host->SetDetailState(Revision, EProjectBuildingDetailState::Distant);
    for (UInstancedStaticMeshComponent* Group : Detail) if (IsValid(Group)) Group->DestroyComponent();
    Detail.Reset();
}

void UProjectBuildingProximityComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (IsValid(Demand))
    {
        Demand->OnPCGGraphGeneratedDelegate.RemoveAll(this);
        Demand->OnPCGGraphCleanedDelegate.RemoveAll(this);
        Demand->DestroyComponent();
    }
    ++Generation;
    if (Loading) { Loading->CancelHandle(); Loading.Reset(); }
    // A partition cell may reactivate this actor before collection.
    if (Reason != EEndPlayReason::Destroyed) HostComponent.Reset();
    Release();
    Demand = nullptr;
    Super::EndPlay(Reason);
}
