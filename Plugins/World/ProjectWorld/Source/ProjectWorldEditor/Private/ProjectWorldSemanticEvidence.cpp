// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "ProjectWorldSemanticEvidence.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include "ProjectWorldRealizationService.h"
#include "Utilities/ProjectSha256.h"

#include "Components/ActorComponent.h"
#include "EngineUtils.h"
#include "Misc/PackageName.h"
#include "ProceduralMeshComponent.h"
#include "ProjectTimeWorldContextComponent.h"
#include "ProjectLightComponent.h"

namespace ProjectWorldSemanticEvidence
{
	const FName GeneratedTag(TEXT("ProjectWorld.Generated.v1"));

	FString StableTransform(const FTransform& Transform)
	{
		const FVector Location = Transform.GetLocation();
		const FQuat Rotation = Transform.GetRotation();
		const FVector Scale = Transform.GetScale3D();
		return FString::Printf(
			TEXT("L=%.9g,%.9g,%.9g|R=%.9g,%.9g,%.9g,%.9g|S=%.9g,%.9g,%.9g"),
			Location.X,
			Location.Y,
			Location.Z,
			Rotation.X,
			Rotation.Y,
			Rotation.Z,
			Rotation.W,
			Scale.X,
			Scale.Y,
			Scale.Z);
	}

	FString SemanticActorIdentity(const AActor* Actor)
	{
		return Actor->GetActorGuid().ToString(EGuidFormats::DigitsWithHyphensLower);
	}

	void AppendProceduralMesh(
		const FString& ActorIdentity,
		UProceduralMeshComponent* ProceduralMesh,
		TArray<FString>& Records)
	{
		for (int32 SectionIndex = 0; SectionIndex < ProceduralMesh->GetNumSections(); ++SectionIndex)
		{
			const FProcMeshSection* Section = ProceduralMesh->GetProcMeshSection(SectionIndex);
			if (Section == nullptr)
			{
				continue;
			}
			FString Geometry = FString::Printf(
				TEXT("mesh|%s|section=%d|"),
				*ActorIdentity,
				SectionIndex);
			for (const FProcMeshVertex& Vertex : Section->ProcVertexBuffer)
			{
				Geometry += FString::Printf(
					TEXT("v=%.9g,%.9g,%.9g;"),
					Vertex.Position.X,
					Vertex.Position.Y,
					Vertex.Position.Z);
			}
			for (uint32 Index : Section->ProcIndexBuffer)
			{
				Geometry += FString::Printf(TEXT("i=%u;"), Index);
			}
			Records.Add(MoveTemp(Geometry));
		}
	}

	bool Capture(
		UWorld* World,
		FProjectWorldRealizationResult& OutResult,
		FString& OutError)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(ProjectWorld_CaptureSemantics);
		TArray<FString> Records;
		TSet<FString> PackageNames;
		TSet<FString> PackageFiles;
		auto AddPackageFile = [&PackageFiles](const FString& Filename)
		{
			FString Normalized = FPaths::ConvertRelativePathToFull(Filename);
			FPaths::NormalizeFilename(Normalized);
			PackageFiles.Add(MoveTemp(Normalized));
		};
		PackageNames.Add(World->GetOutermost()->GetName());
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			if (!Actor->Tags.Contains(GeneratedTag))
			{
				continue;
			}

			TArray<FString> Tags;
			for (const FName& Tag : Actor->Tags)
			{
				const FString Value = Tag.ToString();
				// Compile receipt identity is provenance, not realized product semantics.
				// D3 must remain stable for a content-identical incremental compile.
				if (!Value.StartsWith(TEXT("ProjectWorld.Input=")))
				{
					Tags.Add(Value);
				}
			}
			Tags.Sort();
			const FString ActorIdentity = SemanticActorIdentity(Actor);
			Records.Add(FString::Printf(
				TEXT("actor|%s|%s|%s|spatial=%d|auto_hlod=%d|%s"),
				*ActorIdentity,
				*Actor->GetClass()->GetPathName(),
				*StableTransform(Actor->GetActorTransform()),
				Actor->GetIsSpatiallyLoaded() ? 1 : 0,
				Actor->bEnableAutoLODGeneration ? 1 : 0,
				*FString::Join(Tags, TEXT(","))));
			PackageNames.Add(Actor->GetOutermost()->GetName());

