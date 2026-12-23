// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "ClipMatrixPose.h"

#include "Animation/AnimClassInterface.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "PoseSearch/AnimNode_MotionMatching.h"
#include "PoseSearch/PoseSearchDatabase.h"

namespace
{
// Remove root travel before comparing authored vertical posture with the evaluated driver.
void RecordSequence(FJsonObject& Row, const FAnimNode_MotionMatching& Active)
{
	const auto* Sequence = Cast<UAnimSequence>(Active.GetAnimAsset());
	if (!Sequence || !Sequence->GetSkeleton()) return;
	const auto& Skeleton = Sequence->GetSkeleton()->GetReferenceSkeleton();
	const double Time = Active.GetAccumulatedTime();
	if (!FMath::IsFinite(Time) || Time < 0 || Time > Sequence->GetPlayLength()) return;
	const FAnimExtractContext Context(Time);
	Row.SetStringField(TEXT("playingSequence"), Sequence->GetName());
	Row.SetNumberField(TEXT("playingTime"), Time);
	for (const FName Bone : { FName(TEXT("pelvis")), FName(TEXT("head")) })
	{
		int32 Index = Skeleton.FindBoneIndex(Bone);
		if (Index == INDEX_NONE) continue;
		FTransform Pose = FTransform::Identity;
		while (Index > 0)
		{
			FTransform Joint = Skeleton.GetRefBonePose()[Index];
			Sequence->GetBoneTransform(Joint, FSkeletonPoseBoneIndex(Index), Context, false);
			Pose *= Joint;
			Index = Skeleton.GetParentIndex(Index);
		}
		Row.SetNumberField(TEXT("sequence_") + Bone.ToString() + TEXT("_z"), Pose.GetLocation().Z);
	}
}

void RecordMovementInput(FJsonObject& Row, UAnimInstance& Anim)
{
	auto* Props = FindFProperty<FStructProperty>(Anim.GetClass(), TEXT("CharacterProperties"));
	if (!Props) return;
	auto* Base = Props->ContainerPtrToValuePtr<uint8>(&Anim);
	for (TFieldIterator<FProperty> It(Props->Struct); It; ++It)
	{
		const auto Name = It->GetName();
		if (Name.StartsWith(TEXT("Gait_")) || Name == TEXT("Gait"))
		{
			if (auto* Gait = CastField<FByteProperty>(*It))
				Row.SetNumberField(TEXT("gait"), Gait->GetPropertyValue_InContainer(Base));
		}
		if (Name.StartsWith(TEXT("JustLanded_")) || Name == TEXT("JustLanded"))
		{
			if (auto* Land = CastField<FBoolProperty>(*It))
				Row.SetBoolField(TEXT("justLanded"), Land->GetPropertyValue_InContainer(Base));
		}
		if ((Name.StartsWith(TEXT("LandVelocity_")) || Name == TEXT("LandVelocity")) &&
			It->IsA<FStructProperty>() && CastFieldChecked<FStructProperty>(*It)->Struct == TBaseStructure<FVector>::Get())
			Row.SetNumberField(TEXT("landVelocityZ"), It->ContainerPtrToValuePtr<FVector>(Base)->Z);
	}
}
}

void ClipMatrixHelpers::RecordMotionSelection(FJsonObject& Row, USkeletalMeshComponent* Driver, USkeletalMeshComponent* Body)
{
	auto* Instance = Driver ? Driver->GetAnimInstance() : nullptr;
	auto* Graph = Instance ? IAnimClassInterface::GetFromClass(Instance->GetClass()) : nullptr;
	if (!Graph) return;

	for (auto* Mesh : { Driver, Body })
	{
		const FString Prefix = Mesh == Driver ? TEXT("driver_") : TEXT("world_");
		for (const FName Bone : { FName(TEXT("root")), FName(TEXT("pelvis")), FName(TEXT("head")) })
		{
			if (Mesh->GetBoneIndex(Bone) == INDEX_NONE) continue;
			Row.SetNumberField(Prefix + Bone.ToString() + TEXT("_z"), Mesh->GetSocketTransform(Bone, RTS_Actor).GetLocation().Z);
		}
	}

	// Read the graph after evaluation. Dormant branches can retain an earlier search result.
	const FAnimNode_MotionMatching* Active = nullptr;
	for (const FStructProperty* Property : Graph->GetAnimNodeProperties())
	{
		if (!Property->Struct->IsChildOf(FAnimNode_MotionMatching::StaticStruct())) continue;
		const auto* Node = Property->ContainerPtrToValuePtr<FAnimNode_MotionMatching>(Instance);
		if (Node->GetCachedBlendWeight() > 0.f && Node->GetMotionMatchingState().SearchResult.SelectedAnim
			&& (!Active || Node->GetCachedBlendWeight() > Active->GetCachedBlendWeight())) Active = Node;
	}
	if (!Active) return;
	RecordSequence(Row, *Active);
	RecordMovementInput(Row, *Instance);
	const auto& Result = Active->GetMotionMatchingState().SearchResult;
	Row.SetBoolField(TEXT("motionMirrored"), Result.bIsMirrored);
	Row.SetStringField(TEXT("motionAsset"), Result.SelectedAnim->GetName());
	Row.SetStringField(TEXT("motionDatabase"), GetNameSafe(Result.SelectedDatabase.Get()));
	Row.SetNumberField(TEXT("motionTime"), Result.SelectedTime);
	Row.SetBoolField(TEXT("motionContinuing"), Result.bIsContinuingPoseSearch);
	Row.SetNumberField(TEXT("motionWeight"), Active->GetCachedBlendWeight());
}
