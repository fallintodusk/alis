// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "CoreMinimal.h"

struct FProjectMaterialSurfaceDependency;
struct FProjectMaterialTerrainLayoutContract;

enum class EProjectMaterialSurfaceArtifactKind : uint8
{
	Parent,
	Instance
};

enum class EProjectMaterialProjectionFrame : uint8
{
	WorldMetricTriplanar2D,
	WorldMetricXY2D,
	ObjectMetricTriplanar2D,
	UVUnitMeter
};

struct FProjectMaterialSurfaceRecipe
{
	FString SourcePath;
	FString RelativeFolder;
	FString MaterialId;
	EProjectMaterialSurfaceArtifactKind ArtifactKind = EProjectMaterialSurfaceArtifactKind::Parent;
	FString BindingId;
	FString Family;
	FString Archetype;
	FString CompilerVersion;
	FString ParentObjectPath;
	bool bInstancedStaticMeshes = false;
	EProjectMaterialProjectionFrame ProjectionFrame = EProjectMaterialProjectionFrame::WorldMetricTriplanar2D;
	FString PatternId;
	TArray<FName> SemanticBindings;
	TMap<FName, double> Scalars;
	TMap<FName, FLinearColor> Vectors;
	FString NormalizedSemantics;
	FString RecipeSha256;
	FString RecipeSourceSha256;
};

class PROJECTMATERIALEDITOR_API FProjectMaterialSurfaceRecipeContract final
{
public:
	static bool Parse(
		const FString& Json,
		const FString& SourcePath,
		const FString& RecipeRoot,
		FProjectMaterialSurfaceRecipe& OutRecipe,
		FString& OutError);

	static bool ResolveOutputIdentity(
		const FProjectMaterialSurfaceRecipe& Recipe,
		const FString& OutputPackageRoot,
		FString& OutPackageName,
		FString& OutObjectPath,
		FString& OutError);

	static FString ComputeArtifactSemanticIdentity(
		const FProjectMaterialSurfaceRecipe& Recipe,
		const FString& OutputObjectPath,
		const FProjectMaterialSurfaceDependency& Pattern,
		const FString& ParentPackageSha256,
		const FProjectMaterialTerrainLayoutContract* TerrainLayout);

	static FString GetEngineCompatibilityIdentity();
	static bool IsTerrainArchetype(const FString& Archetype);
	static bool IsMetricHeightArchetype(const FString& Archetype);
	static bool RequiresDirectNaniteUsage(const FString& Archetype);
};
