// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "ProjectWorldVerify.h"

#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FProjectWorldMeshProjectionTest,
	"Project.World.Realization.Verify.MeshProjection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FProjectWorldMeshProjectionTest::RunTest(const FString& Parameters)
{
	TArray<const UStaticMesh*> Meshes;
	for (const TCHAR* Name : {TEXT("Cube"), TEXT("Cone"), TEXT("Sphere"), TEXT("Cylinder")})
	{
		const FString Path = FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name);
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
		if (!TestNotNull(Path, Mesh))
		{
			return false;
		}
		Meshes.Add(Mesh);
	}
	UStaticMesh* Pending = NewObject<UStaticMesh>();
	Meshes.Add(Pending);
	const FString Root = TEXT("/Engine/BasicShapes/");
	auto Compare = [&]()
	{
		FProjectWorldProjection Batch;
		ProjectWorldProjection::AddStaticMeshes(Batch, Meshes, Root);
		FProjectWorldProjection Scalar;
		for (const UStaticMesh* Mesh : Meshes)
		{
			auto& Record = Scalar.Add(TEXT("mesh"), ProjectWorldProjection::RootRelative(Mesh->GetOutermost()->GetName(), Root));
			ProjectWorldProjection::AddStaticMesh(Record, *Mesh, Root);
		}
		TestEqual(TEXT("All mesh fields match individual reads"), Batch.ToCanonicalJson(), Scalar.ToCanonicalJson());
		return Batch.Sha256();
	};
	TestEqual(TEXT("Missing source geometry has the v1 sentinel"),
		ProjectWorldProjection::MeshDescription(*Pending), FString(TEXT("none")));
	const FString Missing = Compare();
	Pending->SetNumSourceModels(1);
	FMeshDescription* Description = Pending->CreateMeshDescription(0);
	if (!TestNotNull(TEXT("Pending geometry"), Description))
	{
		return false;
	}
	const FVertexID Vertex = Description->CreateVertex();
	Description->GetVertexPositions()[Vertex] = FVector3f::ZeroVector;
	const FString Initial = Compare();
	TestNotEqual(TEXT("Missing description differs from pending geometry"), Missing, Initial);
	Description->GetVertexPositions()[Vertex].X = 1.0f;
	TestNotEqual(TEXT("A pending vertex edit changes the digest"), Initial, Compare());
	return true;
}

REGISTER_SIMPLE_AUTOMATION_TEST_TAGS(
	FProjectWorldMeshProjectionTest,
	"Project.World.Realization.Verify.MeshProjection",
	"[Fast][Integration][World]")

#endif
