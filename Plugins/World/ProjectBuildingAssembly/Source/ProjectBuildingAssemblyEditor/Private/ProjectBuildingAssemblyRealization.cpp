#include "ProjectBuildingAssemblyRealization.h"
#include "Interfaces/ProjectBuildingDetailHost.h"
#include "ProjectBuildingInstanceTransform.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/SecureHash.h"

namespace ProjectBuildingAssembly
{
    namespace
    {
        const TCHAR* FeaturePrefix=TEXT("Project.BuildingAssembly.Feature=");
        const FName GeneratedOwner(TEXT("Project.BuildingAssembly.Generated=v1"));
        FString Digest(const FString& Text)
        {
            FTCHARToUTF8 Bytes(*Text);uint8 Hash[20];FSHA1::HashBuffer(Bytes.Get(),Bytes.Length(),Hash);
            return FString::FromHexBlob(Hash,20).ToLower();
        }

    }
    FProjectBuildingDetailSpec DescribeDetail(const FInput& Input, const FVector4d& Approach, const FString& Revision)
    {
        FProjectBuildingDetailSpec D;
        D.FeatureId = UTF8_TO_TCHAR(Input.FeatureId.c_str());
        D.Revision = Revision;
        D.Dimensions = FVector(Input.Width, Input.Depth, Input.Height);
        D.SupportSpan = Input.SupportSpan;
        D.PanelWidth = Input.Kit.PanelWidth;
        D.FloorHeight = Input.Kit.FloorHeight;
        D.WallThickness = Input.Kit.WallThickness;
        D.SlabThickness = Input.Kit.SlabThickness;
        D.FoundationEmbed = Input.Kit.FoundationEmbed;
        D.MaximumSupportSpan = Input.Kit.MaximumSupportSpan;
        D.WindowEvery = Input.Kit.WindowEvery;
        D.MaximumInstances = Input.Kit.MaximumInstances;
        D.EntranceBay = Input.Kit.EntranceBay;
        D.ThresholdGround = Approach.X;
        D.ApproachLow = Approach.Y;
        D.ApproachHigh = Approach.Z;
        D.ApproachGrade = Approach.W;
        for (const auto& Ref : Input.Kit.Modules)
            D.Modules.Emplace(FSoftObjectPath(UTF8_TO_TCHAR(Ref.ObjectPath.c_str())));
        return D;
    }

