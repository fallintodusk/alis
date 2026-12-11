#include "ProjectMeshManufacturing.h"
#include "ProjectMeshResources.h"
#include "Algo/AllOf.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/SavePackage.h"
#include "Utilities/ProjectSha256.h"

namespace ProjectMeshManufacturing
{
    FPathsConfig FPathsConfig::Production()
    {
        const FString Root = IPluginManager::Get().FindPlugin(TEXT("ProjectMesh"))->GetBaseDir();
        return {Root / TEXT("Data/Modules"), TEXT("/ProjectMesh/Modules"),
            Root / TEXT("Data/Manifests/Modules/accepted.json")};
    }

    static FString PackageFilename(const FPathsConfig& Paths, const FString& Id)
    {
        return FPackageName::LongPackageNameToFilename(Paths.PackageRoot / Id, FPackageName::GetAssetPackageExtension());
    }

    static FString SchemaFile()
    {
        return IPluginManager::Get().FindPlugin(TEXT("ProjectMesh"))->GetBaseDir() / TEXT("Data/Schemas/mesh-manifest.schema.json");
    }

    static bool IsHash(const FString& Value)
    {
        return Value.Len() == 64 && Algo::AllOf(Value, [](TCHAR C){ return FChar::IsHexDigit(C) && !FChar::IsUpper(C); });
    }

