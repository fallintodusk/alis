// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "ContactSurface.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"

namespace ClipMatrixHelpers
{
bool FContactFace::Project(const FVector& Point, double& Gap) const
{
	if (Axis == INDEX_NONE) return false;
	const FVector Local = Transform.InverseTransformPosition(Point);
	const int32 Across = 1 - Axis;
	if (Local[Across] < Min[Across] || Local[Across] > Max[Across] || Local.Z < Min.Z || Local.Z > Max.Z)
		return false;
	Gap = (Min[Axis] - Local[Axis]) * Transform.GetScale3D()[Axis];
	return true;
}

bool FContactSurface::Capture(USkeletalMeshComponent& Mesh, UStaticMeshComponent* Front, UStaticMeshComponent* Side)
{
	auto& Frame = Frames.AddDefaulted_GetRef();
	Frame.World = Mesh.GetComponentTransform();
	Frame.Lod = Mesh.GetPredictedLODLevel();
	const auto* Render = Mesh.GetSkeletalMeshRenderData();
	if (!Render || !Render->LODRenderData.IsValidIndex(Frame.Lod) || !Frame.World.IsValid()) return false;
	Frame.Weights = Mesh.GetSkinWeightBuffer(Frame.Lod);
	Mesh.GetCurrentRefToLocalMatrices(Frame.Matrices, Frame.Lod);
	for (auto* Blocker : { Front, Side })
	{
		if (!Blocker) continue;
		const int32 Axis = Blocker == Front ? 0 : 1;
		auto& Face = Frame.Faces[Axis];
		Face.Axis = Axis;
		Face.Transform = Blocker->GetComponentTransform();
		Blocker->GetLocalBounds(Face.Min, Face.Max);
		if (!Face.Transform.IsValid() || Face.Transform.GetScale3D().GetMin() <= 0 ||
			(Face.Max - Face.Min).GetMin() <= 0) return false;
	}
	return Frame.Weights && !Frame.Matrices.IsEmpty();
}

namespace
{
struct FSkinVertex
{
	int32 Index, Bone;
	bool bArm;
};

// Use only referenced vertices of visible sections. Any positive arm influence
// includes the vertex in the sleeve/hand subset, including blended seams.
bool ClassifyVertices(USkeletalMeshComponent& Mesh, const FContactSurface::FFrame& Frame,
	const FSkeletalMeshLODRenderData& Lod, TArray<FSkinVertex>& Out, TArray<FIntVector>* Triangles = nullptr)
{
	const auto& Weights = *Frame.Weights;
	if (!Lod.MultiSizeIndexContainer.IsIndexBufferValid() || !Lod.StaticVertexBuffers.PositionVertexBuffer.GetVertexData()
		|| !Weights.GetDataVertexBuffer()->GetWeightData() || Weights.GetNumVertices() != Lod.GetNumVertices()) return false;
	const auto* Indices = Lod.MultiSizeIndexContainer.GetIndexBuffer();
	if (!Indices->GetResourceDataSize()) return false;
	const auto& Skeleton = Mesh.GetSkeletalMeshAsset()->GetRefSkeleton();
	const int32 Left = Mesh.GetBoneIndex(TEXT("upperarm_l")), Right = Mesh.GetBoneIndex(TEXT("upperarm_r"));
	if (Left == INDEX_NONE || Right == INDEX_NONE) return false;
	TBitArray<> ArmBones(false, Skeleton.GetNum());
	for (int32 Bone = 0; Bone < Skeleton.GetNum(); ++Bone)
		ArmBones[Bone] = Bone == Left || Bone == Right || Skeleton.BoneIsChildOf(Bone, Left) || Skeleton.BoneIsChildOf(Bone, Right);

	Out.Reset();
	TBitArray<> Seen(false, Lod.GetNumVertices());
	for (const auto& Section : Lod.RenderSections)
	{
		if (!Section.IsValid() || !Mesh.IsMaterialSectionShown(Section.MaterialIndex, Frame.Lod)) continue;
		if (Section.HasClothingData() || Section.BaseIndex + 3 * Section.NumTriangles > uint32(Indices->Num())) return false;
		for (uint32 I = 0; I < Section.NumTriangles * 3; ++I)
		{
			const int32 Vertex = Indices->Get(Section.BaseIndex + I);
			if (!Seen.IsValidIndex(Vertex)) return false;
			if (Triangles && I % 3 == 2)
			{
				const int32 A = Indices->Get(Section.BaseIndex + I - 2);
				const int32 B = Indices->Get(Section.BaseIndex + I - 1);
				if (A != B && B != Vertex && A != Vertex) Triangles->Emplace(A, B, Vertex);
			}
			if (Seen[Vertex]) continue;
			Seen[Vertex] = true;
			FSkinVertex Entry{ Vertex, INDEX_NONE, false };
			uint16 Highest = 0;
			for (uint32 Slot = 0; Slot < Weights.GetMaxBoneInfluences(); ++Slot)
			{
				const uint16 Weight = Weights.GetBoneWeight(Vertex, Slot);
				if (!Weight) continue;
				const int32 MapIndex = Weights.GetBoneIndex(Vertex, Slot);
				if (!Section.BoneMap.IsValidIndex(MapIndex)) return false;
				const int32 Bone = Section.BoneMap[MapIndex];
				if (!ArmBones.IsValidIndex(Bone) || !Frame.Matrices.IsValidIndex(Bone)) return false;
				if (ArmBones[Bone]) Entry.bArm = true;
				if (Weight > Highest)
				{
					Highest = Weight;
					Entry.Bone = Bone;
				}
			}
			if (!Highest) return false;
			Out.Add(Entry);
		}
	}
	return !Out.IsEmpty();
}

struct FSurfaceGap
{
	int32 Count = 0, ArmCount = 0;
	double Min = MAX_dbl, ArmMin = MAX_dbl;
	FSkinVertex Worst{};