    FString GeometryIdentity(const FString& FeatureId,const FPlan& Plan,const FKit& Kit,const FTransform& Transform)
    {
        const auto T=Transform.GetTranslation();const auto Q=Transform.GetRotation();const auto S=Transform.GetScale3D();
        FString Text=TEXT("project_modular_building_v2|")+FeatureId+
            FString::Printf(TEXT("|%.17g,%.17g,%.17g|%.17g,%.17g,%.17g,%.17g|%.17g,%.17g,%.17g"),T.X,T.Y,T.Z,Q.X,Q.Y,Q.Z,Q.W,S.X,S.Y,S.Z);
        for (const auto& I : Plan.Instances) Text+=FString::Printf(TEXT("|%d:%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g"),
            static_cast<int>(I.Part),I.X,I.Y,I.Z,I.Width,I.Depth,I.Height,I.Yaw);
        for (const auto& Ref : Kit.Modules)
            Text += FString::Printf(TEXT("|%s@%s"), UTF8_TO_TCHAR(Ref.ObjectPath.c_str()), UTF8_TO_TCHAR(Ref.Revision.c_str()));
        return Digest(Text);
    }
    bool Matches(const AActor& Actor,const FString& Identity,const FPlan& Plan,const FKit& Kit,
        const FTransform& Transform,UMaterialInterface* Material)
    {
        if (!Actor.Tags.Contains(GeneratedOwner) || !Actor.GetRootComponent() ||
            !Actor.Tags.Contains(FName(*(TEXT("Project.BuildingAssembly.Geometry=")+Identity))) ||
            !Actor.GetActorTransform().Equals(Transform,1.e-8)) return false;
        TInlineComponentArray<UInstancedStaticMeshComponent*> Components(&Actor);
        if (Components.Num()!=4) return false;
        for (int Part=0;Part<4;++Part)
        {
            auto* C=Components.FindByPredicate([&](const auto* V){return V->GetFName()==FName(*FString::Printf(TEXT("Part%d"),Part));});
            if (!C || (*C)->GetAttachParent()!=Actor.GetRootComponent() || !(*C)->GetRelativeTransform().Equals(FTransform::Identity,1.e-8) ||
                (!(*C)->GetStaticMesh() || !(*C)->GetStaticMesh()->GetPathName().Equals(UTF8_TO_TCHAR(Kit.Modules[Part].ObjectPath.c_str()), ESearchCase::CaseSensitive)) ||
                !(*C)->GetComponentTransform().Equals(Transform,1.e-6) ||
                (*C)->GetCollisionResponseToChannel(ECC_Visibility)!=ECR_Block ||
                (*C)->GetMaterial(0)!=Material || (*C)->GetCollisionEnabled()!=ECollisionEnabled::QueryAndPhysics) return false;
            int Index=0;
            for (const auto& I : Plan.Instances) if (static_cast<int>(I.Part)==Part)
            {FTransform Found;if (!(*C)->GetInstanceTransform(Index++,Found,false) || !Found.Equals(InstanceTransform(I),1.e-6)) return false;}
            if ((*C)->GetInstanceCount()!=Index) return false;
        }
        return true;
    }
    bool Apply(UWorld& World,const FString& FeatureId,const FPlan& Plan,const FKit& Kit,
        const FTransform& Transform,UMaterialInterface* Material,AActor*& OutActor,bool& Reused,FString& Error)
    {
        OutActor=nullptr;Reused=false;
        if (Plan.Instances.empty() || Plan.Instances.size()>65536 || Transform.ContainsNaN() || !Material)
        {Error=TEXT("Assembly requires a finite nonempty prepared plan and material.");return false;}
        TArray<UStaticMesh*> Modules;
        for (const auto& Ref : Kit.Modules)
        {
            auto* Mesh = Ref.ObjectPath.empty() ? nullptr : LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Ref.ObjectPath.c_str()));
            if (!Mesh || Ref.Revision.empty()) { Error = TEXT("An admitted mesh resource is unavailable."); return false; }
            Modules.Add(Mesh);
        }

        for (const auto& I : Plan.Instances)
            if (static_cast<int>(I.Part)<0 || static_cast<int>(I.Part)>3 ||
                !FMath::IsFinite(I.X) || !FMath::IsFinite(I.Y) || !FMath::IsFinite(I.Z) ||
                !FMath::IsFinite(I.Width) || !FMath::IsFinite(I.Depth) || !FMath::IsFinite(I.Height) ||
                I.Width<=0 || I.Depth<=0 || I.Height<=0 || (I.Yaw!=0 && I.Yaw!=90))
            {Error=TEXT("Assembly plan contains an invalid instance.");return false;}
        const FName FeatureTag(*(FString(FeaturePrefix)+FeatureId));AActor* Previous=nullptr;
        for (TActorIterator<AActor> It(&World);It;++It) if (It->Tags.Contains(FeatureTag))
        {if (Previous) {Error=TEXT("Duplicate assembly ownership.");return false;}Previous=*It;}
        if (Previous && (Previous->IsPackageExternal() || !Previous->Tags.Contains(GeneratedOwner)))
        {Error=TEXT("Feature-associated actor is not owned generated assembly.");return false;}
        const FString Identity=GeometryIdentity(FeatureId,Plan,Kit,Transform);
        if (Previous && Matches(*Previous,Identity,Plan,Kit,Transform,Material)) {OutActor=Previous;Reused=true;return true;}
        FActorSpawnParameters Spawn;Spawn.ObjectFlags=RF_Transactional;

        auto* Actor=World.SpawnActor<AActor>(Spawn);
        if (!Actor) {Error=TEXT("Cannot stage modular actor.");return false;}

        auto* Root=NewObject<USceneComponent>(Actor,TEXT("AssemblyRoot"),RF_Transactional);Actor->SetRootComponent(Root);
        Actor->AddInstanceComponent(Root);Root->RegisterComponent();Actor->SetActorTransform(Transform);
        for (int Part=0;Part<4;++Part)
        {
            auto* Mesh=Modules[Part];
            auto* C=NewObject<UInstancedStaticMeshComponent>(Actor,*FString::Printf(TEXT("Part%d"),Part),RF_Transactional);
            Actor->AddInstanceComponent(C);C->SetupAttachment(Root);C->SetStaticMesh(Mesh);C->SetMaterial(0,Material);
            C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            C->SetCollisionResponseToAllChannels(ECR_Block);
            for (const auto& I : Plan.Instances) if (static_cast<int>(I.Part)==Part) C->AddInstance(InstanceTransform(I));
            C->RegisterComponent();
        }
        Actor->Tags={GeneratedOwner,FeatureTag,FName(*(TEXT("Project.BuildingAssembly.Geometry=")+Identity))};
        if (!Matches(*Actor,Identity,Plan,Kit,Transform,Material)) {World.DestroyActor(Actor);Error=TEXT("Staged assembly does not realize its plan.");return false;}

        if (Previous && !World.DestroyActor(Previous)) {World.DestroyActor(Actor);Error=TEXT("Cannot replace previous assembly.");return false;}
        OutActor=Actor;return true;
    }
}
