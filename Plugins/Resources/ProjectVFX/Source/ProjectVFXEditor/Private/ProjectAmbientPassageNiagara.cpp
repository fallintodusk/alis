#include "ProjectAmbientPassageRecipe.h"
#include "ProjectAmbientPassageAsset.h"

#include "EdGraph/EdGraphPin.h"
#include "Engine/StaticMesh.h"
#include "NiagaraEditorUtilities.h"
#include "NiagaraEffectType.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterFactoryNew.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraGraph.h"
#include "NiagaraMeshRendererProperties.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraScriptSource.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemFactoryNew.h"
#include "ViewModels/Stack/NiagaraParameterHandle.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"

namespace ProjectVFXPassage
{
	namespace
	{
		UNiagaraNodeOutput* FindStack(UNiagaraScriptSource& Source, ENiagaraScriptUsage Usage)
		{
			for (const auto& Node : Source.NodeGraph->Nodes)
				if (auto* Output = Cast<UNiagaraNodeOutput>(Node.Get()); Output && Output->GetUsage() == Usage)
					return Output;
			return nullptr;
		}

		UNiagaraNodeFunctionCall* AddNative(UNiagaraNodeOutput& Target, const TCHAR* Path)
		{
			auto* Script = LoadObject<UNiagaraScript>(nullptr, Path);
			return Script ? FNiagaraStackGraphUtilities::AddScriptModuleToStack(Script, Target) : nullptr;
		}

		template<typename T>
		void SetConstant(UNiagaraScript& Script, const TCHAR* Owner, UNiagaraNodeFunctionCall& Module,
			const TCHAR* Parameter, const FNiagaraTypeDefinition& Type, const T& Value)
		{
			const FName Name(*FString::Printf(TEXT("%s.%s"), *Module.GetFunctionName(), Parameter));
			const FNiagaraVariable Constant = FNiagaraUtilities::ConvertVariableToRapidIterationConstantName(
				FNiagaraVariable(Type, Name), Owner, Script.GetUsage());
			Script.RapidIterationParameters.SetParameterValue(Value, Constant, true);
		}

		bool SetOneShot(UNiagaraSystem& System, float Duration)
		{
			auto* Script = System.GetSystemUpdateScript();
			auto* Source = Cast<UNiagaraScriptSource>(Script->GetLatestSource());
			if (!Source || !Source->NodeGraph)
				return false;

			for (const auto& Node : Source->NodeGraph->Nodes)
			{
				auto* Function = Cast<UNiagaraNodeFunctionCall>(Node.Get());
				if (!Function)
					continue;
				for (UEdGraphPin* Pin : Function->Pins)
				{
					const auto* Enum = Cast<UEnum>(Pin->PinType.PinSubCategoryObject.Get());
					if (!Pin->PinName.ToString().EndsWith(TEXT("Loop Behavior")) || !Enum)
						continue;
					for (int32 Index = 0; Index < Enum->NumEnums(); ++Index)
					{
						const FString Option = Enum->GetDisplayNameTextByIndex(Index).ToString();
						if (Option == TEXT("Once") || Option == TEXT("Single"))
						{
							Pin->DefaultValue = Enum->GetNameStringByIndex(Index);
							Function->PinDefaultValueChanged(Pin);
							SetConstant(*Script, nullptr, *Function, TEXT("Loop Duration"), FNiagaraTypeDefinition::GetFloatDef(), Duration);
							return true;
						}
					}
				}
			}
			return false;
		}

