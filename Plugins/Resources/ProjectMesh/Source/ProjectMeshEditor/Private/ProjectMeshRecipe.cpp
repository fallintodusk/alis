#include "ProjectMeshManufacturing.h"
#include "Algo/AllOf.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Utilities/ProjectSha256.h"

namespace ProjectMeshManufacturing
{
    namespace
    {
        bool IsIdentifier(const FString& Value)
        {
            return !Value.IsEmpty() && Value.Len() <= 60 && !FName(*Value).IsNone() && FChar::IsAlpha(Value[0]) &&
                Algo::AllOf(Value, [](TCHAR C) { return C < 128 && (FChar::IsAlnum(C) || C == '_'); });
        }

        bool VectorField(const FJsonObject& Object, const TCHAR* Key, double Min, FVector& Out)
        {
            const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
            if (!Object.TryGetArrayField(Key, Items) || Items->Num() != 3) return false;
            for (int32 I = 0; I < 3; ++I)
            {
                const auto& Item = (*Items)[I];
                if (Item->Type != EJson::Number || !Item->TryGetNumber(Out[I]) ||
                    !FMath::IsFinite(Out[I]) || Out[I] < Min || Out[I] > 100000) return false;
                if (Out[I] == 0) Out[I] = 0;
            }
            return true;
        }

        FString VectorKey(const FVector& V)
        {
            return FString::Printf(TEXT("|%.17g,%.17g,%.17g"), V.X, V.Y, V.Z);
        }
    }

    bool HasExactFields(const FJsonObject& Object, std::initializer_list<const TCHAR*> Fields)
    {
        if (Object.Values.Num() != static_cast<int32>(Fields.size())) return false;
        for (const auto& Entry : Object.Values)
        {
            bool bExpected = false;
            for (const TCHAR* Field : Fields) bExpected |= FCString::Strcmp(*Entry.Key, Field) == 0;
            if (!bExpected) return false;
        }
        return true;
    }

    bool IsResourceId(const FString& Id)
    {
        return Id.StartsWith(TEXT("SM_"), ESearchCase::CaseSensitive) && Id.Len() > 3 && Id.Len() <= 63 &&
            Algo::AllOf(Id, [](TCHAR C) { return C < 128 && (FChar::IsAlnum(C) || C == '_'); });
    }

    bool ReadRecipe(const FString& Path, FRecipe& Out, FString& Error)
    {
        Error = TEXT("Invalid mesh module definition: ") + Path;
        FString Text, Schema;
        TSharedPtr<FJsonObject> Document;
        const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("ProjectMesh"));
        if (!Plugin || IFileManager::Get().FileSize(*Path) > 65536 || !FFileHelper::LoadFileToString(Text, *Path) ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Document) || !Document ||
            !HasExactFields(*Document, {TEXT("$schema"), TEXT("id"), TEXT("material_slot"), TEXT("socket"), TEXT("boxes")}) ||
            !Document->TryGetStringField(TEXT("$schema"), Schema) ||
            !FPaths::IsRelative(Schema) || !FPaths::IsSamePath(FPaths::GetPath(Path) / Schema,
                Plugin->GetBaseDir() / TEXT("Data/Schemas/mesh-module.schema.json"))) return false;

        FRecipe Recipe;
        const TSharedPtr<FJsonObject>* Socket = nullptr;
        const TArray<TSharedPtr<FJsonValue>>* Boxes = nullptr;
        if (!Document->TryGetStringField(TEXT("id"), Recipe.Id) || !IsResourceId(Recipe.Id) ||
            !Document->HasTypedField<EJson::String>(TEXT("material_slot")) || !Document->TryGetStringField(TEXT("material_slot"), Recipe.Slot) || !IsIdentifier(Recipe.Slot) ||
            !Document->TryGetObjectField(TEXT("socket"), Socket) || !HasExactFields(**Socket, {TEXT("name"), TEXT("position_cm")}) ||
            !(*Socket)->HasTypedField<EJson::String>(TEXT("name")) || !(*Socket)->TryGetStringField(TEXT("name"), Recipe.Socket) || !IsIdentifier(Recipe.Socket) ||
            !VectorField(**Socket, TEXT("position_cm"), -100000, Recipe.SocketPosition) ||
            !Document->TryGetArrayField(TEXT("boxes"), Boxes) || Boxes->IsEmpty() || Boxes->Num() > 64) return false;

        FString Key = FString(UTF8_TO_TCHAR(PROJECT_MESH_COMPILER_SHA256)) + TEXT("|") + FEngineVersion::Current().ToString() + TEXT("|") +
            Recipe.Id + TEXT("|") + Recipe.Slot + TEXT("|") + Recipe.Socket + VectorKey(Recipe.SocketPosition);
        for (const auto& Value : *Boxes)
        {
            const TSharedPtr<FJsonObject>* Object = nullptr;
            FBoxPart Part;
            if (!Value->TryGetObject(Object) || !HasExactFields(**Object, {TEXT("center_cm"), TEXT("size_cm")}) ||
                !VectorField(**Object, TEXT("center_cm"), -100000, Part.Center) ||
                !VectorField(**Object, TEXT("size_cm"), .1, Part.Size)) return false;
            Key += VectorKey(Part.Center) + VectorKey(Part.Size);
            Recipe.Boxes.Add(Part);
        }
        if (!FProjectSha256::HashNormalizedText(Key, Recipe.Revision)) return false;
        Out = MoveTemp(Recipe);
        Error.Reset();
        return true;
    }
}
