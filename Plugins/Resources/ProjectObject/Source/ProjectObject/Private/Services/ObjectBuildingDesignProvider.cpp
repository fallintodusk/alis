#include "Services/ObjectBuildingDesignProvider.h"
#include "Data/ObjectBuildingSection.h"
#include "Data/ObjectDefinition.h"
#include "Engine/AssetManager.h"

bool FObjectBuildingDesignProvider::ReadDesign(const FPrimaryAssetId& Id, FProjectBuildingDesign& Out, FString& Error) const
{
    Out = {};
    Error = TEXT("Building design is unavailable or invalid: ") + Id.ToString();
    if (Id.PrimaryAssetType != FPrimaryAssetType(TEXT("ObjectDefinition")) || !UAssetManager::IsInitialized())
        return false;
    const auto* Definition = Cast<UObjectDefinition>(UAssetManager::Get().GetPrimaryAssetPath(Id).TryLoad());
    if (!Definition || Definition->GetPrimaryAssetId() != Id) return false;
    const auto* Section = Definition->GetSection<FObjectBuildingSection>(ObjectSectionIds::Building);
    if (!Section || !Section->IsValid()) return false;

    FProjectBuildingDesign Design;
    Design.FloorHeightMeters = Section->FloorHeightMeters;
    Design.EntranceBay = Section->EntranceBay;
    for (const auto& Mesh : Definition->Meshes)
    {
        if (Mesh.Id.IsNone() || Mesh.Asset.IsNull() || Design.Modules.Contains(Mesh.Id)) return false;
        Design.Modules.Add(Mesh.Id, Mesh.Asset.ToSoftObjectPath());
    }
    Out = MoveTemp(Design);
    Error.Reset();
    return true;
}
