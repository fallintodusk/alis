// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "StairSurface.h"
#include "Algo/Find.h"
#include "Math/Interval.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Intersection/IntrTriangle3Triangle3.h"

namespace ClipMatrixHelpers
{
// A triangle can cut across a riser with all three corners outside the solid.
// Keep the signed vertical vertex gap separate from this surface intersection.
bool FTread::CrossesSide(const FVector& A, const FVector& B, const FVector& C) const
{
	using namespace UE::Geometry;
	if (FMath::Min3(A.Z, B.Z, C.Z) >= Top() - .01) return false;
	const FVector P = Transform.InverseTransformPosition(A);
	const FVector Q = Transform.InverseTransformPosition(B);
	const FVector R = Transform.InverseTransformPosition(C);
	const FVector Low = P.ComponentMin(Q).ComponentMin(R);
	const FVector High = P.ComponentMax(Q).ComponentMax(R);
	const FVector Margin = FVector(.01) / Transform.GetScale3D();
	const FVector L = Min + Margin, H = Max - Margin;
	if (High.Z <= L.Z || High.X <= L.X || High.Y <= L.Y || Low.X >= H.X || Low.Y >= H.Y) return false;
	const FTriangle3d Triangle(P, Q, R);
	for (int32 Axis : {0, 1})
	{
		for (double Edge : {L[Axis], H[Axis]})
		{
			if (Low[Axis] >= Edge || High[Axis] <= Edge) continue;
			FVector V0 = L, V2 = H;
			V0[Axis] = V2[Axis] = Edge;
			FVector V1 = V0, V3 = V2;
			V1.Z = H.Z;
			V3.Z = L.Z;
			if (FIntrTriangle3Triangle3d(Triangle, FTriangle3d(V0, V1, V2)).Find() ||
				FIntrTriangle3Triangle3d(Triangle, FTriangle3d(V0, V2, V3)).Find()) return true;
		}
	}
	return false;
}

bool FSole::Near() const
{
	return Vertex != INDEX_NONE && FMath::Abs(Gap) <= UCharacterMovementComponent::MAX_FLOOR_DIST;
}

void FSplitTurn::Observe(uint64 Frame, double Dt, double Speed, double Yaw, int32 CurrentLod, bool bCrossing,
	bool bTurn, const FSole (&Feet)[4], const FPlantSignal (&Signal)[2])
{
	if (!Count)
	{
		StartYaw = Yaw;
		Lod = CurrentLod;
		Tread[0] = Feet[0].Tread;
		Tread[1] = Feet[2].Tread;
	}
	bool bValid = (!Count || Last + 1 == Frame) && CurrentLod == Lod && Dt > 0. && FMath::IsFinite(Dt)
		&& FMath::IsFinite(Yaw) && Speed >= 0. && Speed < 1. && !bCrossing;
	for (const FSole& Part : Feet) bValid &= Part.Gap >= -.01;
	if (!bTurn)
	{
		bValid &= !bTurning && Tread[0] != Tread[1] && FMath::IsNearlyZero(FMath::FindDeltaAngleDegrees(StartYaw, Yaw), .1);
		if (HoldCount++) HoldTime += Dt;
	}
	else
	{
		if (bTurning) Time += Dt;
		bTurning = true;
		Turn = FMath::Abs(FMath::FindDeltaAngleDegrees(StartYaw, Yaw));
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const auto& Foot = Signal[Side];
		const auto& Heel = Feet[Side * 2];
		const bool bContact = Heel.Near() || Feet[Side * 2 + 1].Near();
		bValid &= Foot.Available();
		const bool bSlow = Foot.Slow();
		if (!bTurn) bValid &= bSlow && Heel.Near() && Heel.Tread == Tread[Side];

		// PivotAroundBall permits the heel to swing. Measure accumulated
		// motion of the same ball joint only while its sole has support.
		auto& Anchor = Anchors[Side];
		if (!bSlow || !bContact)
		{
			Anchor.bActive = false;
			TurnContact[Side] = false;
			continue;
		}
		if (!Anchor.bActive)
		{
			Anchor = {Foot.Ball, 0., true};
			continue;
		}
		if (bTurn && Time > 0.) TurnContact[Side] = true;
		Anchor.Elapsed += Dt;
		const double Drift = FVector::Dist2D(Foot.Ball, Anchor.Ball);
		PeakDrift = FMath::Max(PeakDrift, Drift);
		bValid &= Drift <= Foot.Threshold * Anchor.Elapsed + .01;
	}
	if (!bValid && !FirstFailure) FirstFailure = Frame;
	Last = Frame;
	++Count;
}

bool FStairSurface::Capture(USkeletalMeshComponent& Mesh, USkeletalMeshComponent& Driver, uint64 Frame,
	const TArray<FTransform>* Pose)
{
	if (!Skin.Capture(Mesh, nullptr, nullptr)) return false;
	if (Pose)
	{
		auto& Matrices = Skin.Frames.Last().Matrices;
		const auto& Inverse = Mesh.GetSkeletalMeshAsset()->GetRefBasesInvMatrix();
		for (int32 Id : Mesh.RequiredBones)
		{
			if (!Matrices.IsValidIndex(Id) || !Pose->IsValidIndex(Id) || !Inverse.IsValidIndex(Id) ||
				!(*Pose)[Id].IsValid()) return false;
			Matrices[Id] = Inverse[Id] * FMatrix44f((*Pose)[Id].ToMatrixWithScale());
		}
	}
	auto BoneWorld = [&](int32 Id)
	{
		return Pose ? (*Pose)[Id] * Mesh.GetComponentTransform() : Mesh.GetBoneTransform(Id);
	};
	auto& Sample = Samples.AddDefaulted_GetRef();
	Sample.Frame = Frame;
	Sample.ActorYaw = Mesh.GetOwner()->GetActorRotation().Yaw;
	Sample.DeltaSeconds = Mesh.GetWorld()->GetDeltaSeconds();
	Sample.DriverPelvis = Driver.GetSocketTransform(TEXT("pelvis"), RTS_Actor).GetLocation();
	const int32 Hip = Driver.GetBoneIndex(TEXT("pelvis"));
	if (Hip == INDEX_NONE || !Driver.RequiredBones.Contains(Hip) || Sample.DriverPelvis.ContainsNaN()) return false;
	Sample.Speed = Mesh.GetOwner()->GetVelocity().Size2D();
	const int32 Pelvis = Mesh.GetBoneIndex(TEXT("pelvis"));
	if (Pelvis == INDEX_NONE || !Mesh.RequiredBones.Contains(Pelvis)) return false;
	Sample.Pelvis = Mesh.GetOwner()->GetActorTransform().InverseTransformPosition(BoneWorld(Pelvis).GetLocation());
	if (Sample.Pelvis.ContainsNaN()) return false;
	for (int32 I = 0; I < 2; ++I)
	{
		const int32 Ball = Mesh.GetBoneIndex(I ? TEXT("ball_r") : TEXT("ball_l"));
		if (Ball == INDEX_NONE || !Mesh.RequiredBones.Contains(Ball) || !BoneWorld(Ball).IsValid()) return false;
		Sample.Plant[I].Ball = BoneWorld(Ball).GetLocation();
		FVector P[3];
		int32 N = 0;
		for (const TCHAR* Name : {TEXT("thigh"), TEXT("calf"), TEXT("foot")})
		{
			const int32 Id = Mesh.GetBoneIndex(FName(*(FString(Name) + (I ? TEXT("_r") : TEXT("_l")))));
			if (Id == INDEX_NONE || !Mesh.RequiredBones.Contains(Id) || !BoneWorld(Id).IsValid()) return false;
			P[N++] = BoneWorld(Id).GetLocation();
		}
		const FVector A = P[1] - P[0], B = P[2] - P[1];
		Sample.Thigh[I] = A.Size();
		Sample.Calf[I] = B.Size();
		if (A.IsNearlyZero() || B.IsNearlyZero()) return false;
		Sample.Angle[I] = FMath::RadiansToDegrees(FMath::Acos(A.GetSafeNormal() | B.GetSafeNormal()));
	}
	return true;
}

bool FStairSurface::Measure(USkeletalMeshComponent& Mesh, const TArray<UStaticMeshComponent*>& Steps,
	const FString& Label, const FString& Root, FAutomationTestBase& Test, bool bSplit, bool bDiagnostic)
{
	if (Steps.IsEmpty() || Samples.IsEmpty() || Samples.Num() != Skin.Frames.Num()) return false;
	TArray<FTread> Treads;
	for (auto* Step : Steps)
	{
		FTread T;
		T.Transform = Step->GetComponentTransform();
		Step->GetLocalBounds(T.Min, T.Max);
		if (!T.Transform.IsValid() || T.Transform.GetScale3D().GetMin() <= 0 ||
			!T.Transform.GetUnitAxis(EAxis::Z).Equals(FVector::UpVector) || (T.Max-T.Min).GetMin() <= 0 ||
			(Treads.Num() && T.Top() >= Treads.Last().Top())) return false;
		Treads.Add(T);
	}

	const int32 Bones[] = {Mesh.GetBoneIndex(TEXT("foot_l")), Mesh.GetBoneIndex(TEXT("ball_l")),
		Mesh.GetBoneIndex(TEXT("foot_r")), Mesh.GetBoneIndex(TEXT("ball_r"))};
	for (int32 Bone : Bones) if (Bone == INDEX_NONE) return false;
	FString Csv = TEXT("frame,speed,side,region,tread,gap,vertex,driftXY,kneeFlex,thigh,calf,pelvisX,pelvisY,pelvisZ,pelvisDelta,driverX,driverY,driverZ,actorYaw,dt,alongMin,alongMax,vertexAlong,vertexZ,treadEnd,turn,crossing,hold,curveSpeed,threshold\n");
	TArray<FVector> P;
	FContactSurface::FTopology Topology;
	const auto& Dominant = Topology.DominantBones;
	FSole Previous[4];
	int32 LastLod = INDEX_NONE;
	int32 Near[4]{};
	double Worst = MAX_dbl;
	uint64 WorstFrame = 0;
	int32 EdgeFrames = 0;
	FSplitTurn Split;
	const FVector Axis = Treads[0].Transform.GetUnitAxis(EAxis::X);
	const FVector Origin = Treads[0].Transform.TransformPosition(Treads[0].Max);
	uint64 FirstEdge = 0;
	for (int32 I = 0; I < Samples.Num(); ++I)
	{
		auto& Frame = Skin.Frames[I];
		const auto& S = Samples[I];
		if (!FContactSurface::ReadTriangles(Mesh, Frame, P, Topology)) return false;
		if (Frame.Lod != LastLod)
		{
			Topology.Triangles.RemoveAllSwap([&](const FIntVector& Tri)
			{
				return !Algo::Find(Bones, Dominant[Tri.X]) && !Algo::Find(Bones, Dominant[Tri.Y]) &&
					!Algo::Find(Bones, Dominant[Tri.Z]);
			});
			if (Topology.Triangles.IsEmpty()) return false;
		}
		FSole Now[4];
		TInterval<double> Extent[4];
		for (int32 V = 0; V < P.Num(); ++V)
		{
			for (int32 J = 0; J < 4; ++J)
				if (Dominant[V] == Bones[J])
				{
					Now[J].Add(P[V], V, Treads);
					Extent[J].Include((P[V] - Origin) | Axis);
				}
		}
		bool bCrossing = false;
		for (const auto& Tri : Topology.Triangles)
		{
			if (Treads.ContainsByPredicate([&](const FTread& Step)
				{ return Step.CrossesSide(P[Tri.X], P[Tri.Y], P[Tri.Z]); }))
			{
				bCrossing = true;
				if (!EdgeFrames++) FirstEdge = S.Frame;
				break;
			}
		}
		const bool bTurning = TurnFrame && S.Frame >= TurnFrame;
		const bool bHold = HoldFrame && S.Frame >= HoldFrame && !bTurning;
		if (bHold || bTurning) Split.Observe(S.Frame, S.DeltaSeconds, S.Speed, S.ActorYaw, Frame.Lod, bCrossing, bTurning, Now, S.Plant);
		const double Delta = I ? FVector::Distance(S.Pelvis, Samples[I-1].Pelvis) : 0.;
		for (int32 J = 0; J < 4; ++J)
		{
			const auto& Foot = Now[J];
			const auto& Prev = Previous[J];
			// Track the same piece of sole between adjacent near-ground samples.
			// A rolling shoe may change its lowest vertex without sliding.
			double Drift = -1.;
			if (Foot.Near() && Prev.Near() && Foot.Tread == Prev.Tread && Frame.Lod == LastLod &&
				S.Frame == Samples[I-1].Frame + 1 && P.IsValidIndex(Prev.Vertex) && Dominant[Prev.Vertex] == Bones[J] &&
				Treads[Foot.Tread].Under(P[Prev.Vertex]) &&
				FMath::Abs(P[Prev.Vertex].Z - Treads[Foot.Tread].Top()) <= UCharacterMovementComponent::MAX_FLOOR_DIST)
				Drift = FVector::Dist2D(P[Prev.Vertex], Prev.Position);
			if (Foot.Near()) ++Near[J];
			if (Foot.Gap < Worst)
			{
				Worst = Foot.Gap;
				WorstFrame = S.Frame;
			}
			const int32 K = J / 2;
			const FString Gap = Foot.Vertex == INDEX_NONE ? TEXT("") : FString::Printf(TEXT("%.5f"), Foot.Gap);
			if (!Extent[J].IsValid()) return false;
			const FString Limit = Foot.Vertex == INDEX_NONE ? TEXT(",,") : FString::Printf(TEXT("%.5f,%.5f,%.5f"),
				(Foot.Position - Origin) | Axis, Foot.Position.Z,
				(Treads[Foot.Tread].Transform.TransformPosition(Treads[Foot.Tread].Max) - Origin) | Axis);
			Csv += FString::Printf(TEXT("%llu,%.3f,%s,%s,%d,%s,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.3f,%.6f,%.5f,%.5f,%s,%d,%d,%d,%.5f,%.5f\n"),
				S.Frame, S.Speed, K ? TEXT("R") : TEXT("L"), J%2 ? TEXT("toe") : TEXT("heel"),
				Foot.Tread, *Gap, Foot.Vertex, Drift, S.Angle[K], S.Thigh[K], S.Calf[K],
				S.Pelvis.X, S.Pelvis.Y, S.Pelvis.Z, Delta, S.DriverPelvis.X, S.DriverPelvis.Y, S.DriverPelvis.Z, S.ActorYaw, S.DeltaSeconds,
				Extent[J].Min, Extent[J].Max, *Limit, int32(bTurning), int32(bCrossing), int32(bHold), S.Plant[K].Speed, S.Plant[K].Threshold);
			Previous[J] = Foot;
		}
		LastLod = Frame.Lod;
	}
	if (bSplit)
	{
		Test.AddInfo(FString::Printf(TEXT("SplitTurn %s frames=%d hold=%.3f turn=%.3f yaw=%.2f drift=%.3f turnContact=%d/%d firstInvalid=%llu"),
			*Label, Split.Count, Split.HoldTime, Split.Time, Split.Turn, Split.PeakDrift, Split.TurnContact[0], Split.TurnContact[1], Split.FirstFailure));
		Test.TestTrue(*FString::Printf(TEXT("%s stationary split and supported plant intervals"), *Label), Split.Sustained());
	}
	Test.AddInfo(FString::Printf(TEXT("StairSkin %s frames=%d near=%d/%d/%d/%d worst=%.4f frame=%llu"),
		*Label, Samples.Num(), Near[0], Near[1], Near[2], Near[3], Worst, WorstFrame));
	Test.TestTrue(*FString::Printf(TEXT("%s both shoes reach treads"), *Label), Near[0]+Near[1] && Near[2]+Near[3]);
	Test.AddInfo(FString::Printf(TEXT("StairEdges %s crossingFrames=%d first=%llu"), *Label, EdgeFrames, FirstEdge));
	if (!bDiagnostic)
	{
		Test.TestTrue(*FString::Printf(TEXT("%s no riser crossing at frame %llu"), *Label, FirstEdge), !EdgeFrames);
		Test.TestTrue(*FString::Printf(TEXT("%s no shoe crossing at frame %llu (vertical gap %.4f cm)"), *Label, WorstFrame, Worst),
			WorstFrame && Worst >= -.01);
	}
	return FFileHelper::SaveStringToFile(Csv, *(Root / (Label + TEXT(".csv"))), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
}
