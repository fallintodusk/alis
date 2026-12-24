// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "ClipMatrixPose.h"

#include "Animation/AnimClassInterface.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "BlendStack/AnimNode_BlendStack.h"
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
	Row.SetNumberField(TEXT("playingLength"), Sequence->GetPlayLength());
	if (!Active.AnimPlayers.IsEmpty())
	{
		Row.SetBoolField(TEXT("playingLoop"), Active.AnimPlayers[0].IsLooping());
		Row.SetNumberField(TEXT("playingRate"), Active.AnimPlayers[0].GetPlayRate());
	}
	for (const FName Bone : { FName(TEXT("pelvis")), FName(TEXT("head")),
		FName(TEXT("foot_l")), FName(TEXT("foot_r")), FName(TEXT("ball_l")), FName(TEXT("ball_r")) })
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
		Row.SetStringField(TEXT("source_") + Bone.ToString(), Pose.ToString());
		Row.SetNumberField(TEXT("sequence_") + Bone.ToString() + TEXT("_z"), Pose.GetLocation().Z);
	}
}

void RecordMovementInput(FJsonObject& Row, UAnimInstance& Anim)
{
	auto* Props = FindFProperty<FStructProperty>(Anim.GetClass(), TEXT("CharacterProperties"));
	if (!Props) return;
	auto* Base = Props->ContainerPtrToValuePtr<uint8>(&Anim);
	const auto* Fields = Props->Struct.Get();
	if (const auto* Gait = CastField<FByteProperty>(Fields->CustomFindProperty(TEXT("Gait"))))
		Row.SetNumberField(TEXT("gait"), Gait->GetPropertyValue_InContainer(Base));
	if (const auto* Land = CastField<FBoolProperty>(Fields->CustomFindProperty(TEXT("JustLanded"))))
		Row.SetBoolField(TEXT("justLanded"), Land->GetPropertyValue_InContainer(Base));
	const auto* Impact = CastField<FStructProperty>(Fields->CustomFindProperty(TEXT("LandVelocity")));
	if (Impact && Impact->Struct == TBaseStructure<FVector>::Get())
		Row.SetNumberField(TEXT("landVelocityZ"), Impact->ContainerPtrToValuePtr<FVector>(Base)->Z);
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
	// Raw blend-in values describe this stack only. Per-bone profiles and
	// downstream skeletal controls can change the final head transform.
	TArray<TSharedPtr<FJsonValue>> Players;
	for (const auto& Player : Active->AnimPlayers)
	{
		auto Entry = MakeShared<FJsonObject>();
		Entry->SetStringField(TEXT("asset"), GetNameSafe(Player.GetAnimationAsset()));
		Entry->SetNumberField(TEXT("time"), Player.GetAccumulatedTime());
		Entry->SetNumberField(TEXT("blendIn"), Player.GetBlendInWeight());
		Entry->SetNumberField(TEXT("profileBones"), Player.GetBlendInWeightsNum());
		Entry->SetBoolField(TEXT("storedPose"), Player.HasValidPoseContext());
		if (const auto* Asset = Player.GetAnimationAsset(); Asset && Asset->GetSkeleton() && Player.GetBlendInWeightsNum())
		{
			TArray<float, TInlineAllocator<128>> Weights;
			Weights.SetNumUninitialized(Player.GetBlendInWeightsNum());
			Player.GetBlendInWeights(Weights);
			for (FName Bone : { FName(TEXT("root")), FName(TEXT("pelvis")), FName(TEXT("head")) })
			{
				const int32 Index = Asset->GetSkeleton()->GetReferenceSkeleton().FindBoneIndex(Bone);
				if (Weights.IsValidIndex(Index)) Entry->SetNumberField(Bone.ToString(), Weights[Index]);
			}
		}
		Players.Add(MakeShared<FJsonValueObject>(Entry));
	}
	Row.SetArrayField(TEXT("blendStack"), Players);
	RecordMovementInput(Row, *Instance);
	const auto& Result = Active->GetMotionMatchingState().SearchResult;
	Row.SetBoolField(TEXT("motionMirrored"), Result.bIsMirrored);
	Row.SetStringField(TEXT("motionAsset"), Result.SelectedAnim->GetName());
	Row.SetStringField(TEXT("motionDatabase"), GetNameSafe(Result.SelectedDatabase.Get()));
	Row.SetNumberField(TEXT("motionTime"), Result.SelectedTime);
	Row.SetBoolField(TEXT("motionContinuing"), Result.bIsContinuingPoseSearch);
	Row.SetNumberField(TEXT("motionWeight"), Active->GetCachedBlendWeight());
}