    static bool ReadManifest(const FPathsConfig& Paths, TSharedPtr<FJsonObject>& Resources, FString& Error,
        const FString* Requested = nullptr)
    {
        FString Text, Schema;
        TSharedPtr<FJsonObject> Document;
        const TArray<TSharedPtr<FJsonValue>>* Records = nullptr;
        if (!FFileHelper::LoadFileToString(Text, *Paths.Manifest) ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Document) || !Document ||
            !HasExactFields(*Document, {TEXT("$schema"), TEXT("records")}) || !Document->TryGetStringField(TEXT("$schema"), Schema) ||
            !FPaths::IsRelative(Schema) || !FPaths::IsSamePath(FPaths::GetPath(Paths.Manifest) / Schema, SchemaFile()) ||
            !Document->TryGetArrayField(TEXT("records"), Records) || Records->IsEmpty())
        {
            Error = TEXT("Invalid accepted mesh manifest: ") + Paths.Manifest;
            return false;
        }
        bool bFound = Requested == nullptr;
        auto Entries = MakeShared<FJsonObject>();
        for (const auto& Entry : *Records)
        {
            const TSharedPtr<FJsonObject>* Record = nullptr;
            FString Revision, Hash, Path, SourceHash, SourcePath;
            if (!Entry->TryGetObject(Record) ||
                !HasExactFields(**Record, {TEXT("revision"), TEXT("package_sha256"), TEXT("output_object_path"),
                    TEXT("recipe_path"), TEXT("recipe_source_sha256")}) ||
                !(*Record)->TryGetStringField(TEXT("output_object_path"), Path) ||
                !(*Record)->TryGetStringField(TEXT("recipe_path"), SourcePath) || SourcePath.IsEmpty() ||
                !(*Record)->TryGetStringField(TEXT("recipe_source_sha256"), SourceHash) || !IsHash(SourceHash) ||
                !(*Record)->TryGetStringField(TEXT("revision"), Revision) || !IsHash(Revision) ||
                !(*Record)->TryGetStringField(TEXT("package_sha256"), Hash) || !IsHash(Hash))
            {
                Error = TEXT("Invalid accepted mesh record in ") + Paths.Manifest;
                return false;
            }
            const FString Id = FPackageName::ObjectPathToObjectName(Path);
            if (!IsResourceId(Id) || !Path.Equals(Paths.PackageRoot / Id + TEXT(".") + Id, ESearchCase::CaseSensitive)
                || Entries->HasField(Id))
            {
                Error = TEXT("Invalid or duplicate accepted mesh path: ") + Path;
                return false;
            }
            Entries->SetObjectField(Id, *Record);
            if (Requested && Requested->Equals(Id, ESearchCase::CaseSensitive)) bFound = true;
        }
        if (!bFound) { Error = TEXT("Mesh ID is absent from the accepted catalog: ") + *Requested; return false; }
        Resources = Entries;
        return true;
    }

    bool Generate(const FPathsConfig& Paths, bool bValidateOnly, bool bFailAfterSave, FResult& Result)
    {
        TSharedPtr<FJsonObject> Accepted = MakeShared<FJsonObject>();
        if (FPaths::FileExists(Paths.Manifest) && !ReadManifest(Paths, Accepted, Result.Error)) return false;
        TArray<FString> Files;
        IFileManager::Get().FindFilesRecursive(Files, *Paths.Recipes, TEXT("*.json"), true, false);
        Files.Sort();
        TMap<FName, FString> Seen;
        TArray<TPair<FRecipe, TSharedPtr<FJsonObject>>> Changed;
        TArray<TSharedPtr<FJsonValue>> Records;
        bool bSourceChanged = false;
        for (const FString& File : Files)
        {
            FRecipe Recipe;
            // Hold the source open while the parser and the release digest read it.
            TUniquePtr<FArchive> Source(IFileManager::Get().CreateFileReader(*File));
            FString SourceText, SourceHash;
            if (!Source || Source->TotalSize() > 65536 || !FFileHelper::LoadFileToString(SourceText, *Source)
                || !FProjectSha256::HashNormalizedText(SourceText, SourceHash))
            {
                Result.Error = TEXT("Cannot authenticate mesh module definition: ") + File;
                return false;
            }
            if (!ReadRecipe(File, Recipe, Result.Error)) return false;
            if (Seen.Contains(FName(*Recipe.Id)))
            {
                Result.Error = TEXT("Duplicate mesh ID: ") + Recipe.Id;
                return false;
            }
            Seen.Add(FName(*Recipe.Id), Recipe.Id);
            const FString Filename = PackageFilename(Paths, Recipe.Id);
            FString Relative = FPaths::ConvertRelativePathToFull(File);
            FPaths::MakePathRelativeTo(Relative, *(FPaths::ConvertRelativePathToFull(Paths.Recipes) + TEXT("/")));
            auto Record = MakeShared<FJsonObject>();
            Record->SetStringField(TEXT("recipe_path"), Relative);
            Record->SetStringField(TEXT("recipe_source_sha256"), SourceHash);
            Record->SetStringField(TEXT("output_object_path"), Paths.PackageRoot / Recipe.Id + TEXT(".") + Recipe.Id);
            Record->SetStringField(TEXT("revision"), Recipe.Revision);
            Records.Add(MakeShared<FJsonValueObject>(Record));
            const TSharedPtr<FJsonObject>* Prior = nullptr;
            if (Accepted->TryGetObjectField(Recipe.Id, Prior))
            {
                FString Hash;
                if (!FProjectSha256::HashFile(Filename, Hash) || Hash != (*Prior)->GetStringField(TEXT("package_sha256")))
                {
                    Result.Error = TEXT("Accepted mesh package missing or modified: ") + Filename;
                    return false;
                }
                bSourceChanged |= !Relative.Equals((*Prior)->GetStringField(TEXT("recipe_path")), ESearchCase::CaseSensitive)
                    || SourceHash != (*Prior)->GetStringField(TEXT("recipe_source_sha256"));
                Record->SetStringField(TEXT("package_sha256"), Hash);
                if (Recipe.Revision == (*Prior)->GetStringField(TEXT("revision"))) { ++Result.Skipped; continue; }
            }
            else if (FPaths::FileExists(Filename))
            {
                Result.Error = TEXT("Package already exists outside accepted mesh ownership: ") + Filename;
                return false;
            }
            Changed.Emplace(MoveTemp(Recipe), Record);
        }
        if (Files.IsEmpty())
        {
            Result.Error = TEXT("Mesh recipe set is empty.");
            return false;
        }
        for (const auto& Entry : Accepted->Values)
        {
            const FString* Spelling = Seen.Find(FName(*Entry.Key));
            if (!Spelling || !Spelling->Equals(*Entry.Key, ESearchCase::CaseSensitive))
            {
                Result.Error = TEXT("Missing definition for accepted mesh: ") + FString(*Entry.Key);
                return false;
            }
        }
        if (bValidateOnly && (!Changed.IsEmpty() || bSourceChanged))
        {
            Result.Error = TEXT("Mesh resources require regeneration.");
            return false;
        }
        for (const auto& Change : Changed)
        {
            const FRecipe& Recipe = Change.Key;
            const FString Name = Paths.PackageRoot / Recipe.Id;
            const FString Filename = PackageFilename(Paths, Recipe.Id);
            UPackage* Package = FPaths::FileExists(Filename) ? LoadPackage(nullptr, *Name, LOAD_None) : CreatePackage(*Name);
            if (!Package) { Result.Error = TEXT("Cannot open mesh package: ") + Name; return false; }
            Package->FullyLoad();
            UStaticMesh* Mesh = FindObject<UStaticMesh>(Package, *Recipe.Id);
            if (!Mesh) Mesh = NewObject<UStaticMesh>(Package, FName(*Recipe.Id), RF_Public | RF_Standalone);
            FSavePackageArgs Save;
            Save.TopLevelFlags = RF_Public | RF_Standalone;
            FString Hash;
            if (!Build(*Mesh, Recipe) || !IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true) ||
                !UPackage::SavePackage(Package, Mesh, *Filename, Save) || !FProjectSha256::HashFile(Filename, Hash))
            {
                Result.Error = TEXT("Failed to manufacture mesh: ") + Name;
                return false;
            }
            if (bFailAfterSave) { Result.Error = TEXT("Injected post-save failure."); return false; }
            Change.Value->SetStringField(TEXT("package_sha256"), Hash);
            ++Result.Generated;
        }
        if (Result.Generated || bSourceChanged)
        {
            auto Document = MakeShared<FJsonObject>();
            FString Schema = FPaths::ConvertRelativePathToFull(SchemaFile());
            const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::GetPath(Paths.Manifest));
            FPaths::MakePathRelativeTo(Schema, *(Directory + TEXT("/")));
            Document->SetStringField(TEXT("$schema"), Schema);
            Document->SetArrayField(TEXT("records"), Records);
            FString Json;
            FJsonSerializer::Serialize(Document, TJsonWriterFactory<>::Create(&Json));
            if (!IFileManager::Get().MakeDirectory(*Directory, true) ||
                !FFileHelper::SaveStringToFile(Json + LINE_TERMINATOR, *Paths.Manifest, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            {
                Result.Error = TEXT("Could not save accepted mesh manifest.");
                return false;
            }
        }
        return FProjectSha256::HashFile(Paths.Manifest, Result.ManifestHash);
    }
}

