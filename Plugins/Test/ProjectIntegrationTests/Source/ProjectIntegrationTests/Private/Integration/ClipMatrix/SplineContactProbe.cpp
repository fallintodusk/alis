// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "SplineContactProbe.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Spatial/FastWinding.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/BodySetup.h"
#include "Util/SizedDisjointSet.h"
#include "UObject/UObjectIterator.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "MeshAdapter.h"
#include "Misc/AutomationTest.h"
#include "ContactSurface.h"
#include "SplineContactGeometry.h"
#include "NativeLegReplay.h"
#include "Spatial/MeshAABBTree3.h"
#include "StaticMeshResources.h"

namespace ClipMatrixHelpers
{
bool FContactTriangles::Spline(USplineMeshComponent& Mesh)
{
	auto* Render = Mesh.GetStaticMesh() ? Mesh.GetStaticMesh()->GetRenderData() : nullptr;
	if (!Render || Render->LODResources.IsEmpty()) return false;
	const auto& Lod = Render->LODResources[0];
	const auto& Buffer = Lod.VertexBuffers.PositionVertexBuffer;
	if (!Buffer.GetVertexData()) return false;
	const int32 Axis = int32(Mesh.GetForwardAxis());
	for (uint32 I = 0; I < Buffer.GetNumVertices(); ++I)
	{
		FVector P(Buffer.VertexPosition(I));
		const auto Slice = Mesh.CalcSliceTransform(P[Axis]);
		P[Axis] = 0.;
		Vertices.Add(Mesh.GetComponentTransform().TransformPosition(Slice.TransformPosition(P)));
	}
	auto Indices = Lod.IndexBuffer.GetArrayView();
	for (int32 I = 0; I + 2 < Indices.Num(); I += 3)
	{
		const int32 A = Indices[I], B = Indices[I+1], C = Indices[I+2];
		if (!Vertices.IsValidIndex(A) || !Vertices.IsValidIndex(B) || !Vertices.IsValidIndex(C)) return false;
		if (A != B && B != C && C != A) Triangles.Emplace(A, B, C);
	}
	return !Triangles.IsEmpty();
}

namespace
{
using namespace UE::Geometry;

struct FResult
{
	ERelation State = ERelation::Unknown;
	int32 Segments = 0;
	TArray<int32> Faces;
	TArray<FVector> Crossings;
};

struct FSurfaceIndex
{
	FTriangleMeshAdapterd Adapter;
	TMeshAABBTree3<FTriangleMeshAdapterd> Tree;
	TUniquePtr<TFastWindingTree<FTriangleMeshAdapterd>> Winding;
	FBox Bounds = FBox(ForceInit);

