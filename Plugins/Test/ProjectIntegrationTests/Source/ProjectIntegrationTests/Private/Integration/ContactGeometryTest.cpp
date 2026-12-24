// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Misc/AutomationTest.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Data/ObjectDefinition.h"
#include "Engine/SkeletalMesh.h"
#include "MeshUtilitiesCommon.h"
#include "MeshUtilitiesEngine.h"
#include "PhysicsEngine/PhysicsAsset.h"

namespace ClipMatrixHelpers
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectContactGeometryTest,
	"ProjectIntegrationTests.Character.Motion.ContactGeometry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FProjectContactGeometryTest::RunTest(const FString&)
{
	// Use the generated definition so changes of mesh or skeleton are visible.
	for (const FString Name : {FString(TEXT("Hero")), FString(TEXT("GrandPa"))})
	{
		auto* Definition = LoadObject<UObjectDefinition>(nullptr,
			*FString::Printf(TEXT("/ProjectObject/Human/%s/%s.%s"), *Name, *Name, *Name));
		if (!TestNotNull(TEXT("Human definition"), Definition)) return false;
		for (const FName Role : {FName(TEXT("DriverBody")), FName(TEXT("WorldBody"))})
		{
			const auto* Part = Definition->Meshes.FindByPredicate([&](const auto& Entry) { return Entry.Role == Role; });
			auto* Asset = Part ? Cast<USkeletalMesh>(Part->Asset.LoadSynchronous()) : nullptr;
			if (!TestNotNull(TEXT("Skeletal role"), Asset)) return false;
			const auto& Bones = Asset->GetRefSkeleton();
			TArray<FBoneVertInfo> Vertices;
			FMeshUtilitiesEngine::CalcBoneVertInfos(Asset, Vertices, true, 0);
			if (!TestTrue(TEXT("Reference skin available"), Vertices.Num() == Bones.GetRawBoneNum() && !Vertices.IsEmpty())) return false;
			const auto* Physics = Asset->GetPhysicsAsset();
			AddInfo(FString::Printf(TEXT("%s %s mesh=%s physics=%s ikRoot=%d"), *Name, *Role.ToString(),
				*Asset->GetName(), *GetNameSafe(Physics), Bones.FindBoneIndex(TEXT("ik_foot_root"))));
			for (const TCHAR* Side : {TEXT("l"), TEXT("r")})
			{
				auto Find = [&](const TCHAR* Stem)
				{
					return Bones.FindBoneIndex(FName(*FString::Printf(TEXT("%s_%s"), Stem, Side)));
				};
				const int32 Hip = Find(TEXT("thigh")), Knee = Find(TEXT("calf"));
				const int32 Ankle = Find(TEXT("foot")), Ball = Find(TEXT("ball"));
				for (int32 Id : {Hip, Knee, Ankle, Ball})
					if (!TestTrue(TEXT("Foot chain"), Vertices.IsValidIndex(Id))) return false;
				const FVector Foot = Bones.GetBoneAbsoluteTransform(Ankle).GetLocation();
				const FVector Toe = Bones.GetBoneAbsoluteTransform(Ball).GetLocation() - Foot;
				const FVector Forward = Toe.GetSafeNormal2D();
				const FVector Right = FVector::UpVector ^ Forward;
				if (!TestTrue(TEXT("Foot axis"), Forward.IsNormalized())) return false;
				FBox Shoe(ForceInit);
				const FVector ThighAxis = (Bones.GetBoneAbsoluteTransform(Knee).GetLocation() -
					Bones.GetBoneAbsoluteTransform(Hip).GetLocation()).GetSafeNormal();
				const FVector CalfAxis = (Foot - Bones.GetBoneAbsoluteTransform(Knee).GetLocation()).GetSafeNormal();
				double Thigh = 0., Calf = 0.;
				for (int32 Id = 0; Id < Vertices.Num(); ++Id)
				{
					// Include twist and corrective bones up to the next joint.
					auto Within = [&](int32 Joint) { return Id == Joint || Bones.BoneIsChildOf(Id, Joint); };
					if (!Within(Hip) || Vertices[Id].Positions.IsEmpty()) continue;
					const bool bFoot = Within(Ankle), bCalf = Within(Knee);
					const FTransform Frame = Bones.GetBoneAbsoluteTransform(Id);
					const FVector Origin = Bones.GetBoneAbsoluteTransform(bCalf ? Knee : Hip).GetLocation();
					for (const FVector3f& Point : Vertices[Id].Positions)
					{
						const FVector Vertex = Frame.TransformPosition(FVector(Point));
						if (bFoot)
						{
							const FVector P = Vertex - Foot;
							Shoe += FVector(P | Forward, P | Right, P.Z);
						}
						else
						{
							double& Radius = bCalf ? Calf : Thigh;
							const FVector Axis = bCalf ? CalfAxis : ThighAxis;
							Radius = FMath::Max(Radius, FVector::VectorPlaneProject(Vertex - Origin, Axis).Size());
						}
					}
				}
				if (!TestTrue(FString::Printf(TEXT("%s %s %s shoe=%d thigh=%f calf=%f"), *Name, *Role.ToString(),
					Side, Shoe.IsValid, Thigh, Calf), Shoe.IsValid && Shoe.GetVolume() > 0. && Shoe.Min.X < 0.
					&& Shoe.Max.X > 0. && FMath::IsFinite(Shoe.GetVolume()) && Thigh > 0. && Calf > 0.
					&& ThighAxis.IsNormalized() && CalfAxis.IsNormalized())) return false;
				AddInfo(FString::Printf(TEXT("Footprint %s %s %s ik=%d span=%.3f rear=%.3f front=%.3f width=%.3f thigh=%.3f calf=%.3f"),
					*Name, *Role.ToString(), Side, Find(TEXT("ik_foot")), Toe.Size(), -Shoe.Min.X,
					Shoe.Max.X, Shoe.GetSize().Y, Thigh, Calf));
			}
		}
	}
	return true;
}
}
#endif
