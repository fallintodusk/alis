#include "ProjectAmbientPassageRecipe.h"

#include "AssetCompilingManager.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDistance.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionParticlePositionWS.h"
#include "Materials/MaterialExpressionParticleRelativeTime.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialFunctionInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

namespace ProjectVFXPassage
{
	namespace
	{
		bool ConnectFade(UMaterial& Material, UMaterialExpressionParticlePositionWS& Particle, float CullDistanceCm)
		{
			auto* Age = NewObject<UMaterialExpressionParticleRelativeTime>(&Material);
			auto* Camera = NewObject<UMaterialExpressionCameraPositionWS>(&Material);
			auto* Distance = NewObject<UMaterialExpressionDistance>(&Material);
			Distance->A.Connect(0, Camera);
			Distance->B.Connect(0, &Particle);
			auto* Fade = NewObject<UMaterialExpressionCustom>(&Material);
			Fade->OutputType = CMOT_Float1;
			Fade->Inputs.SetNum(2);
			Fade->Inputs[0].InputName = TEXT("Age");
			Fade->Inputs[0].Input.Connect(0, Age);
			Fade->Inputs[1].InputName = TEXT("DistanceCm");
			Fade->Inputs[1].Input.Connect(0, Distance);
			Fade->Code = FString::Printf(TEXT("return smoothstep(0.0, 0.07, Age) * (1.0 - smoothstep(0.88, 1.0, Age))"
				" * (1.0 - smoothstep(%s, %s, DistanceCm));"),
				*FString::SanitizeFloat(CullDistanceCm * 0.78f), *FString::SanitizeFloat(CullDistanceCm * 0.92f));

			auto* Function = LoadObject<UMaterialFunctionInterface>(nullptr,
				TEXT("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA.DitherTemporalAA"));
			auto* Dither = NewObject<UMaterialExpressionMaterialFunctionCall>(&Material);
			FExpressionInput* Alpha = nullptr;
			if (Function && Dither->SetMaterialFunction(Function))
				for (int32 Index = 0; Index < Dither->GetInputsView().Num(); ++Index)
					if (Dither->GetInputNameWithType(Index, false) == TEXT("Alpha Threshold"))
						Alpha = Dither->GetInput(Index);
			if (!Alpha)
			{
				UE_LOG(LogTemp, Error, TEXT("Native DitherTemporalAA did not expose the bird opacity input"));
				return false;
			}
			Alpha->Connect(0, Fade);
			UMaterialExpression* Nodes[] = { Age, Camera, Distance, Fade, Dither };
			for (UMaterialExpression* Node : Nodes)
				Material.GetExpressionCollection().AddExpression(Node);
			Material.GetEditorOnlyData()->OpacityMask.Connect(0, Dither);
			return true;
		}
	}

	UStaticMesh* BuildMesh(UObject& Owner, float CullDistanceCm)
	{
		auto* Material = NewObject<UMaterial>(&Owner, TEXT("BirdMaterial"), RF_Public);
		Material->SetShadingModel(MSM_Unlit);
		Material->BlendMode = BLEND_Masked;
		Material->TwoSided = true;
		Material->SetUsageByFlag(MATUSAGE_NiagaraMeshParticles, true);
		auto* Color = NewObject<UMaterialExpressionConstant3Vector>(Material);
		Color->Constant = FLinearColor(0.001f, 0.001f, 0.001f);
		Material->GetExpressionCollection().AddExpression(Color);
		Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Color);
		{
			auto* Wing = NewObject<UMaterialExpressionCustom>(Material);
			Wing->OutputType = CMOT_Float3;
			auto* UV = NewObject<UMaterialExpressionTextureCoordinate>(Material);
			auto* Time = NewObject<UMaterialExpressionTime>(Material);
			auto* Particle = NewObject<UMaterialExpressionParticlePositionWS>(Material);
			Material->GetExpressionCollection().AddExpression(UV);
			Material->GetExpressionCollection().AddExpression(Time);
			Material->GetExpressionCollection().AddExpression(Particle);
			Wing->Inputs.SetNum(3);
			Wing->Inputs[0].InputName = TEXT("WingUV");
			Wing->Inputs[1].InputName = TEXT("Seconds");
			Wing->Inputs[2].InputName = TEXT("ParticleCenter");
			Wing->Inputs[0].Input.Connect(0, UV);
			Wing->Inputs[1].Input.Connect(0, Time);
			Wing->Inputs[2].Input.Connect(0, Particle);
			Wing->Code = TEXT("float span = saturate(WingUV.x); float phase = dot(ParticleCenter, float3(0.0013, 0.0017, 0.0031)); return float3(0, 0, span * span * 48 * sin(13 * Seconds + phase));");
			Material->GetExpressionCollection().AddExpression(Wing);
			Material->GetEditorOnlyData()->WorldPositionOffset.Connect(0, Wing);
			if (!ConnectFade(*Material, *Particle, CullDistanceCm))
				return nullptr;
		}
		Material->PostEditChange();

