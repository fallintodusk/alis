#include "ProjectWorldBuildingAssembly.h"
#include "ProjectWorldBuildingRealization.h"
#include "ProjectWorldAuthoredOverlay.h"
#include "ProjectWorldCanonicalBundle.h"
#include "ProjectWorldRealizationProfile.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
    const FString ManhattanAnchor = TEXT("alis:osm:way:250440683");
    const FString ManhattanIrregular = TEXT("alis:osm:way:250269730");

    FString BaselineInput(const TCHAR* Suffix)
    {
        return FPlatformMisc::GetEnvironmentVariable(*(FString(TEXT("PROJECT_BUILDING_BASELINE_")) + Suffix));
    }

    FString SingleRingCorners(const FProjectWorldCanonicalFeature& Feature)
    {
        if (Feature.BuildingVolumes.Num() != 1 || Feature.BuildingVolumes[0].GeometryPolygons.Num() != 1)
        {
            return {};
        }
        const auto& Polygon = Feature.BuildingVolumes[0].GeometryPolygons[0];
        if (!Polygon.Holes.IsEmpty() || Polygon.Outer.IsEmpty())
        {
            return {};
        }
        const int32 Count = Polygon.Outer.Num() - int32(Polygon.Outer[0].Equals(Polygon.Outer.Last(), 1.e-8));
        return FString::FromInt(Count);
    }

    struct FFitCensus
    {
        int32 Sites = 0;
        int32 Fitted = 0;
        int32 Admitted = 0;
        int32 ClassifiedCells = 0;
        bool bMeasureAccess = false;
        double PrepareSeconds = 0;
        double ClassifierSeconds = 0;
        FString Rows = TEXT("feature_id\tcell\tcorners\toutcome\tfloors\tinstances\twidth_m\tdepth_m\tsupport_span_m\trelated_classifier_records\tentrance_access\taccess_reason\n");
    };

    bool MeasureCell(const FProjectWorldCanonicalBundle& Bundle, const FProjectWorldCanonicalCell& Cell,
        const FProjectWorldRealizationLayer& Layer, const FProjectWorldAuthoredOverlaySet& Overlays,
        const ProjectBuildingAssembly::FKit& Kit, FFitCensus& Census, FString& Error)
    {
        const TArray<FString> BuildingIds = ProjectWorldBuildingMeshBuilder::CellBuildingFeatureIds(Bundle, Cell);
        if (BuildingIds.IsEmpty())
        {
            return true;
        }
        FProjectWorldBuildingMeshBuildResult Massing;
        const double Started = FPlatformTime::Seconds();
        if (!ProjectWorldBuildingRealization::BuildCellOutput(Bundle, Cell, Layer, Overlays, Massing, Error))
        {
            return false;
        }
        Census.ClassifierSeconds += FPlatformTime::Seconds() - Started;
        ++Census.ClassifiedCells;
        TSet<FString> Emitted;
        for (const auto& Entry : Massing.Emissions)
        {
            Emitted.Add(Entry.FeatureId);
        }
        for (const FString& Id : BuildingIds)
        {
            const auto& Feature = Bundle.Features.FindChecked(Id);
            if (Feature.OwnerCellId != Cell.CellId)
            {
                continue;
            }
            ++Census.Sites;
            FString Outcome, RelatedRecords, Access, AccessReason;
            ProjectWorldBuildingAssembly::FPrepared Plan;
            const double PlanStart = FPlatformTime::Seconds();
            const bool bFits = ProjectWorldBuildingAssembly::PrepareShell(Bundle, Cell, Overlays, Id, Kit, Plan, Outcome);
            Census.PrepareSeconds += FPlatformTime::Seconds() - PlanStart;
            if (bFits)
            {
                ++Census.Fitted;
                if (Emitted.Contains(Id))
                {
                    Outcome = TEXT("accepted");
                    ++Census.Admitted;
                    if (Census.bMeasureAccess)
                    {
                        using namespace ProjectWorldBuildingAssembly;
                        switch (FitEntranceAccess(Bundle, Cell, Overlays, Plan, AccessReason))
                        {
                        case EAccessResult::Admitted:
                            Access = Plan.Plan.EntranceAccess == ProjectBuildingAssembly::EEntranceAccess::Steps ? TEXT("steps") : TEXT("direct");
                            break;
                        case EAccessResult::KeepMassing: Access = TEXT("massing"); break;
                        default: Error = Id + TEXT(": ") + AccessReason; return false;
                        }
                    }
                }
                else
                {
                    TArray<FString> Relations;
                    for (const auto& Rejection : Massing.Rejections)
                    {
                        if (Rejection.FeatureIds.Contains(Id))
                        {
                            Relations.AddUnique(Rejection.Reason);
                        }
                    }
                    Outcome = TEXT("not emitted by World classifier");
                    RelatedRecords = FString::Join(Relations, TEXT(", "));
                }
            }
            if (Outcome.IsEmpty())
            {
                Error = TEXT("Fitter returned no outcome for ") + Id;
                return false;
            }
            const FString Metrics = bFits
                ? FString::Printf(TEXT("%d\t%d\t%.6f\t%.6f\t%.6f"), Plan.Plan.Floors,
                    int32(Plan.Plan.Instances.size()), Plan.Input.Width, Plan.Input.Depth, Plan.Input.SupportSpan)
                : TEXT("\t\t\t\t");
            Census.Rows += FString::Printf(TEXT("%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n"),
                *Id, *Cell.CellId, *SingleRingCorners(Feature), *Outcome, *Metrics, *RelatedRecords, *Access, *AccessReason);
        }
        return true;
    }
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectWorldBuildingFitBaselineTest, "Project.World.BuildingAssembly.FitBaseline",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FProjectWorldBuildingFitBaselineTest::GetTests(TArray<FString>& Names, TArray<FString>& Parameters) const
{
    if (!BaselineInput(TEXT("OUTPUT")).IsEmpty())
    {
        Names.Add(TEXT(""));
        Parameters.Add(TEXT(""));
    }
}

