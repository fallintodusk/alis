#include "ProjectWorldBuildingSelection.h"
#include "ProjectWorldBuildingRealization.h"
#include "ProjectWorldAuthoredOverlay.h"
#include "ProjectWorldCanonicalBundle.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "FileHelpers.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionHandle.h"
#include "WorldPartition/WorldPartitionHelpers.h"
#include "WorldPartition/WorldPartitionActorDescInstance.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectWorldPrepareKazanProfile, "Project.World.BuildingAssembly.PrepareKazanProfile",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FProjectWorldPrepareKazanProfile::GetTests(TArray<FString>& Names, TArray<FString>& Parameters) const
{
    if (!FPlatformMisc::GetEnvironmentVariable(TEXT("PROJECT_KAZAN_PROFILE_DIR")).IsEmpty())
    { Names.Add(TEXT("")); Parameters.Add(TEXT("")); }
}

bool FProjectWorldPrepareKazanProfile::RunTest(const FString&)
{
    auto* World = GEditor->GetEditorWorldContext().World();
    const FString Map = World->GetPackage()->GetName();
    if (!TestTrue(TEXT("Preparation requires a disposable duplicate of the territory"),
        Map.StartsWith(TEXT("/ProjectWorldTestData/Generated/BuildingProfile/")) && Map.EndsWith(TEXT("/L_Kazan")) &&
        World->GetWorldPartition())) return false;
    auto Input = [](const TCHAR* Key) {
        return FPlatformMisc::GetEnvironmentVariable(*(FString(TEXT("PROJECT_BUILDING_BASELINE_")) + Key));
    };
    const FString Output = Input(TEXT("OUTPUT"));
    const FString ReceiptPath = Output / TEXT("cohort.tsv");
    if (!TestTrue(TEXT("Fresh receipt under building validation scratch"), !Output.IsEmpty() &&
        FPaths::IsUnderDirectory(Output, FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("tmp/world/building_assembly"))) &&
        !FPaths::FileExists(ReceiptPath))) return false;
    FProjectWorldCanonicalBundle Bundle;
    FProjectWorldCanonicalValidation Validation;
    FProjectWorldRealizationProfile Profile;
    FProjectWorldAuthoredOverlaySet Overlays;
    ProjectBuildingAssembly::FKit Kit;
    FString Error, Code, KitHash;
    if (!FProjectWorldCanonicalLoader::Load(Input(TEXT("CANONICAL")), Bundle, Validation))
    { AddError(Validation.Message); return false; }
    if (!ProjectWorldRealizationProfile::Load(Input(TEXT("PROFILE")), Profile, Code, Error) ||
        !ProjectWorldAuthoredOverlay::Load(Input(TEXT("OVERLAYS")), Overlays, Code, Error) ||
        !ProjectBuildingAssembly::ReadKit(Input(TEXT("KIT")), Kit, Error))
    { AddError(Error); return false; }
    const auto* Layer = Profile.Layers.FindByPredicate([](const auto& L){ return L.LayerId == TEXT("buildings"); });
    if (!TestTrue(TEXT("Inputs match the selected Kazan census"), Layer && Bundle.ProfileId == TEXT("kazan_territory_v1") &&
        Bundle.CompileResultHash == Input(TEXT("HASH")) && Profile.CanonicalProfileId == Bundle.ProfileId &&
        Overlays.GridId == Bundle.GridId && Kit.MaximumSupportSpan == 1.0 && Kit.FloorHeight == 3.0 &&
        FProjectWorldCanonicalLoader::ComputeFileSha256(Input(TEXT("KIT")), KitHash))) return false;
    const FProjectWorldLayerInputs Inputs{Bundle, Profile, *Layer, Overlays};
    const FString CellId = Bundle.GridId + TEXT(":x6:y7");
    const auto* Cell = Bundle.Cells.FindByPredicate([&](const auto& C){ return C.CellId == CellId; });
    if (!TestNotNull(TEXT("Frozen cohort cell"), Cell)) return false;

    ProjectWorldBuildingSelection::FSet Selection;
    TArray<FString> ExpectedIds;
    FString Receipt;
    FVector Viewpoint = FVector::ZeroVector;
    // The cohort and individual counts were fixed by the independent footprint census.
    const TPair<int32, int32> Cohort[] = {{954005020,51},{954005216,69},{954005528,57},{954005678,45},
        {954005754,51},{954005764,63},{954005793,51},{954005970,45}};
    for (const auto& Pair : Cohort)
    {
        ProjectWorldBuildingSelection::FSelected Site;
        Site.FeatureId = FString::Printf(TEXT("alis:osm:way:%d"), Pair.Key);
        Site.CellId = CellId;
        Site.Kit = Kit;
        Site.KitHash = KitHash;
        ExpectedIds.Add(Site.FeatureId);
        if (!ProjectWorldBuildingSelection::Admit(Inputs, MoveTemp(Site), Selection, Error))
        { AddError(Error); return false; }
        if (!TestEqual(TEXT("Admitted the requested feature"), Selection.Buildings.Num(), ExpectedIds.Num())) return false;
        const auto& Fit = Selection.Buildings.Last().Fit;
        if (!TestTrue(*ExpectedIds.Last(), Fit.FeatureId == ExpectedIds.Last() &&
            Fit.Plan.EntranceAccess == ProjectBuildingAssembly::EEntranceAccess::Direct &&
            int32(Fit.Plan.Instances.size()) == Pair.Value)) return false;
        Receipt += FString::Printf(TEXT("%s\t%d\n"), *Fit.FeatureId, Pair.Value);
        if (Pair.Key == 954005754)
        {
            FBox2D Footprint(ForceInit);
            for (const auto& P : Bundle.Features.FindChecked(Fit.FeatureId).BuildingVolumes[0].GeometryPolygons[0].Outer)
                Footprint += P;
            Viewpoint = FProjectWorldCanonicalLoader::CanonicalToUnreal(Bundle,
                FVector(Footprint.GetCenter(), Fit.SupportMaximum + Fit.Input.Height + 1.5));
        }
    }

    FProjectWorldBuildingMeshBuildResult Full, Retained;
    if (!ProjectWorldBuildingRealization::BuildCellOutput(Bundle, *Cell, *Layer, Overlays, Full, Error) ||
        !ProjectWorldBuildingRealization::BuildCellOutput(Bundle, *Cell, *Layer, Overlays, Retained, Error, &Selection))
    { AddError(Error); return false; }
    auto Excluded = Retained.AssemblyExcludedFeatures;
    Excluded.Sort();
    if (!TestTrue(TEXT("Exactly the eight classified features leave combined massing"),
        Excluded == ExpectedIds && Full.Emissions.Num() == Retained.Emissions.Num() + Excluded.Num() &&
        Retained.ActorOrigin.Equals(Full.ActorOrigin) && Retained.TriangleCount < Full.TriangleCount)) return false;

    TArray<FGuid> Matches;
    const FName Label(*(TEXT("ProjectWorld Buildings ") + CellId));
    FWorldPartitionHelpers::ForEachActorDescInstance<AStaticMeshActor>(World->GetWorldPartition(),
        [&](const FWorldPartitionActorDescInstance* Desc)
        {
            if (Desc->GetActorLabel() == Label) Matches.Add(Desc->GetGuid());
            return true;
        });
    if (!TestEqual(TEXT("One duplicated massing cell by geographic label"), Matches.Num(), 1)) return false;
    FWorldPartitionReference MassingRef(World->GetWorldPartition(), Matches[0]);
    auto* Actor = Cast<AStaticMeshActor>(MassingRef.GetActor());
    FString SavedCell, SavedHash;
    if (!TestTrue(TEXT("Duplicated actor has a classified geographic identity"),
        ProjectWorldBuildingRealization::ReadActorIdentity(Actor, SavedCell, SavedHash)) ||
        !TestEqual(TEXT("Duplicated cell"), SavedCell, CellId) ||
        !TestEqual(TEXT("Saved geographic geometry"), SavedHash, Full.SemanticDigest) ||
        !TestTrue(TEXT("Duplicate package owner"), Actor->GetExternalPackage() &&
        Actor->GetExternalPackage()->GetName().StartsWith(TEXT("/ProjectWorldTestData/")))) return false;
    auto* Component = Actor->GetStaticMeshComponent();
    UStaticMesh* Original = Component->GetStaticMesh();
    auto* Material = Component->GetMaterial(0);
    if (!TestTrue(TEXT("Source massing is a shared accepted asset"),
        Original && Original->GetPackage()->GetName().StartsWith(TEXT("/ProjectWorldData/")) && Material)) return false;
    const FString PackageName = FPackageName::GetLongPackagePath(Map) / TEXT("SM_RetainedMassing");
    if (!TestFalse(TEXT("Candidate mesh package must be fresh"), FPackageName::DoesPackageExist(PackageName))) return false;
    auto* Package = CreatePackage(*PackageName);
    auto* Mesh = DuplicateObject<UStaticMesh>(Original, Package, TEXT("SM_RetainedMassing"));
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bUseHashAsGuid = true;
    if (!TestTrue(TEXT("Build retained geography with the original mesh settings"),
        Mesh && Mesh->BuildFromMeshDescriptions({&Retained.MeshDescription}, Params))) return false;
    Mesh->MarkPackageDirty();
    Component->SetStaticMesh(Mesh);
    Actor->Tags.Remove(FName(*(TEXT("ProjectWorld.BuildingSemantic=") + SavedHash)));
    Actor->Tags.Add(FName(*(TEXT("ProjectWorld.BuildingSemantic=") + Retained.SemanticDigest)));
    Actor->MarkPackageDirty();
    if (!TestTrue(TEXT("Persist only the duplicate cell and its private mesh"),
        UEditorLoadingAndSavingUtils::SavePackages({Package, Actor->GetExternalPackage()}, false))) return false;

    FProjectWorldLayerInventory Inventory;
    Inventory.FinalDirtyUnits.Add(CellId);
    for (const auto& C : Bundle.Cells)
    {
        FString Hash;
        if (!ProjectWorldBuildingSelection::HashCell(Inputs, Selection, C, Hash, Error)) { AddError(Error); return false; }
        Inventory.CanonicalInputs.Add({C.CellId, Hash});
    }
    const TMap<FName, UMaterialInterface*> Materials{{TEXT("building"), Material}};
    const FProjectWorldLayerApplyContext Context{*World, Inputs, Inventory.FinalDirtyUnits, Materials};
    FProjectWorldRealizationResult Result;
    if (!ProjectWorldBuildingSelection::Apply(Context, Selection, Inventory, Result, Error))
    { AddError(Error); return false; }
    if (!TestEqual(TEXT("New spatial World hosts"), Result.CreatedActorCount, ExpectedIds.Num())) return false;
    AddInfo(FString::Printf(TEXT("Kazan cell %s: %d -> %d classified features, %d -> %d triangles"),
        *CellId, Full.Emissions.Num(), Retained.Emissions.Num(), Full.TriangleCount, Retained.TriangleCount));
    Receipt = FString::Printf(TEXT("%.4f\t%.4f\t%.4f\n"), Viewpoint.X, Viewpoint.Y, Viewpoint.Z) + Receipt;
    return TestTrue(TEXT("Write measured scene and expected counts for the cooked run"),
        FFileHelper::SaveStringToFile(Receipt, *ReceiptPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
}
#endif
