#include "ProjectWorldBuildingFallback.h"
#include "ProjectWorldCellSubsystem.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/Pawn.h"

DEFINE_LOG_CATEGORY_STATIC(LogProjectWorldBuildingFallback, Log, All);

void UProjectWorldBuildingFallback::OnRegister()
{
    Super::OnRegister();
    if (GetCollisionEnabled() != ECollisionEnabled::NoCollision) AllowExistingPawnsToExit();
}

void UProjectWorldBuildingFallback::AllowExistingPawnsToExit()
{
    if (!GetWorld() || !GetWorld()->IsGameWorld() || !GetStaticMesh()) return;
    const FBox Local = GetStaticMesh()->GetBoundingBox();
    const FVector Extent = Local.GetExtent() * GetComponentScale().GetAbs() - FVector(.1);
    if (Extent.GetMin() <= 0) return;
    TArray<FOverlapResult> Hits;
    GetWorld()->OverlapMultiByObjectType(Hits, GetComponentTransform().TransformPosition(Local.GetCenter()),
        GetComponentQuat(), FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeBox(Extent));
    for (const auto& Hit : Hits)
    {
        const auto* Pawn = Cast<APawn>(Hit.GetActor());
        if (!Pawn) continue;
        const auto* Move = Pawn->GetMovementComponent();
        auto* Body = Move ? Move->UpdatedPrimitive.Get() : Cast<UPrimitiveComponent>(Pawn->GetRootComponent());
        if (!Body || Hit.GetComponent() != Body || Body->GetMoveIgnoreComponents().Contains(this) ||
            !Local.IsInside(GetComponentTransform().InverseTransformPosition(Body->GetComponentLocation()))) continue;
        // A cell can arrive around an existing pawn. Only that pawn can sweep out through this guard.
        Body->IgnoreComponentWhenMoving(this, true);
        Body->TransformUpdated.AddUObject(this, &ThisClass::PawnMoved);
        Exiting.Add(Body);
    }
}

void UProjectWorldBuildingFallback::PawnMoved(USceneComponent* Component, EUpdateTransformFlags, ETeleportType)
{
    auto* Body = CastChecked<UPrimitiveComponent>(Component);
    if (ComponentOverlapComponent(Body, Body->GetComponentLocation(), Body->GetComponentQuat(), FCollisionQueryParams::DefaultQueryParam)) return;
    Body->IgnoreComponentWhenMoving(this, false);
    Body->TransformUpdated.RemoveAll(this);
    Exiting.RemoveSwap(Body);
}

void UProjectWorldBuildingFallback::ClearExitPermissions()
{
    for (auto& Ref : Exiting)
        if (auto* Body = Ref.Get())
        {
            Body->IgnoreComponentWhenMoving(this, false);
            Body->TransformUpdated.RemoveAll(this);
        }
    Exiting.Reset();
}

void UProjectWorldBuildingFallback::OnUnregister()
{
    ClearExitPermissions();
    Super::OnUnregister();
}

void UProjectWorldBuildingFallback::BeginPlay()
{
    Super::BeginPlay();
    SetDetailState(Site.Revision, EProjectBuildingDetailState::Distant);
    if (auto* Cells = GetWorld()->GetSubsystem<UProjectWorldCellSubsystem>())
    {
        if (!Cells->SetDetailHost(*this, true))
        {
            UE_LOG(LogProjectWorldBuildingFallback, Error, TEXT("Cannot register building fallback for %s in %s"), *Site.FeatureId, *GetNameSafe(GetWorld()));
        }
    }
}

bool UProjectWorldBuildingFallback::SetDetailState(const FString& Revision, EProjectBuildingDetailState State)
{
    if (Revision.IsEmpty() || Revision != Site.Revision || !IsRegistered() || !GetStaticMesh()) return false;
    if (State == EProjectBuildingDetailState::Ready) ClearExitPermissions();
    else if (GetCollisionEnabled() == ECollisionEnabled::NoCollision) AllowExistingPawnsToExit();
    DetailState = State;
    SetVisibility(State != EProjectBuildingDetailState::Ready);
    SetCollisionEnabled(State == EProjectBuildingDetailState::Ready ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
    return true;
}

void UProjectWorldBuildingFallback::EndPlay(const EEndPlayReason::Type Reason)
{
    if (auto* Cells = GetWorld()->GetSubsystem<UProjectWorldCellSubsystem>()) Cells->SetDetailHost(*this, false);
    Super::EndPlay(Reason);
}
