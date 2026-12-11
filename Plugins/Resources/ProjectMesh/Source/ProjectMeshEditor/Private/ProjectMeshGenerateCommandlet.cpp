#include "ProjectMeshGenerateCommandlet.h"
#include "ProjectMeshManufacturing.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/JsonSerializer.h"
#include "Utilities/ProjectSha256.h"

DEFINE_LOG_CATEGORY_STATIC(LogProjectMeshGeneration, Log, All);

UProjectMeshGenerateCommandlet::UProjectMeshGenerateCommandlet()
{
    IsClient = IsServer = false;
    IsEditor = LogToConsole = true;
}

int32 UProjectMeshGenerateCommandlet::Main(const FString& Params)
{
    using namespace ProjectMeshManufacturing;
    TArray<FString> Tokens, Switches;
    TMap<FString, FString> Args;
    ParseCommandLine(*Params, Tokens, Switches, Args);
    const FString Op = Args.FindRef(TEXT("operation")), Mode = Args.FindRef(TEXT("mode"));
    const FString Receipt = Args.FindRef(TEXT("receipt"));
    const bool bValidate = Mode == TEXT("validate");
    FGuid OperationGuid;
    if ((!bValidate && Mode != TEXT("regenerate")) || !FGuid::ParseExact(Op, EGuidFormats::Digits, OperationGuid) ||
        Op != Args.FindRef(TEXT("hosttransaction")) || Receipt.IsEmpty()) return 2;
    FPathsConfig Paths = FPathsConfig::Production();
    FString Mount;
    const FString TestRoot = Args.FindRef(TEXT("testroot"));
    if (!TestRoot.IsEmpty())
    {
        if (!FPaths::IsUnderDirectory(TestRoot, FPaths::ProjectDir() / TEXT("tmp/mesh/generation"))) return 2;
        Mount = TestRoot / TEXT("content/");
        FPackageName::RegisterMountPoint(TEXT("/ProjectMeshTest/"), Mount);
        Paths = {TestRoot / TEXT("recipes"), TEXT("/ProjectMeshTest/Modules"), TestRoot / TEXT("manifests/accepted.json")};
    }
    ON_SCOPE_EXIT { if (!Mount.IsEmpty()) FPackageName::UnRegisterMountPoint(TEXT("/ProjectMeshTest/"), Mount); };
    FResult R;
    const bool bAccepted = Generate(Paths, bValidate, !Mount.IsEmpty() && Args.FindRef(TEXT("injectfailure")) == TEXT("post-save"), R);
    const FString Status = bAccepted ? TEXT("accepted") : TEXT("rejected");
    auto Document = MakeShared<FJsonObject>();
    Document->SetStringField(TEXT("operation_id"), Op);
    Document->SetStringField(TEXT("status"), Status);
    Document->SetStringField(TEXT("manifest_sha256"), R.ManifestHash);
    Document->SetNumberField(TEXT("generated"), R.Generated);
    Document->SetNumberField(TEXT("skipped"), R.Skipped);
    Document->SetNumberField(TEXT("shader_compiles"), 0);
    Document->SetArrayField(TEXT("retained_orphans"), {});
    Document->SetStringField(TEXT("error"), R.Error);
    FString Authentication, Json;
    FProjectSha256::HashNormalizedText(FString::Printf(TEXT("operation=%s|status=%s|manifest=%s|generated=%d|skipped=%d"),
        *Op, *Status, *R.ManifestHash, R.Generated, R.Skipped), Authentication);
    Document->SetStringField(TEXT("authentication_sha256"), Authentication);
    FJsonSerializer::Serialize(Document, TJsonWriterFactory<>::Create(&Json));
    if (!FFileHelper::SaveStringToFile(Json, *Receipt, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) return 3;
    if (!bAccepted) UE_LOG(LogProjectMeshGeneration, Error, TEXT("Mesh manufacturing refused: %s"), *R.Error);
    return bAccepted ? 0 : 1;
}
