// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonValue.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;
class FSkinWeightVertexBuffer;
class FAutomationTestBase;

namespace ClipMatrixHelpers
{
// The fixture approaches the negative X or Y face of an oriented cube.
struct FContactFace
{
	FTransform Transform = FTransform::Identity;
	FVector Min = FVector::ZeroVector, Max = FVector::ZeroVector;
	int32 Axis = INDEX_NONE;

	bool Project(const FVector& Point, double& Gap) const;
};

bool SurfaceClear(double Gap);

struct FContactSurface
{
	struct FTopology
	{
		int32 Lod = INDEX_NONE;
		TArray<FIntVector> Triangles;
		TArray<int32> DominantBones;
	};

	struct FFrame
	{
		FTransform World;
		TArray<FMatrix44f> Matrices;
		const FSkinWeightVertexBuffer* Weights = nullptr;
		int32 Lod = INDEX_NONE;
		FContactFace Faces[2];
	};
	TArray<FFrame> Frames;

	// Keep CPU skinning out of the movement and contact timing loop.
	bool Capture(USkeletalMeshComponent& Mesh, UStaticMeshComponent* Front, UStaticMeshComponent* Side);
	static bool ReadTriangles(USkeletalMeshComponent& Mesh, FFrame& Frame, TArray<FVector>& Positions, FTopology& Topology);
	bool Measure(USkeletalMeshComponent& Mesh, const FString& Role,
		const TArray<TSharedPtr<FJsonValue>>& Samples, FAutomationTestBase& Test);
};
}
