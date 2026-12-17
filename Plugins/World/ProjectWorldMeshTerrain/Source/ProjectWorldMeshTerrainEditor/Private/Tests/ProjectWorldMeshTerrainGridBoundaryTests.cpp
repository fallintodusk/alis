#include "MeshPartitionGridSettings.h"
#include "MeshPartitionMeshBuilder.h"
#include "MeshPartitionMeshData.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProjectWorldMeshTerrainStorageFixture.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
void ListNativeGridQualification(TArray<FString>& Names, TArray<FString>& Commands)
{
	if (FParse::Param(FCommandLine::Get(), TEXT("ProjectWorldQualifyNativeGrid")))
	{
		Names.Add(TEXT(""));
		Commands.Add(TEXT(""));
	}
}
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectWorldCoastalCookSplitTest,
	"Project.NativeCapabilities.MeshTerrain.CoastalCookSplit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
void FProjectWorldCoastalCookSplitTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	ListNativeGridQualification(Names, Commands);
}
bool FProjectWorldCoastalCookSplitTest::RunTest(const FString&)
{
	return ProjectWorldTerrainStorageFixture::RunCoastalCookSplit(*this);
}
REGISTER_SIMPLE_AUTOMATION_TEST_TAGS(FProjectWorldCoastalCookSplitTest,
	"Project.NativeCapabilities.MeshTerrain.CoastalCookSplit", "[Integration][World]")

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectWorldTerrainGridBoundaryTest,
	"Project.NativeCapabilities.MeshTerrain.GridBoundaryFaces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
void FProjectWorldTerrainGridBoundaryTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	ListNativeGridQualification(Names, Commands);
}
bool FProjectWorldTerrainGridBoundaryTest::RunTest(const FString&)
{
	using namespace UE::MeshPartition;
	FMeshData Source;
	constexpr int32 CellSize = 100;
	TMap<int32, FIntVector> ExpectedOwners;
	auto AddFace = [&](FVector A, FVector B, FVector C, FIntVector Owner)
	{
		const int32 Face = Source.AppendTriangle({Source.AppendVertex(A), Source.AppendVertex(B), Source.AppendVertex(C)});
		Source.SetBaseID(Face, Face);
		ExpectedOwners.Add(Face, Owner);
	};

	// Each planar face spans cells on both other axes so a contained tree node cannot skip the leaf test.
	for (const double Plane : {0, CellSize, 2 * CellSize})
	{
		const int32 Owner = Plane == 0 ? 0 : 1;
		AddFace({Plane, 90, 90}, {Plane, 110, 90}, {Plane, 110, 115}, {Owner, 1, 1});
		AddFace({90, Plane, 90}, {110, Plane, 90}, {110, Plane, 115}, {1, Owner, 1});
		AddFace({90, 90, Plane}, {110, 90, Plane}, {110, 115, Plane}, {1, 1, Owner});
	}
	// These faces only touch their neighbor. Their original cell remains the owner.
	AddFace({10, 10, 50}, {100, 10, 50}, {100, 100, 50}, {0, 0, 0});
	AddFace({100, 100, 50}, {160, 100, 50}, {160, 180, 50}, {1, 1, 0});
	Source.RecomputeNormals();

	for (const bool bIs2D : {true, false})
	{
		FGridSettings Grid;
		Grid.CellSize = CellSize;
		Grid.bIs2D = bIs2D;
		const auto Cells = GridHelpers::BuildGridCellMeshes(Source, Grid, FTransform::Identity);
		TSet<int32> Seen;
		for (const auto& Cell : Cells)
		{
			for (const int32 Face : Cell.Value.TriangleIndicesItr())
			{
				const int32 SourceFace = Cell.Value.GetBaseID(Face);
				if (!TestTrue(TEXT("A section has a unique source face"), Source.IsTriangle(SourceFace) && !Seen.Contains(SourceFace)))
				{
					return false;
				}
				Seen.Add(SourceFace);
				FVector A, B, C, OriginalA, OriginalB, OriginalC;
				Cell.Value.GetTriVertices(Face, A, B, C);
				Source.GetTriVertices(SourceFace, OriginalA, OriginalB, OriginalC);
				FIntVector Expected = ExpectedOwners.FindChecked(SourceFace);
				if (bIs2D)
				{
					Expected.Z = 0;
				}
				if (!TestTrue(TEXT("Section assignment preserves face vertices and winding"),
						A == OriginalA && B == OriginalB && C == OriginalC) ||
					!TestEqual(TEXT("Each face has the expected section owner"), Cell.Key, Expected))
				{
					return false;
				}
			}
		}
		TestEqual(bIs2D ? TEXT("2D grid retains all source faces") : TEXT("3D grid retains all source faces"),
			Seen.Num(), Source.TriangleCount());
	}
	return !HasAnyErrors();
}
REGISTER_SIMPLE_AUTOMATION_TEST_TAGS(FProjectWorldTerrainGridBoundaryTest,
	"Project.NativeCapabilities.MeshTerrain.GridBoundaryFaces", "[Integration][World]")
#endif
