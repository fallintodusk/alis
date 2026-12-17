#include "ProjectWorldBuildingSiteProjection.h"
#include "ProjectWorldBuildingFallback.h"
#include "ProjectWorldBuildingRealization.h"
#include "ProjectWorldCanonicalBundle.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshAttributes.h"
#include "Utilities/ProjectSha256.h"

namespace ProjectWorldBuildingSiteProjection
{
    const TCHAR* FarMeshPath = TEXT("/Engine/BasicShapes/Cube.Cube");

    static FProjectBuildingDetailSpec DescribeDetail(const ProjectWorldBuildingSelection::FSelected& S)
    {
        const auto& P = S.Fit;
        const FString Geometry = ProjectBuildingAssembly::GeometryIdentity(S.FeatureId, P.Plan, S.Kit, P.Transform);
        FString Revision;
        FProjectSha256::HashNormalizedText(S.KitHash + TEXT("|") + P.TerrainArtifact + TEXT("|") + Geometry, Revision);
        return ProjectBuildingAssembly::DescribeDetail(P.Input, P.Approach, Revision);
    }

    bool MatchPrism(const TArray<FVector>& Original, const TArray<FVector>& Emitted, double ToleranceCm, FBox& Bounds)
    {
        Bounds.Init();
        if (Original.Num() != 8 || ToleranceCm <= 0) return false;
        for (const FVector& Point : Original)
        {
            if (Point.ContainsNaN()) return false;
            Bounds += Point;
        }
        if (Bounds.GetSize().GetMin() <= 2 * ToleranceCm) return false;
        const auto CoversCorners = [&](const TArray<FVector>& Points)
        {
            uint8 Mask = 0;
            for (const FVector& Point : Points)
            {
                if (Point.ContainsNaN()) return false;
                const FVector Offset = Point - Bounds.GetCenter();
                if ((Offset.GetAbs() - Bounds.GetExtent()).GetAbsMax() > ToleranceCm) return false;
                const int32 Index = (Offset.X > 0) | ((Offset.Y > 0) << 1) | ((Offset.Z > 0) << 2);
                Mask |= 1u << Index;
            }
            return Mask == 0xff;
        };
        return CoversCorners(Original) && CoversCorners(Emitted);
    }

    bool Describe(const FProjectWorldLayerInputs& Inputs, const ProjectWorldBuildingSelection::FSet& Set,
        TMap<FString, FProjection>& Sites, FString& Error)
    {
        for (const auto& Cell : Inputs.Bundle.Cells)
        {
            if (!Set.Buildings.ContainsByPredicate([&](const auto& S){return S.CellId == Cell.CellId;})) continue;
            FProjectWorldBuildingMeshBuildResult Full;
            if (!ProjectWorldBuildingRealization::BuildCellOutput(Inputs.Bundle, Cell, Inputs.Layer, Inputs.AuthoredOverlays, Full, Error)) return false;
            const auto Positions = FStaticMeshConstAttributes(Full.MeshDescription).GetVertexPositions();
            for (const auto& S : Set.Buildings)
            {
                if (S.CellId != Cell.CellId) continue;
                const auto* Emission = Full.Emissions.FindByPredicate([&](const auto& E){return E.FeatureId == S.FeatureId;});
                if (!Emission) { Error = TEXT("Selected building has no classified far geometry: ") + S.FeatureId; return false; }
                FBox Bounds(ForceInit);
                TArray<FVector> Corners;
                for (int32 I = 0; I < Emission->TriangleCount; ++I)
                    for (auto Vertex : Full.MeshDescription.GetTriangleVertices(FTriangleID(Emission->FirstTriangle + I)))
                    {
                        const FVector Point = S.Fit.Transform.InverseTransformPosition(Full.ActorOrigin + FVector(Positions[Vertex]));
                        Corners.Add(Point);
                    }
                const double ToleranceCm = FMath::Max(1.5, 100 * Inputs.Bundle.CoordinateQuantizationMeters) + .05;
                const auto& Volume = Inputs.Bundle.Features.FindChecked(S.FeatureId).BuildingVolumes[0];
                const auto& Ring = Volume.GeometryPolygons[0].Outer;
                TArray<FVector> Original;
                for (int32 Index = 0; Index < 4; ++Index)
                    for (double Height : {Volume.MinHeightMeters, Volume.HeightMeters})
                    {
                        const FVector Point = FProjectWorldCanonicalLoader::CanonicalToUnreal(Inputs.Bundle,
                            FVector(Ring[Index], Emission->BaseMeters + Height));
                        Original.Add(S.Fit.Transform.InverseTransformPosition(Point));
                    }
                if (!MatchPrism(Original, Corners, ToleranceCm, Bounds))
                { Error = TEXT("Far prism cannot represent classified geographic corners: ") + S.FeatureId; return false; }
                Sites.Add(S.FeatureId, {DescribeDetail(S), FTransform(FQuat::Identity, Bounds.GetCenter(), Bounds.GetSize() / 100)});
            }
        }
        return true;
    }

