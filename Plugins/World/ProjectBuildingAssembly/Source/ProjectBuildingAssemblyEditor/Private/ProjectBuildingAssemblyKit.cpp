#include "ProjectBuildingAssemblyRealization.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "ProjectMeshResources.h"
#include "PhysicsEngine/BodySetup.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Interfaces/IPluginManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace ProjectBuildingAssembly
{
    // The scaled kit accepts a continuous panel or a panel with one central rectangular opening.
    static bool PanelProfile(const UStaticMesh& Mesh, bool& bOpen)
    {
        const auto Bounds = Mesh.GetBoundingBox();
        const UBodySetup* Body = Mesh.GetBodySetup();
        if (!Bounds.Min.Equals(FVector(-50), .01) || !Bounds.Max.Equals(FVector(50), .01) || !Body) return false;
        const auto& Boxes = Body->AggGeom.BoxElems;
        if (Boxes.IsEmpty() || Boxes.Num() != Body->AggGeom.GetElementCount()) return false;
        TArray<FBox2D> Sections;
        TArray<double> X{-50, 50}, Z{-50, 50};
        for (const auto& Box : Boxes)
        {
            if (!Box.Rotation.IsNearlyZero() || !FMath::IsNearlyZero(Box.Center.Y, .001) || !FMath::IsNearlyEqual(Box.Y, 100., .001)) return false;
            const FVector2D Center(Box.Center.X, Box.Center.Z), Extent(Box.X / 2., Box.Z / 2.);
            const FBox2D Section(Center - Extent, Center + Extent);
            Sections.Add(Section);
            X.AddUnique(Section.Min.X); X.AddUnique(Section.Max.X);
            Z.AddUnique(Section.Min.Y); Z.AddUnique(Section.Max.Y);
        }
        X.Sort(); Z.Sort();
        FBox2D Opening(ForceInit);
        double OpenArea = 0;
        for (int32 I = 1; I < X.Num(); ++I)
            for (int32 J = 1; J < Z.Num(); ++J)
            {
                const FVector2D Low(X[I-1], Z[J-1]), High(X[I], Z[J]);
                if (Sections.ContainsByPredicate([&](const FBox2D& B){ return B.IsInside((Low + High) * .5); })) continue;
                Opening += Low; Opening += High;
                OpenArea += (High.X - Low.X) * (High.Y - Low.Y);
            }
        bOpen = Opening.bIsValid;
        return !bOpen || (Opening.IsInside(FVector2D::ZeroVector) && Opening.Min.X > -50 && Opening.Min.Y > -50 &&
            Opening.Max.X < 50 && Opening.Max.Y < 50 && FMath::IsNearlyEqual(OpenArea, Opening.GetArea(), .0001));
    }

    bool ReadKit(const FString& Path,FKit& Out,FString& Error)
    {
        const auto String=[](const FJsonObject& O,const TCHAR* Key,FString& Value)
        {const auto V=O.TryGetField(Key);return V && V->Type==EJson::String && V->TryGetString(Value);};
        const auto Number=[](const FJsonObject& O,const TCHAR* Key,double& Value)
        {const auto V=O.TryGetField(Key);return V && V->Type==EJson::Number && V->TryGetNumber(Value) && FMath::IsFinite(Value);};
        FString Text;TSharedPtr<FJsonObject> D;
        if (!FFileHelper::LoadFileToString(Text,*Path) || Text.Len()>65536 ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),D) || !D || D->Values.Num()!=5)
        {Error=TEXT("Modular kit must be a bounded readable document.");return false;}
        FString Schema,Id;const TSharedPtr<FJsonObject>* Modules=nullptr;const TSharedPtr<FJsonObject>* P=nullptr;const TSharedPtr<FJsonObject>* V=nullptr;
        const auto Plugin=IPluginManager::Get().FindPlugin(TEXT("ProjectBuildingAssembly"));
        if (!String(*D,TEXT("$schema"),Schema) || !FPaths::IsRelative(Schema) || !Plugin ||
            !FPaths::IsSamePath(FPaths::ConvertRelativePathToFull(FPaths::GetPath(Path)/Schema),
                FPaths::ConvertRelativePathToFull(Plugin->GetBaseDir()/TEXT("Data/Schemas/modular-kit.schema.json"))) ||
            !String(*D,TEXT("kit_id"),Id) || Id.IsEmpty() ||
            !D->TryGetObjectField(TEXT("modules"),Modules) || (*Modules)->Values.Num()!=4 ||
            !D->TryGetObjectField(TEXT("provenance"),P) || (*P)->Values.Num()!=2 ||
            !String(**P,TEXT("kind"),Id) || Id!=TEXT("original_procedural_test_geometry") ||
            !String(**P,TEXT("owner"),Id) || Id!=TEXT("project") ||
            !D->TryGetObjectField(TEXT("parameters"),V) || (*V)->Values.Num()!=8)
        {Error=TEXT("Modular kit identity or original-test provenance is unsupported.");return false;}
        FKit K;double Every=0,Capacity=0;
        if (!Number(**V,TEXT("panel_width_m"),K.PanelWidth) ||
            !Number(**V,TEXT("floor_height_m"),K.FloorHeight) ||
            !Number(**V,TEXT("wall_thickness_m"),K.WallThickness) ||
            !Number(**V,TEXT("slab_thickness_m"),K.SlabThickness) ||
            !Number(**V,TEXT("foundation_embed_m"),K.FoundationEmbed) ||
            !Number(**V,TEXT("maximum_support_span_m"),K.MaximumSupportSpan) ||
            !Number(**V,TEXT("window_every"),Every) || !FMath::IsFinite(Every) || Every<1 || Every>100 || Every!=FMath::FloorToDouble(Every) ||
            !Number(**V,TEXT("maximum_instances"),Capacity) || !FMath::IsFinite(Capacity) || Capacity<4 || Capacity>65536 || Capacity!=FMath::FloorToDouble(Capacity))
        {Error=TEXT("Modular kit parameters are incomplete or invalid.");return false;}
        K.WindowEvery=static_cast<int>(Every);K.MaximumInstances=static_cast<int>(Capacity);
        FInput Probe;Probe.FeatureId="kit-admission";Probe.Width=10;Probe.Depth=10;Probe.Height=6;Probe.Kit=K;
        FPlan Plan;std::string Why;
        if (!Build(Probe,Plan,Why)) {Error=UTF8_TO_TCHAR(Why.c_str());return false;}
        const TCHAR* Roles[] = {TEXT("wall"), TEXT("window"), TEXT("floor"), TEXT("roof")};
        struct FPanel { FString Id; FModuleReference Reference; bool bOpen; };
        TMap<FString, FPanel> Resolved;
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Roles); ++Index)
        {
            FString ResourceId;
            if (!String(**Modules, Roles[Index], ResourceId)) { Error = TEXT("Missing mesh role in kit."); return false; }
            if (!Resolved.Contains(ResourceId))
            {
                UStaticMesh* Mesh = nullptr;
                FString Revision;
                if (!ProjectMeshResources::Resolve(ResourceId, Mesh, Revision, Error)) return false;
                bool bOpen = false;
                if (!PanelProfile(*Mesh, bOpen))
                { Error = TEXT("Unsupported physical profile for the scaled panel kit: ") + ResourceId; return false; }
                Resolved.Add(ResourceId, {ResourceId, {TCHAR_TO_UTF8(*Mesh->GetPathName()), TCHAR_TO_UTF8(*Revision)}, bOpen});
            }
            const auto& Panel = Resolved[ResourceId];
            if (!Panel.Id.Equals(ResourceId, ESearchCase::CaseSensitive) || Panel.bOpen != (Index == static_cast<int32>(EPart::Window)))
            { Error = FString::Printf(TEXT("Mesh %s is incompatible with the %s role."), *ResourceId, Roles[Index]); return false; }
            K.Modules[Index] = Panel.Reference;
        }
        Out=MoveTemp(K);return true;
    }
}
