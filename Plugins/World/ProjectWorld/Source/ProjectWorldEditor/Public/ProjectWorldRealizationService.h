// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "CoreMinimal.h"

struct FProjectWorldCanonicalBundle;

enum class EProjectWorldRealizationMode : uint8
{
	Validate,
	Apply,
	Delete
};

struct FProjectWorldRealizationRequest
{
	FString CompileResultPath;
	FString PresentationProfilePath;
	FString RuntimeProfilePath;
	FString AuthoredOverlayProfilePath;
	FString RealizationProfilePath;
	FString TransientRealizationProfileRoot;
	FString LayerDirtyInputPath;
	TArray<FString> ExecutionLayerIds;
	FString MapPackagePath;
	FString ResultPath;
	EProjectWorldRealizationMode Mode = EProjectWorldRealizationMode::Validate;
	bool bFirstLayerApply = false;
	bool bMaterialReferencesOnly = false;
	int32 MaxRoadFeatures = 1;
	int32 MaxBuildingFeatures = 4;
};

struct FProjectWorldLayerArtifactInventory
{
	FString Path;
	FString Kind;
	FString Digest;
	FString SemanticHash;
};

struct FProjectWorldLayerInputInventory
{
	FString UnitId;
	FString Hash;
};

struct FProjectWorldPostApplyBuilder
{
	FString InventoryCommandlet;
	TArray<FString> InventoryArguments;
	FString InventorySchema;
	FString BuilderCommandlet;
	TArray<FString> BuilderArguments;
};

struct FProjectWorldLayerInventory
{
	FString LayerId;
	FString ScopeId;
	FString NormalizedLayerContractHash;
	FString GeneratorId;
	int32 GeneratorVersion = 0;
	FString GeneratorFingerprint;
	FString ArtifactRoot;
	TArray<FProjectWorldLayerInputInventory> CanonicalInputs;
	TArray<FProjectWorldLayerInputInventory> DependencyInputs;
	TArray<FString> FinalDirtyUnits;
	TArray<FProjectWorldLayerArtifactInventory> Artifacts;
	TMap<FString, int64> Metrics;
	FName MaterialReferenceRole;
	TArray<FProjectWorldLayerInputInventory> MaterialGeometryInputs;
	TOptional<FProjectWorldPostApplyBuilder> PostApplyBuilder;
	TOptional<TArray<FString>> PriorBuilderArtifactPaths;
};

struct FProjectWorldAuthoredAnchorEvidence
{
	FString OverlayId;
	FString AuthoredPackage;
	FVector WorldLocation = FVector::ZeroVector;
	FRotator WorldRotation = FRotator::ZeroRotator;
	double DriftMeters = 0.0;
	double HorizontalTotalErrorMeters = 0.0;
	double VerticalTotalErrorMeters = 0.0;
	bool bSurfaceSnapped = false;
	bool bPlaces = false;
};

struct FProjectWorldPresentationMaterialIdentity
{
	FString ObjectPath;
	FString PackageSha256;
	FString SemanticIdentity;
	FString ManifestSha256;
};