		FMeshDescription Description;
		FStaticMeshAttributes Attributes(Description);
		Attributes.Register();
		auto Positions = Attributes.GetVertexPositions();
		auto Normals = Attributes.GetVertexInstanceNormals();
		auto Tangents = Attributes.GetVertexInstanceTangents();
		auto Signs = Attributes.GetVertexInstanceBinormalSigns();
		auto UVs = Attributes.GetVertexInstanceUVs();
		UVs.SetNumChannels(1);
		const auto Group = Description.CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Bird");
		auto Triangle = [&](const FVector3f& A, const FVector3f& B, const FVector3f& C)
		{
			TArray<FVertexInstanceID, TInlineAllocator<3>> Corners;
			const auto Normal = FVector3f::CrossProduct(B - A, C - A).GetSafeNormal();
			for (const auto& Point : { A, B, C })
			{
				const auto Vertex = Description.CreateVertex();
				Positions[Vertex] = Point;
				const auto Corner = Description.CreateVertexInstance(Vertex);
				Normals[Corner] = Normal;
				Tangents[Corner] = (B - A).GetSafeNormal();
				Signs[Corner] = 1;
				UVs.Set(Corner, 0, FVector2f(FMath::Abs(Point.Y) / 96.0f, 0));
				Corners.Add(Corner);
			}
			Description.CreateTriangle(Group, Corners);
		};

		const FVector3f Nose(39, 0, 1), Tail(-39, 0, 1), Top(7, 0, 9), Bottom(6, 0, -7);
		for (const auto Side : { -1.0f, 1.0f })
		{
			const FVector3f Root(9, Side * 8, 1), RootBack(-13, Side * 7, 0);
			const FVector3f Elbow(13, Side * 48, 17), Mid(-18, Side * 43, 9);
			const FVector3f Tip(-16, Side * 96, 34), Finger(-25, Side * 84, 31), Trailing(-26, Side * 67, 24);
			Triangle(Nose, Top, Root);
			Triangle(Top, Tail, RootBack);
			Triangle(Top, RootBack, Root);
			Triangle(Nose, Root, Bottom);
			Triangle(Bottom, RootBack, Tail);
			Triangle(RootBack, Bottom, Root);
			Triangle(Root, RootBack, Mid);
			Triangle(Root, Mid, Elbow);
			Triangle(Elbow, Mid, Trailing);
			Triangle(Elbow, Trailing, Tip);
			Triangle(Tip, Trailing, Finger);
			Triangle(RootBack, Tail, FVector3f(-44, Side * 13, 2));
		}

		auto* Mesh = NewObject<UStaticMesh>(&Owner, TEXT("BirdMesh"), RF_Public);
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, TEXT("Bird")));
		Mesh->bHasNavigationData = false;
		Mesh->bGenerateMeshDistanceField = false;
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bMarkPackageDirty = false;
		Params.bCommitMeshDescription = true;
		Params.bFastBuild = false;
		Params.bUseHashAsGuid = true;
		if (!Mesh->BuildFromMeshDescriptions({ &Description }, Params)) return nullptr;
		FAssetCompilingManager::Get().FinishAllCompilation();
		return Mesh;
	}
}
