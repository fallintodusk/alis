#include "Tests/ProjectWorldBuildingNeighborhood.h"
#include "Tests/ProjectWorldBuildingFixture.h"
#include "ProjectWorldBuildingRealization.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "StaticMeshAttributes.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
    bool HitsRoof(UWorld& World, const FVector& Roof, const AActor* Expected, FAutomationTestBase& Test)
    {
        FHitResult Hit;
        const FVector Delta(0,0,20);
        if (World.LineTraceSingleByChannel(Hit, Roof + Delta, Roof - Delta, ECC_Pawn) &&
            Hit.GetActor() == Expected && FMath::Abs(Hit.ImpactPoint.Z - Roof.Z) <= 1.) return true;
        FHitResult Column;
        World.LineTraceSingleByChannel(Column, Roof+FVector(0,0,1000), Roof-FVector(0,0,5000), ECC_Pawn);
        Test.AddError(FString::Printf(TEXT("Roof probe at %s expected %s at transform %s; short hit %s %s, column hit %s %s."),
            *Roof.ToString(), *GetNameSafe(Expected), *Expected->GetActorTransform().ToHumanReadableString(),
            *GetNameSafe(Hit.GetActor()), *Hit.ImpactPoint.ToString(), *GetNameSafe(Column.GetActor()), *Column.ImpactPoint.ToString()));
        return false;
    }

    bool SwapMesh(UStaticMeshComponent& Component, UStaticMesh* Replacement)
    {
        if (!Replacement) return false;
        Component.UnregisterComponent();
        Component.SetStaticMesh(Replacement);
        Component.RegisterComponent();
        return Component.IsRegistered() && Component.GetStaticMesh() == Replacement;
    }
}

bool FProjectBuildingNeighborhood::LocateProbes(const FProjectWorldBuildingMeshBuildResult& Full)
{
    OriginalDigest = Full.SemanticDigest;
    const auto& Mesh = Full.MeshDescription;
    const auto Positions = FStaticMeshConstAttributes(Mesh).GetVertexPositions();
    double Nearest = TNumericLimits<double>::Max();
    bool bTarget = false;
    for (const auto& Entry : Full.Emissions)
    {
        FVector Roof(0,0,-TNumericLimits<double>::Max());
        for (int32 Index = Entry.FirstTriangle; Index < Entry.FirstTriangle + Entry.TriangleCount; ++Index)
        {
            const auto Vertices = Mesh.GetTriangleVertices(FTriangleID(Index));
            const FVector A(Positions[Vertices[0]]), B(Positions[Vertices[1]]), C(Positions[Vertices[2]]);
            if (FMath::Abs(A.Z-B.Z) > .01 || FMath::Abs(A.Z-C.Z) > .01) continue;
            const FVector Center = Full.ActorOrigin + (A+B+C)/3.;
            if (Center.Z > Roof.Z) Roof = Center;
        }
        if (Roof.Z == -TNumericLimits<double>::Max()) return false;
        if (Entry.FeatureId == Fit.FeatureId) {TargetRoof=Roof;bTarget=true;continue;}
        const double Distance = FVector::DistSquared2D(Fit.Transform.GetLocation(), Roof);
        if (Distance < Nearest) {Nearest=Distance;NeighborRoof=Roof;}
    }
    return bTarget && Nearest < TNumericLimits<double>::Max();
}

AStaticMeshActor* FProjectBuildingNeighborhood::FindMassing(UWorld& World) const
{
    for (TActorIterator<AStaticMeshActor> It(&World); It; ++It)
    {
        FString Cell, Digest;
        if (ProjectWorldBuildingRealization::ReadActorIdentity(*It, Cell, Digest) && Cell == CellId && Digest == OriginalDigest) return *It;
    }
    return nullptr;
}

bool FProjectBuildingNeighborhood::Enter(UWorld& World, FAutomationTestBase& Test)
{
    auto* Massing = FindMassing(World);
    if (!Test.TestTrue(TEXT("The cell is resident in a disposable play world"), World.WorldType == EWorldType::PIE && Massing)) return false;
    if (Visits == 0)
    {
        // Canonical triangles identify the building. Record the physical roof of the accepted Nanite fallback.
        for (auto* Roof : {&TargetRoof, &NeighborRoof})
        {
            FHitResult Hit;
            const FVector Search(0,0,100);
            if (!Test.TestTrue(TEXT("The saved cell physically blocks above the identified building"),
                World.LineTraceSingleByChannel(Hit, *Roof + Search, *Roof - Search, ECC_Pawn) &&
                Hit.GetActor() == Massing && Hit.ImpactNormal.Z > .9)) return false;
            Test.AddInfo(FString::Printf(TEXT("Saved massing roof at %s, collision offset %.3f cm"), *Roof->ToString(), Hit.ImpactPoint.Z-Roof->Z));
            Roof->Z = Hit.ImpactPoint.Z;
        }
    }
    if (!Test.TestTrue(TEXT("Selected and neighboring roofs have their saved cell collision before exchange"),
        HitsRoof(World, TargetRoof, Massing, Test) && HitsRoof(World, NeighborRoof, Massing, Test))) return false;
    auto* C = Massing->GetStaticMeshComponent();
    if (!Test.TestTrue(TEXT("Selected remainder uses the resident cell's frame"),
        C->GetComponentTransform().Equals(FTransform(Fit.RemainingMassing.ActorOrigin), .01))) return false;
    AActor* Building = nullptr;
    bool Reused;
    FString Error;
    auto* Material = C->GetMaterial(0);
    if (!ProjectBuildingAssembly::Apply(World, Fit.FeatureId, Fit.Plan, Fit.Input.Kit, Fit.Transform, Material, Building, Reused, Error))
    {Test.AddError(Error);return false;}
    Detail = Building;
    Building->Tags.Add(TEXT("EntranceTest.Assembly"));
    OriginalMesh.Reset(C->GetStaticMesh());
    if (!Test.TestTrue(TEXT("Only the selected massing is exchanged for the plan"),
        SwapMesh(*C, ProjectWorldBuildingFixture::Mesh(Massing, Fit.RemainingMassing.MeshDescription, Material, OriginalMesh.Get())) &&
        HitsRoof(World, NeighborRoof, Massing, Test) && HitsRoof(World, Fit.Transform.TransformPosition(
            FVector(Fit.Input.Width/2, Fit.Input.Depth/2, Fit.Input.Height)*100), Building, Test))) return false;
    ++Visits;
    Test.AddInfo(FString::Printf(TEXT("Neighborhood arrival %d, cell %s, retained neighbor roof %s"), Visits, *CellId, *NeighborRoof.ToString()));
    return true;
}

bool FProjectBuildingNeighborhood::Leave(UWorld& World, FAutomationTestBase& Test)
{
    auto* Massing = FindMassing(World);
    if (!Test.TestTrue(TEXT("Departure restores both original physical roofs in the PIE cell"),
        World.WorldType == EWorldType::PIE && Massing && Detail.IsValid() && SwapMesh(*Massing->GetStaticMeshComponent(), OriginalMesh.Get()) &&
        World.DestroyActor(Detail.Get()) && HitsRoof(World, TargetRoof, Massing, Test) && HitsRoof(World, NeighborRoof, Massing, Test))) return false;
    OriginalMesh.Reset();
    Detail.Reset();
    return true;
}
#endif