	void Add(const FSkinVertex& Vertex, double Gap)
	{
		++Count;
		if (Gap < Min)
		{
			Min = Gap;
			Worst = Vertex;
		}
		if (Vertex.bArm)
		{
			++ArmCount;
			ArmMin = FMath::Min(ArmMin, Gap);
		}
	}
};
}

// 0.1 mm covers float skinning roundoff at character scale. No garment radius
// is added because the sampled vertices already describe the outer surface.
bool SurfaceClear(double Gap) { return FMath::IsFinite(Gap) && Gap >= -.01; }

// Reuse the visible index and weight mapping only within one mesh capture.
// Each frame still requires its own reference matrices and UE skinning.
bool FContactSurface::ReadTriangles(USkeletalMeshComponent& Mesh, FFrame& Frame, TArray<FVector>& Positions,
	FTopology& Topology)
{
	const auto* Render = Mesh.GetSkeletalMeshRenderData();
	if (!Render || !Render->LODRenderData.IsValidIndex(Frame.Lod) || !Frame.Weights ||
		Frame.Weights != Mesh.GetSkinWeightBuffer(Frame.Lod) || Frame.Matrices.IsEmpty()) return false;
	const auto& Lod = Render->LODRenderData[Frame.Lod];
	if (Topology.Lod != Frame.Lod)
	{
		TArray<FSkinVertex> Vertices;
		Topology.Triangles.Reset();
		if (!ClassifyVertices(Mesh, Frame, Lod, Vertices, &Topology.Triangles) || Topology.Triangles.IsEmpty()) return false;
		Topology.DominantBones.Init(INDEX_NONE, Lod.GetNumVertices());
		for (const auto& Vertex : Vertices) Topology.DominantBones[Vertex.Index] = Vertex.Bone;
		Topology.Lod = Frame.Lod;
	}
	TArray<FVector3f> Points;
	USkinnedMeshComponent::ComputeSkinnedPositions(&Mesh, Points, Frame.Matrices, Lod, *Frame.Weights);
	if (Points.Num() != Topology.DominantBones.Num()) return false;
	Positions.SetNumZeroed(Points.Num());
	for (int32 I = 0; I < Points.Num(); ++I)
	{
		if (Topology.DominantBones[I] == INDEX_NONE) continue;
		Positions[I] = Frame.World.TransformPosition(FVector(Points[I]));
		if (Positions[I].ContainsNaN()) return false;
	}
	return true;
}

bool FContactSurface::Measure(USkeletalMeshComponent& Mesh, const FString& Role,
	const TArray<TSharedPtr<FJsonValue>>& Samples, FAutomationTestBase& Test)
{
	auto* Render = Mesh.GetSkeletalMeshRenderData();
	if (!Render || Frames.IsEmpty() || Samples.Num() != Frames.Num()) return false;
	TArray<FSkinVertex> Vertices;
	TArray<FVector3f> Positions;
	int32 LastLod = INDEX_NONE;
	double Deepest = 0;
	FString Failure;
	for (int32 Index = 0; Index < Frames.Num(); ++Index)
	{
		auto& Frame = Frames[Index];
		if (!Render->LODRenderData.IsValidIndex(Frame.Lod) || Frame.Matrices.IsEmpty()
			|| !Frame.Weights || Frame.Weights != Mesh.GetSkinWeightBuffer(Frame.Lod)) return false;
		const auto& Lod = Render->LODRenderData[Frame.Lod];
		if (Frame.Lod != LastLod && !ClassifyVertices(Mesh, Frame, Lod, Vertices)) return false;
		LastLod = Frame.Lod;
		USkinnedMeshComponent::ComputeSkinnedPositions(&Mesh, Positions, Frame.Matrices, Lod, *Frame.Weights);
		if (Positions.Num() != int32(Lod.GetNumVertices())) return false;
		FSurfaceGap Gaps[2];
		int32 Arms = 0;
		for (const auto& Vertex : Vertices)
		{
			const FVector Point = Frame.World.TransformPosition(FVector(Positions[Vertex.Index]));
			if (Point.ContainsNaN()) return false;
			if (Vertex.bArm) ++Arms;
			for (int32 Axis : { 0, 1 })
			{
				double Gap;
				if (Frame.Faces[Axis].Project(Point, Gap)) Gaps[Axis].Add(Vertex, Gap);
			}
		}
		auto& Row = *Samples[Index]->AsObject();
		Row.SetNumberField(Role + TEXT("skinVertices"), Vertices.Num());
		Row.SetNumberField(Role + TEXT("armVertices"), Arms);
		Row.SetNumberField(Role + TEXT("skinLOD"), Frame.Lod);
		for (int32 Axis : { 0, 1 })
		{
			if (Frame.Faces[Axis].Axis == INDEX_NONE) continue;
			const auto& Gap = Gaps[Axis];
			if (!Gap.Count || !Gap.ArmCount) return false;
			const FString Key = Axis ? TEXT("side_") + Role : Role;
			const FString Bone = Mesh.GetBoneName(Gap.Worst.Bone).ToString();
			Row.SetNumberField(Key + TEXT("skinProjected"), Gap.Count);
			Row.SetNumberField(Key + TEXT("armProjected"), Gap.ArmCount);
			Row.SetNumberField(Key + TEXT("skinClearance"), Gap.Min);
			Row.SetNumberField(Key + TEXT("armClearance"), Gap.ArmMin);
			Row.SetStringField(Key + TEXT("skinBone"), Bone);
			Row.SetNumberField(Key + TEXT("skinVertex"), Gap.Worst.Index);
			if (!SurfaceClear(Gap.Min) && Gap.Min < Deepest)
			{
				Deepest = Gap.Min;
				Failure = FString::Printf(TEXT("Surface crossing %s frame=%.0f vertex=%d bone=%s skin=%.4f arm=%.4f cm"),
					*Key, Row.GetNumberField(TEXT("frame")), Gap.Worst.Index, *Bone, Gap.Min, Gap.ArmMin);
			}
		}
	}
	if (!Failure.IsEmpty()) Test.AddError(Failure);
	return true;
}
}
