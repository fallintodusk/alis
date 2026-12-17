#include "ProjectBuildingAssemblyRealization.h"
#include "Interfaces/ProjectBuildingDesignProvider.h"
#include "ProjectServiceLocator.h"

bool ProjectBuildingAssembly::ApplyDesign(const FPrimaryAssetId& Id, FKit& Kit, FString& Error)
{
    const auto Provider = FProjectServiceLocator::Resolve<IProjectBuildingDesignProvider>();
    FProjectBuildingDesign Design;
    if (!Provider)
    {
        Error = TEXT("No building design provider is available.");
        return false;
    }
    if (!Provider->ReadDesign(Id, Design, Error)) return false;
    const FName Roles[] = { TEXT("wall"), TEXT("window"), TEXT("floor"), TEXT("roof") };
    if (Design.Modules.Num() != UE_ARRAY_COUNT(Roles) || !FMath::IsFinite(Design.FloorHeightMeters) ||
        Design.FloorHeightMeters <= 0 || Design.EntranceBay < 0)
    {
        Error = TEXT("Design is outside the supported modular layout.");
        return false;
    }
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Roles); ++Index)
    {
        const auto* Mesh = Design.Modules.Find(Roles[Index]);
        if (!Mesh || Mesh->ToString() != UTF8_TO_TCHAR(Kit.Modules[Index].ObjectPath.c_str()))
        {
            Error = TEXT("Design mesh does not match the admitted kit role: ") + Roles[Index].ToString();
            return false;
        }
    }
    Kit.FloorHeight = Design.FloorHeightMeters;
    Kit.EntranceBay = Design.EntranceBay;
    return true;
}
