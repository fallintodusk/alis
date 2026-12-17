#include "Tests/ProjectWorldBuildingFixture.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProjectWorldCanonicalBundle.h"
#include "ProjectWorldTerrainSurface.h"
#include "StaticMeshAttributes.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "RenderingThread.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace ProjectWorldBuildingFixture
{
    UStaticMesh* Mesh(UObject* Outer,FMeshDescription& Description,UMaterialInterface* Material,const UStaticMesh* Reference)
    {
        auto* M=NewObject<UStaticMesh>(Outer);M->GetStaticMaterials().Add(FStaticMaterial(Material));
        if (Reference) M->SetNaniteSettings(Reference->GetNaniteSettings());
        UStaticMesh::FBuildMeshDescriptionsParams P;P.bAllowCpuAccess=true;P.bBuildSimpleCollision=false;
        if (!M->BuildFromMeshDescriptions({&Description},P)) return nullptr;
        if (!M->GetBodySetup()) M->CreateBodySetup();M->GetBodySetup()->CollisionTraceFlag=CTF_UseComplexAsSimple;
        M->GetBodySetup()->bDoubleSidedGeometry=true;M->GetBodySetup()->CreatePhysicsMeshes();return M;
    }
    UStaticMeshComponent* Put(UWorld& W,FMeshDescription& D,const FVector& Origin,UMaterialInterface* Material,const TCHAR* Name)
    {
        FActorSpawnParameters P;P.Name=FName(Name);auto* A=W.SpawnActor<AActor>(P);
        auto* C=NewObject<UStaticMeshComponent>(A);A->AddInstanceComponent(C);A->SetRootComponent(C);
        C->SetStaticMesh(Mesh(A,D,Material));C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        C->RegisterComponent();A->SetActorLocation(Origin);return C;
    }
    FMeshDescription GroundMesh(const FProjectWorldCanonicalCell& Cell,const FBox2D& Bounds,
        const FProjectWorldCanonicalBundle& Bundle,const FVector& Origin,FString& Error)
    {
        FMeshDescription D;FStaticMeshAttributes A(D);A.Register();A.GetVertexInstanceUVs().SetNumChannels(1);
        const auto G=D.CreatePolygonGroup();auto P=A.GetVertexPositions();auto N=A.GetVertexInstanceNormals();auto UV=A.GetVertexInstanceUVs();
        TArray<FProjectWorldSurfaceTriangle> Triangles;
        if (!ProjectWorldTerrainSurface::Triangles(Cell,Bounds,Triangles,Error)) return D;
        for (const auto& T : Triangles)
        {
            FVector Vertices[3];
            for (int32 Index = 0; Index < 3; ++Index)
                Vertices[Index] = FProjectWorldCanonicalLoader::CanonicalToUnreal(Bundle, T.Points[Index]) - Origin;
            FVector Cross = FVector::CrossProduct(Vertices[1] - Vertices[0], Vertices[2] - Vertices[0]);
            // An upward-facing Unreal triangle is clockwise after geographic projection.
            if (Cross.Z > 0) { Swap(Vertices[1], Vertices[2]); Cross = -Cross; }
            const FVector3f Normal(-Cross.GetSafeNormal());
            TArray<FVertexInstanceID> Instances;
            for (const FVector& Point : Vertices)
            {
                const auto V=D.CreateVertex();P[V]=FVector3f(Point);
                const auto I=D.CreateVertexInstance(V);N[I]=Normal;UV.Set(I,0,FVector2f::ZeroVector);Instances.Add(I);
            }
            D.CreatePolygon(G,Instances);
        }
        return D;
    }
    bool Capture(UWorld& W,const AActor& Building,const FVector& Target,const FString& Path,FJsonObject& Evidence)
    {
        FActorSpawnParameters P;P.ObjectFlags=RF_Transient;
        const FVector Eye=Target+Building.GetActorQuat().RotateVector(FVector(-2000,-2200,1600));
        auto* Camera=W.SpawnActor<ASceneCapture2D>(Eye,(Target-Eye).Rotation(),P);
        auto* Light=W.SpawnActor<ADirectionalLight>(FVector::ZeroVector,FRotator(-45,-30,0),P);
        if (!Camera || !Light) return false;
        ON_SCOPE_EXIT {W.DestroyActor(Camera);W.DestroyActor(Light);};
        const FVector SpawnDirection=Light->GetActorForwardVector();
        Evidence.SetStringField(TEXT("spawn_light_direction"),SpawnDirection.ToString());
        // Spawn composes the native light root's default pitch with the supplied transform.
        Light->SetActorRotation(FRotator(-45,-30,0));
        const FVector Intended=FRotator(-45,-30,0).Vector();
        Evidence.SetStringField(TEXT("actual_light_direction"),Light->GetActorForwardVector().ToString());
        if (!Light->GetActorForwardVector().Equals(Intended,1.e-8)) return false;
        Light->GetLightComponent()->SetMobility(EComponentMobility::Movable);Light->GetLightComponent()->SetIntensity(10);
        auto* C=Camera->GetCaptureComponent2D();auto* RT=NewObject<UTextureRenderTarget2D>(Camera);
        RT->RenderTargetFormat=RTF_RGBA8;RT->InitAutoFormat(960,640);RT->UpdateResourceImmediate(true);
        C->TextureTarget=RT;C->bCaptureEveryFrame=false;C->bCaptureOnMovement=false;C->CaptureSource=SCS_FinalColorLDR;
        C->PrimitiveRenderMode=ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
        TInlineComponentArray<UInstancedStaticMeshComponent*> Parts(&Building);
        for (auto* Part : Parts) C->ShowOnlyComponent(Part);
        W.UpdateWorldComponents(false,false);W.SendAllEndOfFrameUpdates();FlushRenderingCommands();
        for (int I=0;I<4;++I) {C->CaptureScene();FlushRenderingCommands();}
        TArray<FColor> Pixels;TArray64<uint8> PNG;
        if (!RT->GameThread_GetRenderTargetResource()->ReadPixels(Pixels)) return false;
        FImageUtils::PNGCompressImageArray(960,640,Pixels,PNG);
        if (!FFileHelper::SaveArrayToFile(PNG,*(FPaths::GetPath(Path)/TEXT("original-lighting.png")))) return false;
        C->ShowOnlyComponents.Empty();C->CaptureScene();FlushRenderingCommands();TArray<FColor> Empty;
        if (!RT->GameThread_GetRenderTargetResource()->ReadPixels(Empty) || Empty.Num()!=Pixels.Num()) return false;
        int Different=0;for (int I=0;I<Pixels.Num();++I) Different+=Pixels[I]!=Empty[I];
        if (Different<1000) return false;
        // Base color separates missing geometry from the isolated scene's lighting.
        C->CaptureSource=SCS_BaseColor;C->CaptureScene();FlushRenderingCommands();
        TArray<FColor> EmptyBase;if (!RT->GameThread_GetRenderTargetResource()->ReadPixels(EmptyBase)) return false;
        auto PartEvidence=MakeShared<FJsonObject>();
        for (auto* Part : Parts)
        {
            C->ShowOnlyComponents.Empty();C->ShowOnlyComponent(Part);C->CaptureScene();FlushRenderingCommands();
            TArray<FColor> PartPixels;if (!RT->GameThread_GetRenderTargetResource()->ReadPixels(PartPixels) || PartPixels.Num()!=EmptyBase.Num()) return false;
            int Visible=0;for (int I=0;I<PartPixels.Num();++I) Visible+=PartPixels[I]!=EmptyBase[I];
            PartEvidence->SetNumberField(Part->GetName(),Visible);
            if (Visible<50) return false;
        }
        Evidence.SetObjectField(TEXT("base_color_part_pixels"),PartEvidence);
        C->ShowOnlyComponents.Empty();for (auto* Part : Parts) C->ShowOnlyComponent(Part);
        C->CaptureScene();FlushRenderingCommands();TArray<FColor> BasePixels;
        if (!RT->GameThread_GetRenderTargetResource()->ReadPixels(BasePixels)) return false;
        PNG.Reset();FImageUtils::PNGCompressImageArray(960,640,BasePixels,PNG);
        if (!FFileHelper::SaveArrayToFile(PNG,*(FPaths::GetPath(Path)/TEXT("geometry.png")))) return false;
        int Bright=0,Visible=0;
        for (int I=0;I<Pixels.Num();++I)
        {Bright+=Pixels[I].R>24 || Pixels[I].G>24 || Pixels[I].B>24;Visible+=BasePixels[I]!=EmptyBase[I];}
        Evidence.SetNumberField(TEXT("lit_bright_pixels"),Bright);
        Evidence.SetNumberField(TEXT("base_color_visible_pixels"),Visible);
        Evidence.SetNumberField(TEXT("empty_control_changed_pixels"),Different);
        if (Bright<FMath::Max(1000,Visible/2)) return false;
        PNG.Reset();FImageUtils::PNGCompressImageArray(960,640,Pixels,PNG);return FFileHelper::SaveArrayToFile(PNG,*Path);
    }
}
#endif
