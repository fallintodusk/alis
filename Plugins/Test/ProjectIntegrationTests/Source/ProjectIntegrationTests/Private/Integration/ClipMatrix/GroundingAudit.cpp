// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "GroundingAudit.h"
#include "StairSurface.h"
#include "BoneControllers/AnimNode_FootPlacement.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimNode_ApplyMeshSpaceAdditive.h"
#include "BoneControllers/AnimNode_SkeletalControlBase.h"
#include "Animation/AnimClassInterface.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Serialization/JsonSerializer.h"

namespace ClipMatrixHelpers
{
bool FGroundingAudit::Begin(USkeletalMeshComponent& Mesh, const FString& Role, const FString& Root)
{
	auto* Anim = Mesh.GetAnimInstance();
	auto* Graph = Anim ? IAnimClassInterface::GetFromClass(Anim->GetClass()) : nullptr;
	if (!Graph) return false;
	FString Config = Anim->GetClass()->GetPathName() + LINE_TERMINATOR;
	const auto& Nodes = Graph->GetAnimNodeProperties();
	for (int32 I = 0; I < Nodes.Num(); ++I)
	{
		auto* Node = Nodes[I];
		const FString Type = Node->Struct->GetName();
		Config += FString::Printf(TEXT("%d %s\n"), I, *Type);
		for (TFieldIterator<FStructProperty> Field(Node->Struct); Field; ++Field)
		{
			if (!Field->Struct->IsChildOf(FPoseLinkBase::StaticStruct())) continue;
			const auto* Link = Field->ContainerPtrToValuePtr<FPoseLinkBase>(Node->ContainerPtrToValuePtr<void>(Anim));
			Config += FString::Printf(TEXT("  %s <- %d\n"), *Field->GetName(), Link->LinkID);
		}
		if (Node->Struct != FAnimNode_ApplyMeshSpaceAdditive::StaticStruct() &&
			!Type.Contains(TEXT("FootPlacement")) && !Type.Contains(TEXT("LegIK")) &&
			!Type.Contains(TEXT("Warping")) && !Type.Contains(TEXT("OffsetRootBone")) &&
			!Type.Contains(TEXT("ControlRig")) && !Type.Contains(TEXT("RetargetPose"))) continue;
		Controls.Add(I);
		if (Type == TEXT("AnimNode_LegIK"))
		{
			if (Leg != INDEX_NONE) return false;
			Leg = I;
			auto* Input = FindFProperty<FStructProperty>(Node->Struct, TEXT("ComponentPose"));
			if (!Input || Input->Struct != FComponentSpacePoseLink::StaticStruct()) return false;
			Placement = Input->ContainerPtrToValuePtr<FComponentSpacePoseLink>(Node->ContainerPtrToValuePtr<void>(Anim))->LinkID;
		}
		FString Value;
		Node->ExportText_InContainer(0, Value, Anim, nullptr, Anim, PPF_None);
		Config += Value + LINE_TERMINATOR;
	}
	for (const TCHAR* CVar : {TEXT("a.AnimNode.FootPlacement.Enable"), TEXT("a.AnimNode.FootPlacement.Enable.Lock"),
		TEXT("a.AnimNode.LegIK.Enable")})
	{
		const auto* Setting = IConsoleManager::Get().FindConsoleVariable(CVar);
		Config += FString(CVar) + TEXT("=") + (Setting ? Setting->GetString() : TEXT("unavailable")) + LINE_TERMINATOR;
	}
	if (!FFileHelper::SaveStringToFile(Config, *(Root / (Role + TEXT("_graph.txt"))))) return false;
	Instance = Anim;
	if (Role == TEXT("driver"))
		return Leg != INDEX_NONE && Nodes.IsValidIndex(Placement) &&
			Nodes[Placement]->Struct->GetFName() == TEXT("AnimNode_FootPlacement");
	return true;
}

// Read the input cached by each control after evaluation. Converting a local
// bone to component space can mutate the cache, so work on a private copy.
static bool RecordInput(FJsonObject& Row, UAnimInstance& Anim, FStructProperty& Node, const FString& Prefix)
{
#if WITH_EDITORONLY_DATA
	if (!Node.Struct->IsChildOf(FAnimNode_SkeletalControlBase::StaticStruct())) return false;
	const auto& Input = Node.ContainerPtrToValuePtr<FAnimNode_SkeletalControlBase>(&Anim)->ForwardedPose;
	if (!Input.GetPose().IsValid()) return false;
	FCSPose<FCompactHeapPose> Copy;
	Copy.CopyPose(Input);
	const auto& Bones = Copy.GetPose().GetBoneContainer();
	const auto* Mesh = Anim.GetSkelMeshComponent();
	for (const TCHAR* Name : {TEXT("root"), TEXT("pelvis"), TEXT("head"), TEXT("foot_l"), TEXT("foot_r"),
		TEXT("ball_l"), TEXT("ball_r"), TEXT("ik_foot_l"), TEXT("ik_foot_r")})
	{
		const int32 Id = Mesh->GetBoneIndex(Name);
		if (!Mesh->RequiredBones.Contains(Id)) return false;
		const auto Bone = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Id));
		if (!Bone.IsValid()) return false;
		const FTransform World = Copy.GetComponentSpaceTransform(Bone) * Mesh->GetComponentTransform();
		if (!World.IsValid()) return false;
		Row.SetStringField(Prefix + Name, World.ToString());
		Row.SetNumberField(Prefix + Name + TEXT("_z"),
			Mesh->GetOwner()->GetActorTransform().InverseTransformPosition(World.GetLocation()).Z);
	}
	return true;