bool ProjectMeshResources::Resolve(FStringView Id, UStaticMesh*& Mesh, FString& Revision, FString& Error)
{
    using namespace ProjectMeshManufacturing;
    Mesh = nullptr;
    Revision.Reset();
    const FString Name(Id);
    if (!IsResourceId(Name)) { Error = TEXT("Invalid shared mesh ID: ") + Name; return false; }
    const auto Paths = FPathsConfig::Production();
    TSharedPtr<FJsonObject> Accepted;
    if (!ReadManifest(Paths, Accepted, Error, &Name)) return false;
    const TSharedPtr<FJsonObject>* Record = nullptr;
    FString Hash;
    if (!Accepted->TryGetObjectField(Name, Record) || !FProjectSha256::HashFile(PackageFilename(Paths, Name), Hash) ||
        Hash != (*Record)->GetStringField(TEXT("package_sha256")))
    {
        Error = TEXT("Shared mesh is missing or differs from its accepted package: ") + Name;
        return false;
    }
    Mesh = LoadObject<UStaticMesh>(nullptr, *(Paths.PackageRoot / Name + TEXT(".") + Name));
    if (!Mesh || !Mesh->GetName().Equals(Name, ESearchCase::CaseSensitive))
    {
        Mesh = nullptr;
        Error = TEXT("Cannot load the exact accepted static mesh: ") + Name;
        return false;
    }
    Revision = (*Record)->GetStringField(TEXT("revision"));
    return true;
}
