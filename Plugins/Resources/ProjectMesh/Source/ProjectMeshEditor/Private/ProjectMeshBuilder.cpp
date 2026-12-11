#include "ProjectMeshManufacturing.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Generators/MinimalBoxMeshGenerator.h"
#include "Materials/Material.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"

namespace ProjectMeshManufacturing
{
    bool Build(UStaticMesh& Mesh, const FRecipe& Recipe)
    {
        FMeshDescription Description;
        FStaticMeshAttributes Attributes(Description);
        Attributes.Register();
        auto UVs = Attributes.GetVertexInstanceUVs();
        UVs.SetNumChannels(1);
        const FPolygonGroupID Group = Description.CreatePolygonGroup();
        const FName Slot(*Recipe.Slot);
        Attributes.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
        for (const FBoxPart& Part : Recipe.Boxes)
        {
            UE::Geometry::FMinimalBoxMeshGenerator Box;
            Box.Box = UE::Geometry::FOrientedBox3d(Part.Center, Part.Size * .5);
            Box.Generate();
            TArray<FVertexID> Vertices;
            for (const FVector& Position : Box.Vertices)
            {
                const auto Vertex = Description.CreateVertex();
                Attributes.GetVertexPositions()[Vertex] = FVector3f(Position);
                Vertices.Add(Vertex);
            }
            for (int32 T = 0; T < Box.Triangles.Num(); ++T)
            {
                TArray<FVertexInstanceID> Corners;
                for (int32 J = 0; J < 3; ++J)
                {
                    const auto Corner = Description.CreateVertexInstance(Vertices[Box.Triangles[T][J]]);
                    UVs.Set(Corner, 0, Box.UVs[Box.TriangleUVs[T][J]]);
                    Attributes.GetVertexInstanceNormals()[Corner] = Box.Normals[Box.TriangleNormals[T][J]];
                    Corners.Add(Corner);
                }
                Description.CreateTriangle(Group, Corners);
            }
        }
        for (const auto Edge : Description.Edges().GetElementIDs()) Attributes.GetEdgeHardnesses()[Edge] = true;
        Mesh.SetStaticMaterials({FStaticMaterial(UMaterial::GetDefaultMaterial(MD_Surface), Slot, Slot)});
        Mesh.SetNumSourceModels(1);
        auto& Settings = Mesh.GetSourceModel(0).BuildSettings;
        Settings.bRecomputeNormals = false;
        Settings.bRecomputeTangents = true;
        UStaticMesh::FBuildMeshDescriptionsParams Params;
        Params.bAllowCpuAccess = true;
        Params.bUseHashAsGuid = true;
        if (!Mesh.BuildFromMeshDescriptions({&Description}, Params)) return false;
        Mesh.CreateBodySetup();
        UBodySetup* Body = Mesh.GetBodySetup();
        Body->AggGeom.EmptyElements();
        Body->CollisionTraceFlag = CTF_UseSimpleAndComplex;
        Body->bDoubleSidedGeometry = false;
        for (const FBoxPart& Part : Recipe.Boxes)
        {
            FKBoxElem& Shape = Body->AggGeom.BoxElems.AddDefaulted_GetRef();
            Shape.Center = Part.Center;
            Shape.X = Part.Size.X;
            Shape.Y = Part.Size.Y;
            Shape.Z = Part.Size.Z;
        }
        Body->InvalidatePhysicsData();
        Body->CreatePhysicsMeshes();
        Mesh.bHasNavigationData = false;
        while (!Mesh.Sockets.IsEmpty()) Mesh.RemoveSocket(Mesh.Sockets.Last());
        UStaticMeshSocket* Socket = NewObject<UStaticMeshSocket>(&Mesh);
        Socket->SocketName = FName(*Recipe.Socket);
        Socket->RelativeLocation = Recipe.SocketPosition;
        Mesh.AddSocket(Socket);
        return true;
    }
}
