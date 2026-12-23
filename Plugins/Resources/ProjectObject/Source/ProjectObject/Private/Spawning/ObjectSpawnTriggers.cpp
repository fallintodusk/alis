// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Spawning/ObjectSpawnInternal.h"
#include "Data/ObjectDefinition.h"
#include "ProjectObjectModule.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PostProcessComponent.h"
#include "JsonObjectConverter.h"

void ProjectObjectSpawn::CreateTriggers(AActor* SpawnedActor, const UObjectDefinition* Def)
{
	for (const FObjectTriggerEntry& TriggerEntry : Def->Triggers)
	{
		UShapeComponent* Shape = nullptr;

		switch (TriggerEntry.Kind)
		{
		case EObjectTriggerKind::Box:
		{
			UBoxComponent* Box = NewObject<UBoxComponent>(SpawnedActor, TriggerEntry.Id);
			Box->SetBoxExtent(TriggerEntry.Extent);
			Shape = Box;
			break;
		}
		case EObjectTriggerKind::Sphere:
		{
			USphereComponent* Sphere = NewObject<USphereComponent>(SpawnedActor, TriggerEntry.Id);
			Sphere->SetSphereRadius(TriggerEntry.Radius);
			Shape = Sphere;
			break;
		}
		case EObjectTriggerKind::Capsule:
		{
			UCapsuleComponent* Capsule = NewObject<UCapsuleComponent>(SpawnedActor, TriggerEntry.Id);
			Capsule->SetCapsuleSize(TriggerEntry.Radius, TriggerEntry.HalfHeight);
			Shape = Capsule;
			break;
		}
		}

		if (Shape)
		{
			// Tag for reapply lookup (same pattern as DefMeshId on meshes)
			Shape->ComponentTags.Add(FName(*FString::Printf(TEXT("DefTriggerId=%s"), *TriggerEntry.Id.ToString())));

			Shape->SetCollisionProfileName(
				TriggerEntry.CollisionProfile.IsNone()
					? FName(TEXT("OverlapAllDynamic"))
					: TriggerEntry.CollisionProfile);
			Shape->SetGenerateOverlapEvents(true);

			// Apply relative transform
			if (!TriggerEntry.Transform.IsIdentity())
			{
				Shape->SetRelativeLocation(TriggerEntry.Transform.Location);
				Shape->SetRelativeRotation(TriggerEntry.Transform.Rotation);
			}

			Shape->AttachToComponent(
				SpawnedActor->GetRootComponent(),
				FAttachmentTransformRules::KeepRelativeTransform);

			SpawnedActor->AddInstanceComponent(Shape);
			Shape->RegisterComponent();

			UE_LOG(LogProjectObject, Verbose,
				TEXT("  Trigger '%s' (%s) created on '%s'"),
				*TriggerEntry.Id.ToString(),
				*UEnum::GetValueAsString(TriggerEntry.Kind),
				*SpawnedActor->GetName());

			// Create post-process component if configured.
			// Attached to the shape -> inherits volume bounds automatically (UE built-in).
			if (TriggerEntry.PostProcess.IsValid())
			{
				UPostProcessComponent* PPComp = NewObject<UPostProcessComponent>(SpawnedActor);
				PPComp->bUnbound = false;
				PPComp->Priority = TriggerEntry.PostProcess.Priority;
				PPComp->BlendRadius = TriggerEntry.PostProcess.BlendRadius;
				PPComp->BlendWeight = TriggerEntry.PostProcess.BlendWeight;
				PPComp->bEnabled = true;

				// Auto-parse FPostProcessSettings from raw JSON (any UE PP property is valid)
				if (TriggerEntry.PostProcess.SettingsJson.IsValid())
				{
					FJsonObjectConverter::JsonObjectToUStruct(
						TriggerEntry.PostProcess.SettingsJson.ToSharedRef(),
						FPostProcessSettings::StaticStruct(),
						&PPComp->Settings, 0, 0);
				}

				// Post process material blendable
				if (!TriggerEntry.PostProcess.Material.IsNull())
				{
					UMaterialInterface* PPMaterial = TriggerEntry.PostProcess.Material.LoadSynchronous();
					if (PPMaterial)
					{
						PPComp->Settings.AddBlendable(PPMaterial, TriggerEntry.PostProcess.MaterialWeight);
					}
				}

				// Attach to shape -> UPostProcessComponent uses parent UShapeComponent as bounds
				PPComp->AttachToComponent(Shape, FAttachmentTransformRules::KeepRelativeTransform);
				SpawnedActor->AddInstanceComponent(PPComp);
				PPComp->RegisterComponent();

				UE_LOG(LogProjectObject, Verbose,
					TEXT("  PostProcess attached to trigger '%s'"),
					*TriggerEntry.Id.ToString());
			}
		}
	}
}