bool FProjectWorldBuildingFitBaselineTest::RunTest(const FString&)
{
    const FString Output = BaselineInput(TEXT("OUTPUT")) / TEXT("sites.tsv");
    const FString Scratch = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("tmp/world/building_assembly"));
    if (!TestTrue(TEXT("Census destination is fresh and in scratch"),
        FPaths::IsUnderDirectory(Output, Scratch) && !FPaths::FileExists(Output)))
    {
        return false;
    }
    FProjectWorldCanonicalBundle Bundle;
    FProjectWorldCanonicalValidation Validation;
    if (!FProjectWorldCanonicalLoader::Load(BaselineInput(TEXT("CANONICAL")), Bundle, Validation))
    {
        AddError(Validation.ErrorCode + TEXT(": ") + Validation.Message + TEXT(" ") + Validation.Detail);
        return false;
    }
    FProjectWorldRealizationProfile Profile;
    FProjectWorldAuthoredOverlaySet Overlays;
    ProjectBuildingAssembly::FKit Kit;
    FString Code, Error;
    if (!ProjectWorldRealizationProfile::Load(BaselineInput(TEXT("PROFILE")), Profile, Code, Error) ||
        !ProjectWorldAuthoredOverlay::Load(BaselineInput(TEXT("OVERLAYS")), Overlays, Code, Error) ||
        !ProjectBuildingAssembly::ReadKit(BaselineInput(TEXT("KIT")), Kit, Error))
    {
        AddError(Code + TEXT(": ") + Error);
        return false;
    }
    const auto* Layer = Profile.Layers.FindByPredicate([](const auto& L) { return L.LayerId == TEXT("buildings"); });
    if (!TestTrue(TEXT("Inputs identify one authenticated territory and its building layer"), Layer &&
        Bundle.ProfileId == BaselineInput(TEXT("PROFILE_ID")) && Bundle.CompileResultHash == BaselineInput(TEXT("HASH")) &&
        Profile.CanonicalProfileId == Bundle.ProfileId && Overlays.GridId == Bundle.GridId &&
        Overlays.WorldDataPluginName == Profile.WorldDataPluginName))
    {
        return false;
    }
    TSet<FString> SelectedCells;
    if (Bundle.ProfileId == TEXT("manhattan_showcase_v1"))
    {
        for (const FString& Id : {ManhattanAnchor, ManhattanIrregular})
        {
            const auto* Feature = Bundle.Features.Find(Id);
            if (!TestNotNull(TEXT("Manhattan reference site exists"), Feature)) return false;
            SelectedCells.Add(Feature->OwnerCellId);
        }
    }
    FFitCensus Census;
    Census.bMeasureAccess = BaselineInput(TEXT("MEASURE_ACCESS")) == TEXT("1");
    for (const auto& Cell : Bundle.Cells)
    {
        if (!SelectedCells.IsEmpty() && !SelectedCells.Contains(Cell.CellId)) continue;
        if (!MeasureCell(Bundle, Cell, *Layer, Overlays, Kit, Census, Error))
        {
            AddError(Cell.CellId + TEXT(": ") + Error);
            return false;
        }
    }
    AddInfo(FString::Printf(TEXT("Fit baseline: %s sites=%d fitted=%d admitted=%d classifier_cells=%d prepare_seconds=%.3f classification_and_massing_seconds=%.3f"),
        *Bundle.ProfileId, Census.Sites, Census.Fitted, Census.Admitted, Census.ClassifiedCells,
        Census.PrepareSeconds, Census.ClassifierSeconds));
    return TestTrue(TEXT("Measured site census was written"), Census.Sites > 0 &&
        FFileHelper::SaveStringToFile(Census.Rows, *Output, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
}
#endif
