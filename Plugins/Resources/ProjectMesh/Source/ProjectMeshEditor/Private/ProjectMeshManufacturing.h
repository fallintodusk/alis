#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include <initializer_list>

class UStaticMesh;

namespace ProjectMeshManufacturing
{
    struct FBoxPart
    {
        FVector Center;
        FVector Size;
    };

    struct FRecipe
    {
        FString Id, Slot, Socket, Revision;
        FVector SocketPosition;
        TArray<FBoxPart> Boxes;
    };

    struct FPathsConfig
    {
        FString Recipes, PackageRoot, Manifest;
        static FPathsConfig Production();
    };

    struct FResult
    {
        int32 Generated = 0, Skipped = 0;
        FString ManifestHash, Error;
    };

    bool ReadRecipe(const FString& Path, FRecipe& Out, FString& Error);
    bool HasExactFields(const FJsonObject& Object, std::initializer_list<const TCHAR*> Fields);
    bool IsResourceId(const FString& Id);
    bool Build(UStaticMesh& Mesh, const FRecipe& Recipe);
    bool Generate(const FPathsConfig& Paths, bool bValidateOnly, bool bFailAfterSave, FResult& Result);
}
