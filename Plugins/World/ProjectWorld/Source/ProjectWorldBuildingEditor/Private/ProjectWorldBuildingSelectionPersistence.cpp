#include "ProjectWorldBuildingSelection.h"
#include "ProjectWorldBuildingSiteProjection.h"

#include "ProjectWorldCanonicalBundle.h"
#include "ProjectWorldBuildingRealization.h"
#include "ProjectWorldGeneratedActors.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/Linker.h"
#include "UObject/SavePackage.h"


namespace ProjectWorldBuildingSelection
{
    namespace
    {
        const FName AssemblyTag(TEXT("Project.BuildingAssembly.Generated=v1"));
        const FString FeaturePrefix(TEXT("Project.BuildingAssembly.Feature="));
        bool Feature(const AActor& A,FString& Id)
        {
            if (!A.Tags.Contains(AssemblyTag)) return false;
            for (const auto& Tag : A.Tags) if (Tag.ToString().StartsWith(FeaturePrefix)) {Id=Tag.ToString().RightChop(FeaturePrefix.Len());return true;}
            return false;
        }
        bool Save(UPackage& P,FString& Error)
        {
            const FString File=FPackageName::LongPackageNameToFilename(P.GetName(),FPackageName::GetAssetPackageExtension());
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(File),true);FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
            if (!UPackage::SavePackage(&P,nullptr,*File,Args)) {Error=TEXT("Building projection package could not be saved: ")+P.GetName();return false;}
            return true;
        }
        FGuid Guid(const FProjectWorldCanonicalBundle& Bundle,const FString& Id)
        {return ProjectWorldGeneratedGeometry::StableGuid(Bundle.GridId+TEXT("|building-assembly|")+Id);}
        bool InputsMatch(const FProjectWorldLayerApplyContext& C,const FSet& Set,const FProjectWorldLayerInventory& I,FString& Error)
        {
            for (const auto& Cell : C.Inputs.Bundle.Cells)
            {
                FString Hash;if (!HashCell(C.Inputs,Set,Cell,Hash,Error)) return false;
                const auto* Expected=I.CanonicalInputs.FindByPredicate([&](const auto& V){return V.UnitId==Cell.CellId;});
                if (!Expected || Expected->Hash!=Hash) {Error=TEXT("Building selection inputs changed after dirty planning.");return false;}
            }
            return true;
        }
        bool Dirty(const FProjectWorldLayerApplyContext& C,const FString& Cell)
        {return C.FinalDirtyUnits.Contains(TEXT("*")) || C.FinalDirtyUnits.Contains(Cell);}
        UMaterialInterface* Material(const FProjectWorldLayerApplyContext& C)
        {const auto* M=C.PresentationMaterials.Find(TEXT("building"));return M ? *M : nullptr;}
        void Runtime(AActor& Actor,const FSelected& S,const FProjectWorldCanonicalBundle& Bundle)
        {
            Actor.Tags.AddUnique(ProjectWorldGeneratedGeometry::GeneratedTag);Actor.Tags.AddUnique(TEXT("ProjectWorld.BuildingMassing.v2"));
            Actor.Tags.AddUnique(FName(*(TEXT("ProjectWorld.BuildingCell=")+S.CellId)));
            Actor.Tags.AddUnique(FName(*(TEXT("ProjectWorld.Cell=")+S.CellId)));
            Actor.Tags.AddUnique(FName(*(TEXT("ProjectWorld.Grid=")+Bundle.GridId)));
            Actor.SetIsSpatiallyLoaded(true);
            Actor.bEnableAutoLODGeneration=false;Actor.SetHLODLayer(nullptr);
            Actor.GetRootComponent()->SetMobility(EComponentMobility::Static);

        }
    }
    bool Apply(const FProjectWorldLayerApplyContext& C,const FSet& Set,FProjectWorldLayerInventory& I,
        FProjectWorldRealizationResult& Result,FString& Error)
    {
        TArray<AActor*> Retire;
        for (TActorIterator<AActor> It(&C.World);It;++It)
        {
            FString Id;if (!Feature(**It,Id)) continue;
            if (!Set.Buildings.ContainsByPredicate([&](const auto& S){return S.FeatureId==Id;})) Retire.Add(*It);
        }
        if (!Set.bConfigured && Set.Buildings.IsEmpty() && Retire.IsEmpty()) return true;
        if (!InputsMatch(C,Set,I,Error) || !Material(C)) return false;
        // The ordinary massing classifier can reject a fitted shell, including inside a footprint mask.
        // Confirm the complete selected union before creating, saving or retiring detail actors.
        for (const auto& Cell : C.Inputs.Bundle.Cells)
        {
            if (!Set.Buildings.ContainsByPredicate([&](const auto& S){return S.CellId == Cell.CellId;})) continue;
            FProjectWorldBuildingMeshBuildResult Checked;
            if (!ProjectWorldBuildingRealization::BuildCellOutput(C.Inputs.Bundle,Cell,C.Inputs.Layer,C.Inputs.AuthoredOverlays,Checked,Error,&Set)) return false;
        }

        TMap<FString, ProjectWorldBuildingSiteProjection::FProjection> Projections;
        if (!ProjectWorldBuildingSiteProjection::Describe(C.Inputs, Set, Projections, Error)) return false;
        for (const auto& S : Set.Buildings)
        {
            AActor* Existing = nullptr;
            for (TActorIterator<AActor> It(&C.World); It; ++It)
            {
                FString Id;
                if (!Feature(**It, Id) || Id != S.FeatureId) continue;
                if (Existing || It->GetActorGuid() != Guid(C.Inputs.Bundle, Id) || !It->IsPackageExternal())
                { Error = TEXT("Conflicting saved building identity: ") + Id; return false; }
                Existing = *It;
            }
            // An explicit cold reconstruction can retain identical inputs while its actors are absent.
            if (!Dirty(C,S.CellId) && Existing) continue;
            const auto& Projection = Projections.FindChecked(S.FeatureId);
            if (Existing && ProjectWorldBuildingSiteProjection::Matches(*Existing, S, Projection, Material(C))) continue;
            AActor* Actor = Existing;
            if (!Actor)
            {
                FActorSpawnParameters Spawn;
                Spawn.OverrideActorGuid = Guid(C.Inputs.Bundle, S.FeatureId);
                Spawn.Name = FName(*(TEXT("ProjectWorld_Assembly_") + Spawn.OverrideActorGuid.ToString(EGuidFormats::Digits)));
                Actor = C.World.SpawnActor<AActor>(Spawn);
                if (!Actor) { Error = TEXT("Cannot allocate World fallback: ") + S.FeatureId; return false; }
                Actor->SetPackageExternal(true);
                Actor->Tags.Add(AssemblyTag);
                Actor->Tags.Add(FName(*(FeaturePrefix + S.FeatureId)));
            }
            if (!ProjectWorldBuildingSiteProjection::Write(*Actor, S, Projection, Material(C), Error)) return false;
            Runtime(*Actor,S,C.Inputs.Bundle);Actor->MarkPackageDirty();
            // The map owner rehomes external packages when assigning a new map its final name.
            const bool TemporaryMap=C.World.PersistentLevel->GetPackage()->GetName().StartsWith(TEXT("/Temp/"));
            if (!TemporaryMap && !Save(*Actor->GetExternalPackage(),Error)) return false;
            if (Existing) ++Result.UpdatedActorCount;else ++Result.CreatedActorCount;
            if (!TemporaryMap) ++Result.SelfSavedActorMutationCount;
            ++I.Metrics.FindOrAdd(TEXT("assembly_actors_written"));
            I.Metrics.FindOrAdd(TEXT("assembly_planned_instances_written"))+=S.Fit.Plan.Instances.size();
        }
        for (auto* A : Retire)
        {
            if (!A->IsPackageExternal() || !A->Tags.Contains(ProjectWorldGeneratedGeometry::GeneratedTag) ||
                !A->Tags.Contains(TEXT("ProjectWorld.BuildingMassing.v2")))
            {Error=TEXT("Deselected assembly is outside registered persistent ownership.");return false;}
            UPackage* ActorPackage=A->GetExternalPackage();const FString PackageName=ActorPackage->GetName();
            if (!C.World.EditorDestroyActor(A,true)) {Error=TEXT("Cannot retire deselected assembly actor.");return false;}
            ResetLoaders(ActorPackage);
            const FString File=FPackageName::LongPackageNameToFilename(PackageName,FPackageName::GetAssetPackageExtension());
            if (FPaths::FileExists(File) && !IFileManager::Get().Delete(*File,false,true)) {Error=TEXT("Cannot retire deselected assembly package.");return false;}
            ++Result.RemovedActorCount;++Result.SelfSavedActorMutationCount;
        }
        return true;
    }
    bool Capture(const FProjectWorldLayerApplyContext& C,const FSet& Set,FProjectWorldLayerInventory& I,
        FProjectWorldRealizationResult&,FString& Error)
    {
        TMap<FString, ProjectWorldBuildingSiteProjection::FProjection> Projections;
        if (!ProjectWorldBuildingSiteProjection::Describe(C.Inputs, Set, Projections, Error)) return false;
        TSet<FString> Seen,Packages;int64 Instances=0;
        for (TActorIterator<AActor> It(&C.World);It;++It)
        {
            FString Id;if (!Feature(**It,Id)) continue;
            const auto* S=Set.Buildings.FindByPredicate([&](const auto& V){return V.FeatureId==Id;});
            if (!S || Seen.Contains(Id)) {Error=TEXT("Assembly actor selection is extra or duplicated.");return false;}
            const auto& P=S->Fit;
            const auto& Projection = Projections.FindChecked(Id);
            const FString& Identity = Projection.Site.Revision;
            if (It->GetActorGuid()!=Guid(C.Inputs.Bundle,Id) || !It->IsPackageExternal() || !It->GetIsSpatiallyLoaded() ||
                It->bEnableAutoLODGeneration || It->GetHLODLayer() ||
                !ProjectWorldBuildingSiteProjection::Matches(**It, *S, Projection, Material(C)))
            {Error=TEXT("Saved assembly differs from admitted geometry, shared assets or spatial ownership.");return false;}
            for (const auto& Ref : Projection.Site.Modules) Packages.Add(Ref.ToSoftObjectPath().GetLongPackageName());
            if (!ProjectWorldLayerProducerRegistry::AddPackageArtifact(It->GetPackage()->GetName(),TEXT("external_actor"),Identity,I,Error)) return false;

            Seen.Add(Id);Instances+=P.Plan.Instances.size();
        }
        if (Seen.Num()!=Set.Buildings.Num()) {Error=TEXT("Admitted assembly is missing; blockout suppression cannot commit.");return false;}
        I.Metrics.Add(TEXT("assembly_actors"), Seen.Num());
        I.Metrics.Add(TEXT("assembly_instances"), 0);
        if (!Seen.IsEmpty()) I.Metrics.Add(TEXT("assembly_planned_instances"), Instances);
        I.Metrics.Add(TEXT("shared_kit_packages"),Packages.Num());I.Metrics.Add(TEXT("shared_kit_meshes"),Packages.Num());
        return (!Set.bConfigured && Set.Buildings.IsEmpty()) || InputsMatch(C,Set,I,Error);
    }
}
