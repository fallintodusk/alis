#pragma once
#include "ProjectBuildingAssemblyRealization.h"
#include "ProjectWorldBuildingMeshBuilder.h"
#include "ProjectWorldTerrainSurface.h"

namespace ProjectWorldBuildingAssembly
{
    struct FPrepared
    {
        FString FeatureId, TerrainArtifact;
        ProjectBuildingAssembly::FInput Input;
        ProjectBuildingAssembly::FPlan Plan;
        FTransform Transform;
        double SupportMinimum = 0, SupportMaximum = 0, CoveredArea = 0;
        FVector4d Approach = FVector4d(0,0,0,0);
        TArray<FVector2D> Footprint;
        FProjectWorldBuildingMeshBuildResult RemainingMassing;
    };
    enum class EAccessResult { Admitted, KeepMassing, InvalidInput };
    EAccessResult FitEntranceAccess(const FProjectWorldCanonicalBundle& Bundle, const FProjectWorldCanonicalCell& Cell,
        const FProjectWorldAuthoredOverlaySet& Overlays, FPrepared& Fit, FString& Error);
    bool PrepareShell(const FProjectWorldCanonicalBundle& Bundle, const FProjectWorldCanonicalCell& Cell,
        const FProjectWorldAuthoredOverlaySet& Overlays, const FString& FeatureId,
        const ProjectBuildingAssembly::FKit& Kit, FPrepared& Out, FString& Error);
    bool Prepare(const FProjectWorldCanonicalBundle& Bundle,const FProjectWorldCanonicalCell& Cell,
        const FProjectWorldAuthoredOverlaySet& Overlays,const FString& FeatureId,
        const ProjectBuildingAssembly::FKit& Kit,FPrepared& Out,FString& Error);
}