	explicit FSurfaceIndex(FContactTriangles& Surface)
		: Adapter(GetArrayMesh(Surface.Vertices, Surface.Triangles)), Tree(&Adapter)
	{
		for (const auto& Tri : Surface.Triangles)
			for (int32 Id : {Tri.X, Tri.Y, Tri.Z}) Bounds += Surface.Vertices[Id];
	}
};

// With no triangle intersections a connected island is on one side of a
// closed surface. Test one vertex per island, including disconnected trim.
bool Encloses(FSurfaceIndex& Outer, const FContactTriangles& Inner)
{
	FSizedDisjointSet Sets(Inner.Vertices.Num());
	for (const auto& Tri : Inner.Triangles)
	{
		Sets.Union(Tri.X, Tri.Y);
		Sets.Union(Tri.X, Tri.Z);
	}

	TBitArray<> Seen(false, Inner.Vertices.Num());
	for (const auto& Tri : Inner.Triangles)
	{
		const int32 Key = Sets.Find(Tri.X);
		if (Seen[Key]) continue;
		Seen[Key] = true;
		const FVector P = Inner.Vertices[Key];
		if (!Outer.Bounds.IsInside(P)) continue;
		if (!Outer.Winding) Outer.Winding = MakeUnique<TFastWindingTree<FTriangleMeshAdapterd>>(&Outer.Tree);
		if (FMath::Abs(Outer.Winding->FastWindingNumber(P)) > .5) return true;
	}
	return false;
}

FResult CompareIndexed(FContactTriangles& Body, FContactTriangles& Rail, FSurfaceIndex& Skin, FSurfaceIndex& Obstacle)
{
	FResult Result;
	if (!Skin.Bounds.Intersect(Obstacle.Bounds)) { Result.State = ERelation::Separate; return Result; }
	const auto Hits = Skin.Tree.FindAllIntersections(Obstacle.Tree);
	Result.Segments = Hits.Segments.Num();
	for (const auto& Segment : Hits.Segments)
	{
		Result.Faces.Add(Segment.TriangleID[0]);
		Result.Crossings.Add((Segment.Point[0] + Segment.Point[1]) * .5);
	}
	if (Result.Segments) Result.State = ERelation::Crossing;
	else if (!Hits.Points.IsEmpty() || !Hits.Polygons.IsEmpty()) Result.State = ERelation::Touch;
	else if (Encloses(Obstacle, Body) || Encloses(Skin, Rail)) Result.State = ERelation::Enclosed;
	else Result.State = ERelation::Separate;
	return Result;
}
}

ERelation CompareSurfaces(FContactTriangles& Body, FContactTriangles& Rail)
{
	if (Body.Triangles.IsEmpty() || Rail.Triangles.IsEmpty()) return ERelation::Unknown;
	FSurfaceIndex Skin(Body), Obstacle(Rail);
	return CompareIndexed(Body, Rail, Skin, Obstacle).State;
}

struct FSplineContactProbe::FData
{
	struct FSample
	{
		uint64 Frame;
		FName Phase;
		bool Rejected[2];
		TArray<int32> Obstacles;
		FSceneKneeTargets Targets[2];
	};
	struct FRail
	{
		TWeakObjectPtr<USplineMeshComponent> Mesh;
		FTransform Transform;
		FContactTriangles Geometry;
	};
	TArray<FSample> Samples;
	TArray<FRail> Rails;
	TArray<TWeakObjectPtr<USplineMeshComponent>> Candidates;
	FContactSurface Skins[2];
	TWeakObjectPtr<USkeletalMeshComponent> Bodies[2];
	FName Current;
	int32 Frames = 0;
	int32 Visited = 0;
	bool bValid = true;
};

void FSplineContactProbe::Capture(uint64 Frame, FName Phase, USkeletalMeshComponent& Body,
	USkeletalMeshComponent& Owner, bool bWorldRejected, bool bOwnerRejected)
{
	auto* World = Body.GetWorld();
	if (!World->GetMapName().Contains(TEXT("City17"))) return;
	if (!Data)
	{
		Data = MakeShared<FData>();
		Data->Bodies[0] = &Body;
		Data->Bodies[1] = &Owner;
	}
	auto& D = *Data;
	++D.Frames;
	if (D.Bodies[0].Get() != &Body || D.Bodies[1].Get() != &Owner) D.bValid = false;
	if (D.Current != Phase)
	{
		D.Current = Phase;
		D.Candidates.Reset();
		// Select the visual fixture independently of collision and solver hits.
		for (TObjectIterator<USplineMeshComponent> It; It; ++It)
		{
			if (It->GetWorld() == World && It->IsRegistered() && It->IsVisible() && It->GetStaticMesh()
				&& It->GetStaticMesh()->GetFName() == TEXT("SM_Rail_Steel_Green")) D.Candidates.Add(*It);
		}
	}
	FData::FSample Sample{ Frame, Phase, {bWorldRejected, bOwnerRejected}, {}, {} };
	const FBox Bounds = Body.Bounds.GetBox() + Owner.Bounds.GetBox();
	for (auto Candidate : D.Candidates)
	{
		auto* Mesh = Candidate.Get();
		if (!Mesh || !Mesh->IsRegistered()) { D.bValid = false; continue; }
		if (!Bounds.Intersect(Mesh->Bounds.GetBox())) continue;
		int32 Index = D.Rails.IndexOfByPredicate([&](const auto& Rail) { return Rail.Mesh == Candidate; });
		if (Index == INDEX_NONE)
		{
			Index = D.Rails.AddDefaulted();
			auto& Rail = D.Rails[Index];
			Rail.Mesh = Mesh;
			Rail.Transform = Mesh->GetComponentTransform();
			if (!Rail.Geometry.Spline(*Mesh)) D.bValid = false;
		}
		if (!D.Rails[Index].Transform.Equals(Mesh->GetComponentTransform())) D.bValid = false;
		Sample.Obstacles.Add(Index);
	}
	if (Sample.Obstacles.IsEmpty()) return;
	++D.Visited;
	if (!D.Skins[0].Capture(Body, nullptr, nullptr) || !D.Skins[1].Capture(Owner, nullptr, nullptr)
		|| !Sample.Targets[0].Capture(Body) || !Sample.Targets[1].Capture(Owner))
	{
		D.bValid = false;
		return;
	}
	D.Samples.Add(MoveTemp(Sample));
}

bool FSplineContactProbe::Verify(FAutomationTestBase& Test)
{
	if (!Data) return true;
	auto& D = *Data;
	if (!D.bValid || D.Samples.IsEmpty() || D.Visited != D.Samples.Num())
	{
		Test.AddError(TEXT("City17 rail surface unverified: unavailable rail, geometry or pose"));
		return false;
	}
	TArray<TUniquePtr<FSurfaceIndex>> Obstacles;
	for (auto& Rail : D.Rails)
	{
		Obstacles.Add(MakeUnique<FSurfaceIndex>(Rail.Geometry));
		if (auto* Spline = Rail.Mesh.Get())
		{
			auto* Setup = Spline->GetBodySetup();
			Test.AddInfo(FString::Printf(TEXT("Rail %s Pawn=%d trace=%d simple=%d triangles=%d"),
				*Spline->GetName(), int32(Spline->GetCollisionResponseToChannel(ECC_Pawn)),
				Setup ? int32(Setup->GetCollisionTraceFlag()) : -1,
				Setup ? Setup->AggGeom.GetElementCount() : -1, Rail.Geometry.Triangles.Num()));
		}
	}
	int32 Failed = 0, Unknown = 0;
	for (int32 Role = 0; Role < 2; ++Role)
	{
		auto* Mesh = D.Bodies[Role].Get();
		const TCHAR* Name = Role ? TEXT("LocalBody") : TEXT("WorldBody");
		auto& Frames = D.Skins[Role].Frames;
		if (!Mesh || Frames.Num() != D.Visited) return false;
		const auto* Asset = Mesh->GetPhysicsAsset();
		Test.AddInfo(FString::Printf(TEXT("Contact calibration %s physics=%s bodies=%d calf=%d hand=%d"),
			Name, *GetNameSafe(Asset), Asset ? Asset->SkeletalBodySetups.Num() : 0,
			Asset ? Asset->FindBodyIndex(TEXT("calf_l")) : -1, Asset ? Asset->FindBodyIndex(TEXT("hand_r")) : -1));
		TSet<FName> Logged;
		int32 Rejected = 0, Missed = 0;
		int32 TargetFrames = 0, Starts = 0, Before = 0, Cleared = 0, Introduced = 0, NoGoal = 0;
		double PeakFoot = 0., PeakLength = 0., PeakHeel = 0., PeakToe = 0.;
		const int32 Feet[] = { Mesh->GetBoneIndex(TEXT("foot_l")), Mesh->GetBoneIndex(TEXT("ball_l")),
			Mesh->GetBoneIndex(TEXT("foot_r")), Mesh->GetBoneIndex(TEXT("ball_r")) };
		FContactSurface::FTopology Topology;
		FContactTriangles Surface;
		const auto& Bones = Topology.DominantBones;
		for (int32 I = 0; I < D.Visited; ++I)
		{
			const auto& Sample = D.Samples[I];
			Rejected += Sample.Rejected[Role];
			const bool bNewLod = Topology.Lod != Frames[I].Lod;
			if (!FContactSurface::ReadTriangles(*Mesh, Frames[I], Surface.Vertices, Topology))
			{
				++Unknown;
				continue;
			}
			if (bNewLod) Surface.Triangles = Topology.Triangles;
			if (Surface.Triangles.IsEmpty()) { ++Unknown; continue; }
			FSurfaceIndex Skin(Surface);
			// Replays change only the transforms. Compare identical vertices at the captured LOD.
			auto Reskin = [&](FContactSurface::FFrame& Candidate, FContactTriangles& Revised, double (&Drift)[4])
			{
				if (Candidate.Lod != Topology.Lod ||
					!FContactSurface::ReadTriangles(*Mesh, Candidate, Revised.Vertices, Topology)) return false;
				Revised.Triangles = Topology.Triangles;
				for (int32 V = 0; V < Bones.Num(); ++V)
					for (int32 J = 0; J < 4; ++J)
						if (Feet[J] != INDEX_NONE && Bones[V] == Feet[J])
							Drift[J] = FMath::Max(Drift[J], FVector::Distance(Surface.Vertices[V], Revised.Vertices[V]));
				for (double Value : Drift) if (Value < 0. || !FMath::IsFinite(Value)) return false;
				return true;
			};
			const auto& Targets = Sample.Targets[Role];
			Starts += Targets.BlockedStarts;
			const bool bHasTarget = Targets.Pole[0].IsSet() || Targets.Pole[1].IsSet();
			FContactTriangles RevisedScene;
			TUniquePtr<FSurfaceIndex> SceneSkin;
			if (bHasTarget)
			{
				++TargetFrames;
				auto Candidate = Frames[I];
				for (int32 Side : {0, 1})
				{
					if (!Targets.Pole[Side].IsSet()) continue;
					FNativeLegReplay Replay;
					if (!Replay.SolvePole(*Mesh, Candidate, Side, Targets.Pole[Side].GetValue())) return false;
					PeakFoot = FMath::Max(PeakFoot, Replay.FootDrift);
					PeakLength = FMath::Max(PeakLength, Replay.LengthError);
				}
				double Motion[] = {-1., -1., -1., -1.};
				if (!Reskin(Candidate, RevisedScene, Motion)) return false;
				SceneSkin = MakeUnique<FSurfaceIndex>(RevisedScene);
				PeakHeel = FMath::Max3(PeakHeel, Motion[0], Motion[2]);
				PeakToe = FMath::Max3(PeakToe, Motion[1], Motion[3]);
			}
			for (int32 Index : Sample.Obstacles)
			{
				auto& Rail = D.Rails[Index];
				const auto Result = CompareIndexed(Surface, Rail.Geometry, Skin, *Obstacles[Index]);
				const auto RevisedState = SceneSkin ?
					CompareIndexed(RevisedScene, Rail.Geometry, *SceneSkin, *Obstacles[Index]).State : Result.State;
				if (SceneSkin && (RevisedState == ERelation::Touch || RevisedState == ERelation::Unknown)) ++Unknown;
				if (Result.State == ERelation::Separate)
				{
					if (RevisedState == ERelation::Enclosed || RevisedState == ERelation::Crossing) ++Introduced;
					continue;
				}
				if (Result.State == ERelation::Touch || Result.State == ERelation::Unknown)
				{
					++Unknown;
					continue;
				}
				++Before;
				if (!bHasTarget) ++NoGoal;
				if (RevisedState == ERelation::Separate) ++Cleared;
				++Failed;
				if (!Sample.Rejected[Role]) ++Missed;
				if (Logged.Contains(Sample.Phase)) continue;
				Logged.Add(Sample.Phase);
				if (Result.State == ERelation::Crossing && (Sample.Phase == TEXT("LowMove") || Sample.Phase == TEXT("Recover")))
				{
					using EMode = FNativeLegReplay::EMode;
					for (auto Mode : { EMode::TwoBone, EMode::Pinned, EMode::PrePull, EMode::Guided })
					{
						const TCHAR* Method = Mode == EMode::TwoBone ? TEXT("TwoBone") :
							Mode == EMode::Pinned ? TEXT("Pinned") : Mode == EMode::Guided ? TEXT("Guided") : TEXT("PrePull");
						auto Candidate = Frames[I];
						FNativeLegReplay Replay;
						FContactTriangles Revised;
						double Drift[] = {-1., -1., -1., -1.};
						if (!Replay.Solve(*Mesh, Candidate, Result.Crossings, Mode) ||
							!Reskin(Candidate, Revised, Drift))
						{
							++Unknown;
							Test.AddError(FString::Printf(TEXT("Missing %s replay frame=%llu %s"), Method, Sample.Frame, Name));
							continue;
						}
						FSurfaceIndex NewSkin(Revised);
						int32 Remaining = 0, Segments = 0;
						for (int32 Other : Sample.Obstacles)
						{
							const auto After = CompareIndexed(Revised, D.Rails[Other].Geometry, NewSkin, *Obstacles[Other]);
							if (After.State != ERelation::Separate) ++Remaining;
							Segments += After.Segments;
						}
						Test.AddInfo(FString::Printf(TEXT("RailReplay %s frame=%llu %s %s joint=%s remaining=%d segments=%d kneeError=%.3f reachableError=%.3f footDrift=%.3f footDeg=%.3f heelL=%.3f toeL=%.3f heelR=%.3f toeR=%.3f pelvisDrift=%.3f lengthError=%.4f"),
							*Sample.Phase.ToString(), Sample.Frame, Name, Method, *Replay.Knee.ToString(), Remaining,
							Segments, Replay.KneeError, Replay.TargetError, Replay.FootDrift, Replay.FootAngle,
							Drift[0], Drift[1], Drift[2], Drift[3], Replay.PelvisDrift, Replay.LengthError));
					}
				}
				TArray<FString> Influences;
				for (int32 Face : Result.Faces)
				{
					const FIntVector& Tri = Surface.Triangles[Face];
					for (int32 V : {Tri.X, Tri.Y, Tri.Z}) Influences.AddUnique(Mesh->GetBoneName(Bones[V]).ToString());
				}
				// A positive distance proves the visible crossing lies outside the
				// simple collider. Zero alone cannot prove the shapes agree.
				float Outside = -1.f;
				if (const auto* Component = Rail.Mesh.Get())
				{
					FVector Nearest;
					for (const FVector& Point : Result.Crossings)
						Outside = FMath::Max(Outside, Component->GetClosestPointOnCollision(Point, Nearest));
				}
				Test.AddError(FString::Printf(TEXT("SplineContact %s frame=%llu %s rejected=%d lod=%d component=%s segments=%d enclosed=%d outsideSimpleCm=%.3f bones=%s"),
					*Sample.Phase.ToString(), Sample.Frame, Name, Sample.Rejected[Role], Frames[I].Lod,
					*GetNameSafe(Rail.Mesh.Get()), Result.Segments, Result.State == ERelation::Enclosed, Outside, *FString::Join(Influences, TEXT(","))));
			}
		}
		Test.AddInfo(FString::Printf(TEXT("SceneKneeReplay %s near=%d targetFrames=%d blockedStarts=%d crossingPairs=%d noGoalPairs=%d clearedPairs=%d introducedPairs=%d ankle=%.4f length=%.4f heel=%.3f toe=%.3f"),
			Name, D.Visited, TargetFrames, Starts, Before, NoGoal, Cleared, Introduced, PeakFoot, PeakLength, PeakHeel, PeakToe));
		Test.AddInfo(FString::Printf(TEXT("SplineCoverage %s samples=%d near=%d rejected=%d missedPairs=%d affectedPhases=%d"),
			Name, D.Frames, D.Visited, Rejected, Missed, Logged.Num()));
	}
	if (Unknown) Test.AddError(FString::Printf(TEXT("Unverified rail observations: %d"), Unknown));
	return !Failed && !Unknown;
}
}

#endif