			TInlineComponentArray<UActorComponent*> Components;
			Actor->GetComponents(Components);
			for (UActorComponent* Component : Components)
			{
				if (const auto* Time = Cast<UProjectTimeWorldContextComponent>(Component))
					Records.Add(TEXT("time-context|") + ActorIdentity + TEXT("|") + Time->IntegrityRecord());
				if (const auto* Light = Cast<UProjectLightComponent>(Component))
					Records.Add(TEXT("light-policy|") + ActorIdentity + TEXT("|") + Light->Settings.IntegrityRecord());
				UProceduralMeshComponent* ProceduralMesh =
					Cast<UProceduralMeshComponent>(Component);
				const FString RuntimeState = ProceduralMesh == nullptr
					? FString()
					: FString::Printf(
						TEXT("|collision=%d|object=%d|nav=%d|complex=%d|mobility=%d"),
						static_cast<int32>(ProceduralMesh->GetCollisionEnabled()),
						static_cast<int32>(ProceduralMesh->GetCollisionObjectType()),
						ProceduralMesh->CanEverAffectNavigation() ? 1 : 0,
						ProceduralMesh->bUseComplexAsSimpleCollision ? 1 : 0,
						static_cast<int32>(ProceduralMesh->GetMobility()));
				Records.Add(FString::Printf(
					TEXT("component|%s|%s|sections=%d%s"),
					*ActorIdentity,
					*Component->GetClass()->GetPathName(),
					ProceduralMesh == nullptr ? -1 : ProceduralMesh->GetNumSections(),
					*RuntimeState));
				if (ProceduralMesh != nullptr)
				{
					AppendProceduralMesh(ActorIdentity, ProceduralMesh, Records);
				}
			}
		}

		Records.Sort();
		const FString SemanticText = FString::Join(Records, TEXT("\n"));
		FTCHARToUTF8 Utf8(*SemanticText);
		TArray<uint8> SemanticBytes;
		SemanticBytes.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
		if (!FProjectSha256::HashBuffer(SemanticBytes, OutResult.SemanticFingerprint))
		{
			OutError = TEXT("Cannot hash generated world semantics.");
			return false;
		}

		for (const FString& PackageName : PackageNames)
		{
			FString Filename;
			if (FPackageName::DoesPackageExist(PackageName, &Filename))
			{
				AddPackageFile(Filename);
			}
		}

		const FString MapPackageName = World->GetOutermost()->GetName();
		FString MapFilename;
		if (FPackageName::DoesPackageExist(MapPackageName, &MapFilename))
		{
			const FString MapDirectory = FPaths::GetPath(MapFilename);
			const FString MapBaseName = FPaths::GetBaseFilename(MapFilename);
			TArray<FString> MapSiblings;
			IFileManager::Get().FindFiles(
				MapSiblings,
				*(FPaths::Combine(MapDirectory, MapBaseName) + TEXT("*")),
				true,
				false);
			for (const FString& Sibling : MapSiblings)
			{
				AddPackageFile(FPaths::Combine(MapDirectory, Sibling));
			}

			FString RelativePackagePath = MapPackageName;
			RelativePackagePath.RemoveFromStart(TEXT("/"));
			int32 MountSeparator = INDEX_NONE;
			if (RelativePackagePath.FindChar(TEXT('/'), MountSeparator))
			{
				RelativePackagePath.RightChopInline(MountSeparator + 1);
				FString RelativeMapFilename = RelativePackagePath + FPackageName::GetMapPackageExtension();
				FPaths::MakePlatformFilename(RelativeMapFilename);
				FString NormalizedMapFilename = MapFilename;
				FPaths::MakePlatformFilename(NormalizedMapFilename);
				if (NormalizedMapFilename.EndsWith(RelativeMapFilename))
				{
					FString ContentRoot = NormalizedMapFilename.LeftChop(RelativeMapFilename.Len());
					ContentRoot.RemoveFromEnd(TEXT("/"));
					ContentRoot.RemoveFromEnd(TEXT("\\"));
					for (const TCHAR* ExternalRootName : {TEXT("__ExternalActors__"), TEXT("__ExternalObjects__")})
					{
						const FString ExternalRoot = FPaths::Combine(
							ContentRoot,
							ExternalRootName,
							RelativePackagePath);
						TArray<FString> ExternalFiles;
						IFileManager::Get().FindFilesRecursive(
							ExternalFiles,
							*ExternalRoot,
							TEXT("*"),
							true,
							false,
							false);
						for (const FString& ExternalFile : ExternalFiles)
						{
							AddPackageFile(ExternalFile);
						}
					}
				}
			}
		}

		OutResult.GeneratedSourceBytes = 0;
		for (const FString& Filename : PackageFiles)
		{
			const int64 FileSize = IFileManager::Get().FileSize(*Filename);
			if (FileSize > 0)
			{
				OutResult.GeneratedSourceBytes += FileSize;
			}
		}
		return true;
	}
}