#else
	return false;
#endif
}

void FGroundingAudit::ReadPlantSignals(FPlantSignal (&Feet)[2]) const
{
	const auto* Anim = Instance.Get();
	if (!Anim || Leg == INDEX_NONE) return;
	const auto& Nodes = IAnimClassInterface::GetFromClass(Anim->GetClass())->GetAnimNodeProperties();
	if (!Nodes.IsValidIndex(Placement) || Nodes[Placement]->Struct != FAnimNode_FootPlacement::StaticStruct()) return;
	const auto* Node = Nodes[Placement]->ContainerPtrToValuePtr<FAnimNode_FootPlacement>(Anim);
	if (Node->PlantSpeedMode != EWarpingEvaluationMode::Manual ||
		Node->PlantSettings.LockType != EFootPlacementLockType::PivotAroundBall || Node->LegDefinitions.Num() != 2) return;
	for (const auto& Definition : Node->LegDefinitions)
	{
		float Speed;
		if (Definition.SpeedCurveName.IsNone() || !Anim->GetCurveValue(Definition.SpeedCurveName, Speed)) continue;
		for (int32 Side : {0, 1})
		{
			if (Definition.BallBone.BoneName != (Side ? TEXT("ball_r") : TEXT("ball_l"))) continue;
			Feet[Side].Speed = Speed;
			Feet[Side].Threshold = Node->PlantSettings.SpeedThreshold;
		}
	}
}

bool FGroundingAudit::Sample(FJsonObject& Row, const FString& Role) const
{
	auto* Anim = Instance.Get();
	if (!Anim || !Anim->GetSkelMeshComponent() || Anim->GetSkelMeshComponent()->GetAnimInstance() != Anim) return false;
	float Weight = 0.f;
	if (Leg != INDEX_NONE)
	{
		// UE 5.9 FootPlacement delegates GatherDebugData to its input. The
		// unique LegIK consuming it emits the chain's absolute blend weight.
		FNodeDebugData Tree(Anim);
		Anim->GatherDebugData(Tree);
		for (const auto& Item : Tree.GetFlattenedDebugData())
			if (Item.DebugLine.StartsWith(TEXT("AnimNode_LegIK<"))) Weight = FMath::Max(Weight, Item.AbsoluteWeight);
		if (!FAnimWeight::IsRelevant(Weight)) return false;
	}
	const auto& Nodes = IAnimClassInterface::GetFromClass(Anim->GetClass())->GetAnimNodeProperties();
	TArray<TSharedPtr<FJsonValue>> Active;
	int32 Enabled = 0;
	for (int32 Index : Controls)
	{
		auto* Node = Nodes[Index];
		auto Entry = MakeShared<FJsonObject>();
		Entry->SetNumberField(TEXT("index"), Index);
		Entry->SetStringField(TEXT("type"), Node->Struct->GetName());
		if (Node->Struct == FAnimNode_ApplyMeshSpaceAdditive::StaticStruct())
		{
			const auto* Additive = Node->ContainerPtrToValuePtr<FAnimNode_ApplyMeshSpaceAdditive>(Anim);
			if (!FMath::IsFinite(Additive->ActualAlpha)) return false;
			Entry->SetNumberField(TEXT("cachedAlpha"), Additive->ActualAlpha);
		}
		else if (auto* Alpha = FindFProperty<FFloatProperty>(Node->Struct, TEXT("ActualAlpha")))
		{
			const float Value = Alpha->GetPropertyValue_InContainer(Node->ContainerPtrToValuePtr<void>(Anim));
			Entry->SetNumberField(TEXT("alpha"), Value);
			if (Index == Leg || Index == Placement)
			{
				Entry->SetNumberField(TEXT("branchWeight"), Weight);
				if (FAnimWeight::IsRelevant(Value)) ++Enabled;
			}
		}
		Active.Add(MakeShared<FJsonValueObject>(Entry));
	}
	Row.SetArrayField(Role + TEXT("Controls"), Active);
	return Leg == INDEX_NONE || (Enabled == 2 &&
		RecordInput(Row, *Anim, *Nodes[Placement], TEXT("pre_")) &&
		RecordInput(Row, *Anim, *Nodes[Leg], TEXT("placed_")));
}
}
