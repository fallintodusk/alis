#include "Data/ObjectBuildingSection.h"
#include "Data/ObjectDefinition.h"
#include "DefinitionValidator.h"
#include "Dom/JsonObject.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/SavePackage.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FBuildingDesignImportTest, "Project.Definitions.Import.BuildingDesign",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FBuildingDesignImportTest::GetTests(TArray<FString>& Names, TArray<FString>& Parameters) const
{
    if (!FPlatformMisc::GetEnvironmentVariable(TEXT("PROJECT_BUILDING_DESIGN_OUTPUT")).IsEmpty())
    {
        Names.Add(TEXT("")); Parameters.Add(TEXT(""));
    }
}

bool FBuildingDesignImportTest::RunTest(const FString&)
{
    const FString Root = FPaths::ConvertRelativePathToFull(FPlatformMisc::GetEnvironmentVariable(TEXT("PROJECT_BUILDING_DESIGN_OUTPUT")));
    const FString Scratch = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("tmp/world/building_assembly"));
    if (!TestTrue(TEXT("A fresh package is saved in building assembly scratch"),
        FPaths::IsUnderDirectory(Root, Scratch) && !FPaths::DirectoryExists(Root))) return false;
    const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("ProjectObject"));
    FString Text, Error;
    TSharedPtr<FJsonObject> Json;
    if (!Plugin || !FFileHelper::LoadFileToString(Text, *(Plugin->GetBaseDir() / TEXT("Tests/Fixtures/KazanDetached.json"))) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json)
    { AddError(TEXT("Cannot read the ProjectObject design fixture.")); return false; }

    FDefinitionTypeInfo Type;
    Type.DefinitionClass = UObjectDefinition::StaticClass();
    const FName Id(*Json->GetStringField(TEXT("id")));
    const auto Building = Json->GetObjectField(TEXT("sections"))->GetObjectField(TEXT("building"));
    const double Bay = Building->GetNumberField(TEXT("entranceBay"));
    Building->SetNumberField(TEXT("entranceBay"), 1.5);
    if (!TestTrue(TEXT("A fractional entrance bay is refused before publication"),
        !FDefinitionValidator::ImportCandidate(Type, Json, nullptr, Id, Error))) return false;
    Building->SetNumberField(TEXT("entranceBay"), double(MAX_int32) + 1);
    if (!TestNull(TEXT("An unrepresentable entrance index is refused"), FDefinitionValidator::ImportCandidate(Type, Json, nullptr, Id, Error))) return false;
    const double Pitch = Building->GetNumberField(TEXT("floorHeightMeters"));
    Building->SetNumberField(TEXT("entranceBay"), 21);
    Building->SetNumberField(TEXT("floorHeightMeters"), 12);
    if (!TestNotNull(TEXT("A design can describe a high hall with a wide facade"), FDefinitionValidator::ImportCandidate(Type, Json, nullptr, Id, Error))) return false;
    Building->SetNumberField(TEXT("floorHeightMeters"), Pitch);
    Building->SetNumberField(TEXT("entranceBay"), Bay);
    auto* Candidate = Cast<UObjectDefinition>(FDefinitionValidator::ImportCandidate(Type, Json, nullptr, Id, Error));
    if (!Candidate) { AddError(Error); return false; }
    if (!TestTrue(TEXT("The generator validates the shared mesh references"), FDefinitionValidator::ValidateAsset(Type, Candidate, Id.ToString()).IsEmpty()))
        return false;
    const FString Mount = TEXT("/ProjectBuildingDesignFixture/");
    FPackageName::RegisterMountPoint(Mount, Root + TEXT("/"));
    ON_SCOPE_EXIT { FPackageName::UnRegisterMountPoint(Mount, Root + TEXT("/")); };
    auto* Package = CreatePackage(*(Mount + Id.ToString()));
    auto* Asset = DuplicateObject<UObjectDefinition>(Candidate, Package, Id);
    Asset->ClearFlags(RF_Transient);
    Asset->SetFlags(RF_Public | RF_Standalone);
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    return TestTrue(TEXT("The imported design saves as a native definition"),
        UPackage::SavePackage(Package, Asset, *(Root / (Id.ToString() + TEXT(".uasset"))), Args));
}
#endif