struct FProjectWorldRealizationResult
{
	FString Status = TEXT("rejected");
	FString OperationId;
	FString ErrorCode;
	FString Message;
	FString Detail;
	FString InputHash;
	FString CompileResultHash;
	FString PresentationProfileId;
	FString PresentationProfileHash;
	FString TerrainMaterialObjectPath;
	FString TerrainMaterialPackageSha256;
	FString TerrainMaterialSemanticIdentity;
	FString TerrainMaterialManifestSha256;
	TMap<FName,FProjectWorldPresentationMaterialIdentity> PresentationMaterialBindings;
	FString RuntimeProfileId;
	FString RuntimeProfileHash;
	FString RuntimeProfileKind;
	FString RuntimePartitionClass;
	FString RuntimeRouteId;
	FString RuntimeRouteFeatureId;
	FString AuthoredOverlaySetId;
	FString AuthoredOverlaySetHash;
	FString RealizationProfileId;
	FString RealizationProfileHash;
	FString LayerDirtyInputHash;
	FString NanitePolicy;
	FString InstancingPolicy;
	FString HlodPolicy;
	FString WorldDataPluginName;
	FString GridId;
	FString CanonicalCrs;
	FString CoordinateTransform;
	FString MapPackagePath;
	FString SemanticFingerprint;
	double CoordinateRoundTripErrorMeters = 0.0;
	double GeoReferencingPlacementErrorMeters = 0.0;
	double VerticalOriginMeters = 0.0;
	FVector2D LatticeOriginMeters = FVector2D::ZeroVector;
	FVector2D EngineGeoreferenceOriginMeters = FVector2D::ZeroVector;
	FVector2D SampleSpacingMeters = FVector2D::ZeroVector;
	double DurationSeconds = 0.0;
	int64 GeneratedSourceBytes = 0;
	int64 ProceduralMeshBufferBytes = 0;
	int32 VerifiedOutputCount = 0;
	int32 CanonicalCellCount = 0;
	int32 CreatedActorCount = 0;
	int32 UpdatedActorCount = 0;
	int32 RemovedActorCount = 0;
	int32 PreservedActorCount = 0;
	int32 TerrainSectionCount = 0;
	int32 RoadSectionCount = 0;
	TMap<FString, TMap<FString, int64>> ProducerMetrics;
	int64& MutableProducerMetric(const TCHAR* GeneratorId, const TCHAR* Metric)
	{
		return ProducerMetrics.FindOrAdd(GeneratorId).FindOrAdd(Metric);
	}
	int64 GetProducerMetric(const TCHAR* GeneratorId, const TCHAR* Metric) const
	{
		const TMap<FString, int64>* Metrics = ProducerMetrics.Find(GeneratorId);
		return Metrics != nullptr ? Metrics->FindRef(Metric) : 0;
	}
	int32 SelfSavedActorMutationCount = 0;
	int32 BuildingSectionCount = 0;
	int32 PresentationActorCount = 0;
	int32 CaptureViewpointCount = 0;
	int32 GeoReferencingProbePointCount = 0;
	int32 CrossCellRoadExpectedFragmentCount = 0;
	int32 CrossCellRoadRealizedFragmentCount = 0;
	int32 CrossCellRoadSharedBoundaryPointCount = 0;
	int32 GeneratedActorCount = 0;
	int32 SpatiallyLoadedActorCount = 0;
	int32 RuntimeRouteSpatialActorCount = 0;
	int32 RuntimeAlwaysLoadedActorCount = 0;
	int32 ProceduralMeshSectionDrawCallUpperBound = 0;
	int32 HlodProxyActorCount = 0;
	int32 HlodLayerReferenceCount = 0;
	int32 HlodEligibleGeneratedActorCount = 0;
	int32 RuntimeCollisionProbeCount = 0;
	int32 RuntimeCollisionOrientationProbeCount = 0;
	int32 RuntimePartitionCount = 0;
	int32 RuntimeCellSizeMeters = 0;
	int32 RuntimeLoadingRangeMeters = 0;
	int32 AuthoredAnchorResolvedCount = 0;
	int32 AuthoredAnchorRefusedCount = 0;
	int32 AuthoredAnchorPlacedCount = 0;
	int32 AuthoredMaskCount = 0;
	double RuntimeRouteVolumeYawDegrees = 0.0;
	double RuntimeNavigationPathMeters = 0.0;
	double RuntimeP95FrameTimeBudgetMilliseconds = 0.0;
	double AuthoredAnchorMaximumDriftMeters = 0.0;
	FString CrossCellRoadFeatureId;
	bool bWorldPartition = false;
	bool bGeoReferencingProbed = false;
	bool bRuntimeRouteCollisionProbed = false;
	bool bRuntimeRouteCollisionOrientationProbed = false;
	bool bRuntimeNavigationProbed = false;
	bool bRuntimeStreamingPolicyProbed = false;
	bool bRuntimeNanitePolicyProbed = false;
	bool bRuntimeInstancingPolicyProbed = false;
	bool bRuntimeHlodPolicyProbed = false;
	bool bRuntimePartitionIs2D = false;
	bool bRuntimeBlockOnSlowStreaming = false;
	bool bRuntimeStructuralBudgetsPassed = false;
	TArray<FProjectWorldAuthoredAnchorEvidence> AuthoredAnchors;
	TArray<FProjectWorldLayerInventory> LayerInventories;
	TArray<FString> ExecutionLayerIds;

	int32 ExitCode() const;
};

class PROJECTWORLDEDITOR_API FProjectWorldRealizationService final
{
public:
	static int32 Run(
		const FProjectWorldRealizationRequest& Request,
		FProjectWorldRealizationResult& OutResult);

	static bool WriteResult(
		const FProjectWorldRealizationRequest& Request,
		const FProjectWorldRealizationResult& Result);
};