		void LinkUserInput(UNiagaraNodeFunctionCall& Module, const TCHAR* InputName, const FNiagaraVariable& Variable)
		{
			const auto Input = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
				FNiagaraParameterHandle(InputName), &Module);
			auto& Override = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
				Module, Input, Variable.GetType(), FGuid(), FGuid());
			FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(Override, Variable, { Variable });
		}

		bool ConfigureEmitter(UNiagaraEmitter& Emitter, float Lifetime, const FNiagaraVariable& Velocity,
			const FNiagaraVariable& Spread, const FNiagaraVariable& Count)
		{
			auto* Data = Emitter.GetLatestEmitterData();
			auto* Source = Cast<UNiagaraScriptSource>(Data->GraphSource.Get());
			if (!Source || !Source->NodeGraph)
				return false;
			auto* EmitterUpdate = FindStack(*Source, ENiagaraScriptUsage::EmitterUpdateScript);
			auto* Spawn = FindStack(*Source, ENiagaraScriptUsage::ParticleSpawnScript);
			auto* Update = FindStack(*Source, ENiagaraScriptUsage::ParticleUpdateScript);
			if (!EmitterUpdate || !Spawn || !Update)
				return false;

			Data->bLocalSpace = false;
			Data->bDeterminism = false;
			Data->CalculateBoundsMode = ENiagaraEmitterCalculateBoundMode::Dynamic;
			auto* State = AddNative(*EmitterUpdate, TEXT("/Niagara/Modules/Emitter/EmitterState.EmitterState"));
			auto* Burst = AddNative(*EmitterUpdate, TEXT("/Niagara/Modules/Emitter/SpawnBurst_Instantaneous.SpawnBurst_Instantaneous"));
			auto* Location = AddNative(*Spawn, TEXT("/Niagara/Modules/Spawn/Location/SystemLocation.SystemLocation"));
			auto* Box = AddNative(*Spawn, TEXT("/Niagara/Modules/Spawn/Location/BoxLocation.BoxLocation"));
			auto* Move = AddNative(*Spawn, TEXT("/Niagara/Modules/Spawn/Velocity/AddVelocity.AddVelocity"));
			auto* Age = AddNative(*Update, TEXT("/Niagara/Modules/Update/Lifetime/ParticleState.ParticleState"));
			auto* Solve = AddNative(*Update, TEXT("/Niagara/Modules/Solvers/SolveForcesAndVelocity.SolveForcesAndVelocity"));
			if (!State || !Burst || !Location || !Box || !Move || !Age || !Solve)
				return false;
			if (!FNiagaraStackGraphUtilities::AddParameterModuleToStack(
				{ FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("Particles.Lifetime")) }, *Spawn,
				INDEX_NONE, { FString::SanitizeFloat(Lifetime) }))
				return false;

			LinkUserInput(*Move, TEXT("Module.Velocity"), Velocity);
			LinkUserInput(*Box, TEXT("Module.Box Size"), Spread);
			LinkUserInput(*Burst, TEXT("Module.Spawn Count"), Count);
			return true;
		}
	}

	bool BuildSystem(UNiagaraSystem& System, const UProjectAmbientPassageAsset& Recipe, float CullDistanceCm)
	{
		auto* Mesh = BuildMesh(System, CullDistanceCm);
		if (!Mesh)
			return false;

		UNiagaraSystemFactoryNew::InitializeSystem(&System, true);
		if (!SetOneShot(System, Recipe.Lifetime + 1))
			return false;
		const FNiagaraVariable Velocity(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.PassageVelocity"));
		const FNiagaraVariable Spread(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.PassageSpread"));
		const FNiagaraVariable Count(FNiagaraTypeDefinition::GetIntDef(), TEXT("User.PassageCount"));
		auto& Parameters = System.GetExposedParameters();
		const auto& FirstBand = Recipe.Bands[0];
		Parameters.SetParameterValue(FVector3f(0, FirstBand.Speed, 0), Velocity, true);
		Parameters.SetParameterValue(FVector3f(FirstBand.Spread), Spread, true);
		Parameters.SetParameterValue(FirstBand.Count, Count, true);

		// Niagara copies the seed flags onto the emitter stored in the system package.
		auto* Seed = NewObject<UNiagaraEmitter>(GetTransientPackage(), NAME_None, RF_NoFlags);
		Seed->bIsInheritable = false;
		UNiagaraEmitterFactoryNew::InitializeEmitter(Seed, false);
		if (!ConfigureEmitter(*Seed, Recipe.Lifetime, Velocity, Spread, Count))
			return false;
		FNiagaraEditorUtilities::AddEmitterToSystem(System, *Seed, Seed->GetExposedVersion().VersionGuid);
		const auto Emitter = System.GetEmitterHandle(0).GetInstance();
		auto* Renderer = NewObject<UNiagaraMeshRendererProperties>(Emitter.Emitter, TEXT("BirdRenderer"));
		Renderer->Meshes.Reset();
		Renderer->Meshes.AddDefaulted_GetRef().Mesh = Mesh;
		Renderer->FacingMode = ENiagaraMeshFacingMode::Velocity;
		Renderer->bCastShadows = false;
		Renderer->MeshBoundsScale = FVector(1.6);
		Emitter.Emitter->AddRenderer(Renderer, Emitter.Version);

		auto* EffectType = NewObject<UNiagaraEffectType>(&System, TEXT("BirdDistance"), RF_Public);
		EffectType->UpdateFrequency = ENiagaraScalabilityUpdateFrequency::High;
		EffectType->CullReaction = ENiagaraCullReaction::DeactivateImmediate;
		auto& Limits = EffectType->SystemScalabilitySettings.Settings.AddDefaulted_GetRef();
		Limits.bCullByDistance = true;
		// Native distance culling uses the component anchor, while the birds move away from it.
		double MaxOffset = 0;
		for (const auto& Band : Recipe.Bands)
			MaxOffset = FMath::Max(MaxOffset, Band.Speed * Recipe.Lifetime + Band.Spread.Size() * 0.5);
		Limits.MaxDistance = CullDistanceCm + MaxOffset;
		System.SetEffectType(EffectType);
		System.PostEditChange();
		System.RequestCompile(true);
		System.WaitForCompilationComplete(true, false);
		if (!System.IsReadyToRun())
		{
			TArray<UNiagaraScript*> Scripts{ System.GetSystemSpawnScript(), System.GetSystemUpdateScript() };
			Emitter.GetEmitterData()->GetScripts(Scripts, false);
			for (const auto* Script : Scripts)
			{
				const auto& VM = Script->GetVMExecutableData();
				UE_LOG(LogTemp, Error, TEXT("Niagara compile %s status=%d %s"), *Script->GetName(), int32(VM.LastCompileStatus), *VM.ErrorMsg);
			}
			return false;
		}
		return true;
	}
}
