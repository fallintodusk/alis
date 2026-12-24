// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "CoreMinimal.h"

class USplineMeshComponent;

namespace ClipMatrixHelpers
{
struct FContactTriangles
{
	TArray<FVector> Vertices;
	TArray<FIntVector> Triangles;

	bool Spline(USplineMeshComponent& Mesh);
};

enum class ERelation { Unknown, Separate, Crossing, Enclosed, Touch };

ERelation CompareSurfaces(FContactTriangles& Body, FContactTriangles& Rail);
}