    bool Matches(const AActor& Actor, const ProjectWorldBuildingSelection::FSelected& S,
        const FProjection& P, UMaterialInterface* Material)
    {
        TInlineComponentArray<UPrimitiveComponent*> Primitives(&Actor);
        auto* Far = Primitives.Num() == 1 ? Cast<UProjectWorldBuildingFallback>(Primitives[0]) : nullptr;
        return Far && Actor.GetActorTransform().Equals(S.Fit.Transform, 1.e-6) &&
            Far->GetAttachParent() == Actor.GetRootComponent() && Far->GetRelativeTransform().Equals(P.FarTransform, 1.e-5) &&
            Far->IsVisible() && Far->GetCollisionEnabled() == ECollisionEnabled::QueryOnly &&
            Far->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block &&
            Far->GetStaticMesh() && Far->GetStaticMesh()->GetPathName() == FarMeshPath &&
            Far->Mobility == EComponentMobility::Static && !Far->CanEverAffectNavigation() &&
            Far->CellId == FName(*S.CellId) && Far->GetMaterial(0) == Material &&
            FProjectBuildingDetailSpec::StaticStruct()->CompareScriptStruct(&Far->Site, &P.Site, 0);
    }

    bool Write(AActor& Actor, const ProjectWorldBuildingSelection::FSelected& S,
        const FProjection& P, UMaterialInterface* Material, FString& Error)
    {
        auto* Mesh = LoadObject<UStaticMesh>(nullptr, FarMeshPath);
        if (!Mesh || !Material) { Error = TEXT("World fallback mesh or material unavailable."); return false; }
        TInlineComponentArray<UPrimitiveComponent*> ExistingPrimitives(&Actor);
        auto* Far = Actor.FindComponentByClass<UProjectWorldBuildingFallback>();
        if (ExistingPrimitives.Num() != (Far ? 1 : 0))
        {
            for (int32 Part = 0; Part < 4; ++Part)
                if (ExistingPrimitives.Num() != 4 || Far || !ExistingPrimitives.ContainsByPredicate([Part](auto* C)
                    { return Cast<UInstancedStaticMeshComponent>(C) && C->GetName() == FString::Printf(TEXT("Part%d"), Part); }))
                { Error = TEXT("Existing building has unrecognized components: ") + S.FeatureId; return false; }
        }
        auto* Root = Actor.GetRootComponent();
        if (!Root)
        {
            Root = NewObject<USceneComponent>(&Actor, TEXT("AssemblyRoot"), RF_Transactional);
            Actor.SetRootComponent(Root);
            Root->SetMobility(EComponentMobility::Static);
            Actor.AddInstanceComponent(Root);
            Root->RegisterComponent();
        }
        Actor.Modify();
        Actor.SetActorTransform(S.Fit.Transform);
        if (!Far)
        {
            Far = NewObject<UProjectWorldBuildingFallback>(&Actor, TEXT("WorldMassing"), RF_Transactional);
            Actor.AddInstanceComponent(Far);
            Far->SetupAttachment(Root);
        }
        Far->Modify();
        Far->SetMobility(EComponentMobility::Static);
        Far->SetCanEverAffectNavigation(false);
        Far->SetCollisionProfileName(TEXT("BlockAll"));
        Far->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Far->SetStaticMesh(Mesh);
        Far->SetMaterial(0, Material);
        Far->SetRelativeTransform(P.FarTransform);
        Far->CellId = FName(*S.CellId);
        Far->Site = P.Site;
        if (!Far->IsRegistered()) Far->RegisterComponent();
        TInlineComponentArray<UInstancedStaticMeshComponent*> OldPreview(&Actor);
        for (auto* Part : OldPreview)
        {
            Actor.RemoveInstanceComponent(Part);
            Part->DestroyComponent();
        }
        if (!Matches(Actor, S, P, Material)) { Error = TEXT("Staged fallback differs from its admitted projection."); return false; }
        return true;
    }
}
