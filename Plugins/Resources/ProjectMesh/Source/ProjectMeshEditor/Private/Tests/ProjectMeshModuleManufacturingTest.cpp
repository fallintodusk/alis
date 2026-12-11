#if WITH_DEV_AUTOMATION_TESTS
#include "ProjectMeshResources.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshResources.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectMeshModuleManufacturingTest, "Project.Mesh.Generation.ModuleManufacturing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectMeshModuleManufacturingTest::RunTest(const FString&)
{
    for (const TCHAR* Alias : {TEXT("sm_unitblock"), TEXT("SM_unitblock")})
    {
        UStaticMesh* Mesh = nullptr;
        FString Revision, Error;
        TestFalse(TEXT("Resource lookup enforces the published spelling"), ProjectMeshResources::Resolve(Alias, Mesh, Revision, Error));
    }
    for (const bool bFrame : {false, true})
    {
        const FString Id = bFrame ? TEXT("SM_OpenFrame") : TEXT("SM_UnitBlock");
        UStaticMesh* Mesh = nullptr;
        FString Revision, Error;
        if (!ProjectMeshResources::Resolve(Id, Mesh, Revision, Error)) { AddError(Error); return false; }
        TestEqual(TEXT("Stable path"), Mesh->GetPathName(), TEXT("/ProjectMesh/Modules/") + Id + TEXT(".") + Id);
        const FBox Bounds = Mesh->GetBoundingBox();
        TestTrue(TEXT("Centered one-metre envelope"), Bounds.Min.Equals(FVector(-50)) && Bounds.Max.Equals(FVector(50)));
        const auto* Socket = Mesh->FindSocket(TEXT("Base"));
        TestTrue(TEXT("Authored base socket"), Socket && Socket->RelativeLocation.Equals(FVector(0, 0, -50)));
        TestEqual(TEXT("Material slot"), Mesh->GetMaterialIndex(TEXT("Module")), 0);
        const auto* Body = Mesh->GetBodySetup();
        if (!TestNotNull(TEXT("Saved collision"), Body)) return false;
        TestTrue(TEXT("Single-sided complex queries and simple player collision"), !Body->bDoubleSidedGeometry &&
            Body->CollisionTraceFlag == CTF_UseSimpleAndComplex);
        TestEqual(TEXT("Number of physical boxes"), Body->AggGeom.BoxElems.Num(), bFrame ? 4 : 1);
        bool bSolidAtCenter = false;
        for (const FKBoxElem& Shape : Body->AggGeom.BoxElems)
        {
            const FVector Extent(Shape.X / 2, Shape.Y / 2, Shape.Z / 2);
            bSolidAtCenter |= FBox(Shape.Center - Extent, Shape.Center + Extent).IsInside(FVector::ZeroVector);
        }
        TestTrue(TEXT("Opening follows simple collision"), bSolidAtCenter == !bFrame);
        const auto* Data = Mesh->GetRenderData();
        if (!TestTrue(TEXT("Saved render geometry"), Data && Data->LODResources.Num() == 1)) return false;
        const auto& LOD = Data->LODResources[0];
        const auto& Vertices = LOD.VertexBuffers;
        const auto Indices = LOD.IndexBuffer.GetArrayView();
        TestEqual(TEXT("Triangles per six-sided box"), Indices.Num(), bFrame ? 144 : 36);
        if (!TestTrue(TEXT("Texture coordinates present"), Vertices.StaticMeshVertexBuffer.GetNumTexCoords() >= 1)) return false;
        double Volume = 0;
        for (int32 I = 0; I + 2 < Indices.Num(); I += 3)
        {
            FVector P[3];
            FVector2D UV[3];
            for (int32 J = 0; J < 3; ++J)
            {
                P[J] = FVector(Vertices.PositionVertexBuffer.VertexPosition(Indices[I + J]));
                UV[J] = FVector2D(Vertices.StaticMeshVertexBuffer.GetVertexUV(Indices[I + J], 0));
            }
            const FVector N = FVector::CrossProduct(P[2] - P[0], P[1] - P[0]).GetSafeNormal();
            Volume += FVector::DotProduct(P[0], FVector::CrossProduct(P[2], P[1])) / 6;
            TestTrue(TEXT("Mapped triangle has UV area"), FMath::Abs(FVector2D::CrossProduct(UV[1] - UV[0], UV[2] - UV[0])) > .0001);
            for (int32 J = 0; J < 3; ++J)
            {
                const auto Z = Vertices.StaticMeshVertexBuffer.VertexTangentZ(Indices[I + J]);
                TestTrue(TEXT("Normals follow outward Unreal winding"), FVector::DotProduct(N, FVector(Z.X, Z.Y, Z.Z)) > .99);
            }
        }
        TestTrue(TEXT("Oriented solid volume preserves the opening"), FMath::IsNearlyEqual(Volume, bFrame ? 422400. : 1000000., .1));
    }
    return !HasAnyErrors();
}
#endif
