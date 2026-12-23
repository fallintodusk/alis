// AnimInstance for LocalBodyMesh - thin orchestrator.
// Owns CopyPose, space conversion, spine yaw. Delegates correction to strategy.

#include "LocalBodyAnimInstance.h"
#include "LocalBodyDebug.h"
#include "FirstPersonProjection.h"
#include "VisualStanceContact.h"
#include "Components/CapsuleComponent.h"
#include "ProjectSkeletalCapabilitiesModule.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Interfaces/IAssemblyViewConfigSource.h"
#include "TimerManager.h"

static constexpr float LowerSpineYaw = .4f;
static constexpr float MiddleSpineYaw = .3f;

static bool ResolveAssemblyViewConfig(AActor* Owner, FAssemblyViewConfig& OutConfig)
{
	if (!Owner)
	{
		return false;
	}

	TArray<UActorComponent*> Components;
	Owner->GetComponents(Components);
	for (UActorComponent* Component : Components)
	{
		if (IAssemblyViewConfigSource* Source = Cast<IAssemblyViewConfigSource>(Component))
		{
			return Source->GetViewConfig(OutConfig);
		}
	}
	return false;
}

static USkeletalMeshComponent* FindCopyPoseSource(AActor* Owner)
{
	if (!Owner) return nullptr;

	static const FName WorldBodyRoleTag(TEXT("AssemblyRole=WorldBody"));
	static const FName LegacyWorldBodyName(TEXT("WorldBodyMesh"));

	TArray<USkeletalMeshComponent*> SkeletalComps;
	Owner->GetComponents<USkeletalMeshComponent>(SkeletalComps);

	for (USkeletalMeshComponent* SKC : SkeletalComps)
	{
		if (SKC->ComponentTags.Contains(WorldBodyRoleTag))
		{
			return SKC->GetSkeletalMeshAsset() && (SKC->GetAnimInstance() || SKC->LeaderPoseComponent.IsValid())
				? SKC : nullptr;
		}
	}
	for (USkeletalMeshComponent* SKC : SkeletalComps)
	{
		if (SKC->GetFName() == LegacyWorldBodyName && SKC->GetSkeletalMeshAsset())
		{
			return SKC;
		}
	}

	return nullptr;
}

// ---------------------------------------------------------------------------
// Proxy
// ---------------------------------------------------------------------------

void FLocalBodyAnimInstanceProxy::Initialize(UAnimInstance* InAnimInstance)
{
	USkeletalMeshComponent* OwnerComp = InAnimInstance->GetSkelMeshComponent();
	if (!OwnerComp) return;

	AActor* Owner = OwnerComp->GetOwner();
	USkeletalMeshComponent* Source = FindCopyPoseSource(Owner);
	CopyPoseNode.SourceMeshComponent = Source;
	SpineLockData = {};

	// Spine yaw nodes (always active)
	auto ConfigureYawNode = [](FAnimNode_ModifyBone& Node, const FName& BoneName)
	{
		Node.BoneToModify.BoneName = BoneName;
		Node.TranslationMode = BMM_Ignore;
		Node.RotationMode = BMM_Additive;
		Node.RotationSpace = BCS_ComponentSpace;
		Node.ScaleMode = BMM_Ignore;
		Node.Alpha = 0.f;
	};
	ConfigureYawNode(Spine01Node, FName("spine_01"));
	ConfigureYawNode(Spine02Node, FName("spine_02"));

	// Base chain: CopyPose -> CS -> Spine01 -> Spine02
	LocalToCSNode.LocalPose.SetLinkNode(&CopyPoseNode);
	Spine01Node.ComponentPose.SetLinkNode(&LocalToCSNode);
	Spine02Node.ComponentPose.SetLinkNode(&Spine01Node);

	// Resolve and initialize the active correction strategy
	ULocalBodyAnimInstance* AnimInst = Cast<ULocalBodyAnimInstance>(InAnimInstance);
	if (AnimInst)
	{
		ActiveCorrection = AnimInst->ResolveCorrection();
	}

	if (ActiveCorrection)
	{
		ActiveCorrection->InitializeNodes(InAnimInstance, &Spine02Node);
		CSToLocalNode.ComponentPose.SetLinkNode(ActiveCorrection->GetOutputNode());
	}
	else
	{
		CSToLocalNode.ComponentPose.SetLinkNode(&Spine02Node);
	}

	FAnimInstanceProxy::Initialize(InAnimInstance);
}

void FLocalBodyAnimInstanceProxy::GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes)
{
	OutNodes.Add(&CopyPoseNode);
	OutNodes.Add(&LocalToCSNode);
	OutNodes.Add(&Spine01Node);
	OutNodes.Add(&Spine02Node);

	if (ActiveCorrection)
	{
		ActiveCorrection->GetNodes(OutNodes);
	}

	OutNodes.Add(&CSToLocalNode);
}

void FLocalBodyAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	// Snapshot targets before the base proxy captures CopyPose for this update.
	auto* AnimInst = CastChecked<ULocalBodyAnimInstance>(InAnimInstance);
	SpineLockData = {};
	AnimInst->PreparePose(DeltaSeconds);
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
#if WITH_DEV_AUTOMATION_TESTS
	CopyFrame = GFrameCounter;
	const auto* Source = CopyPoseNode.SourceMeshComponent.Get();
	SourceRevision = Source ? Source->GetBoneTransformRevisionNumber() : 0;
#endif

	if (!SpineLockData.bValid)
	{
		Spine01Node.Alpha = 0.f;
		Spine02Node.Alpha = 0.f;
		if (ActiveCorrection)
		{
			// Zero the correction by passing invalid data
			FSpineLockData ZeroData;
			ActiveCorrection->Update(ZeroData);
#if WITH_DEV_AUTOMATION_TESTS
			Consumed = ZeroData;
			ConsumedFrame = 0;
#endif
		}
		return;
	}

	// Spine yaw tracking
	const float YawDelta = SpineLockData.YawDeltaDeg;
	Spine01Node.Rotation = FRotator(0.f, YawDelta * LowerSpineYaw, 0.f);
	Spine02Node.Rotation = FRotator(0.f, YawDelta * MiddleSpineYaw, 0.f);
	Spine01Node.Alpha = 1.0f;
	Spine02Node.Alpha = 1.0f;

	// Delegate correction
	if (ActiveCorrection)
	{
		ActiveCorrection->Update(SpineLockData);
#if WITH_DEV_AUTOMATION_TESTS
		Consumed = SpineLockData;
		ConsumedFrame = TargetFrame;
#endif
	}
}

// ---------------------------------------------------------------------------
// ULocalBodyAnimInstance
// ---------------------------------------------------------------------------

ILocalBodyCorrection* ULocalBodyAnimInstance::ResolveCorrection()
{
	// Copy settings to the active correction before returning
	CorrectionTransitionGuard.Settings = TransitionGuardSettings;
	CorrectionAngleClamp.Settings = AngleClampSettings;

	InitializedMode = UpperChainMode;

	switch (UpperChainMode)
	{
	case ELocalBodyUpperChainMode::TransitionGuard:
		return &CorrectionTransitionGuard;
	case ELocalBodyUpperChainMode::AngleClamp:
		return &CorrectionAngleClamp;
	case ELocalBodyUpperChainMode::ChainIK:
		return &CorrectionChainIK;
	case ELocalBodyUpperChainMode::Disabled:
	default:
		return &CorrectionDisabled;
	}
}

void ULocalBodyAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
#if WITH_DEV_AUTOMATION_TESTS
	LastInitialization = GFrameCounter;
	LastEvaluation = 0;
#endif
	const USkeletalMeshComponent* MeshComponent = GetSkelMeshComponent();
	FAssemblyViewConfig ViewConfig;
	if (ResolveAssemblyViewConfig(MeshComponent ? MeshComponent->GetOwner() : nullptr, ViewConfig))
	{
		NeckOffsetFromCamera = ViewConfig.NeckOffsetFromCamera;
	}
	bModeReinitPending = false;
}

FName ULocalBodyAnimInstance::GetCurrentSourceName() const
{
	const auto* Bound = LocalBodyProxy.CopyPoseNode.SourceMeshComponent.Get();
	return Bound ? Bound->GetFName() : NAME_None;
}

void ULocalBodyAnimInstance::PreparePose(float DeltaSeconds)
{
	// Modes own different node chains. Never apply the old targets during a switch.
	if (UpperChainMode != InitializedMode)
	{
		RequestDeferredModeReinitialize();
		return;
	}

	USkeletalMeshComponent* LocalBodyComp = GetSkelMeshComponent();
	AActor* Owner = LocalBodyComp ? LocalBodyComp->GetOwner() : nullptr;
	USkeletalMeshComponent* SourceMesh = FindCopyPoseSource(Owner);

	if (LocalBodyProxy.CopyPoseNode.SourceMeshComponent != SourceMesh)
	{
		LocalBodyProxy.CopyPoseNode.SourceMeshComponent = SourceMesh;
	}

	if (!bEnableSpineLock || !LocalBodyComp || !SourceMesh || bModeReinitPending) return;

	APawn* PawnOwner = Cast<APawn>(Owner);
	if (!PawnOwner)
	{
		LocalBodyProxy.SpineLockData.bValid = false;
		return;
	}

	const FRotator ControlRot = PawnOwner->GetControlRotation();
	const FRotator ActorRot = PawnOwner->GetActorRotation();
	const float YawDelta = FMath::FindDeltaAngleDegrees(ActorRot.Yaw, ControlRot.Yaw);
	if (!FMath::IsFinite(YawDelta) || ControlRot.ContainsNaN()) return;
	const float ClampedYaw = FMath::Clamp(YawDelta, -90.f, 90.f);

	const float ControlPitch = FRotator::NormalizeAxis(ControlRot.Pitch);
	float NeckPitch = 0.f;
	if (ControlPitch < -15.f)
	{
		NeckPitch = FMath::GetMappedRangeValueClamped(
			FVector2D(-15.f, -45.f),
			FVector2D(0.f, -8.f),
			ControlPitch);
	}

	UCameraComponent* Camera = PawnOwner->FindComponentByClass<UCameraComponent>();
	if (!Camera || !Camera->IsRegistered() || !Camera->IsActive()) return;

	const FVector CameraWorld = Camera->GetComponentLocation();
	const FVector NeckTargetWorld = CameraWorld + ActorRot.RotateVector(NeckOffsetFromCamera);
	const FVector NeckTargetCS = LocalBodyComp->GetComponentTransform().InverseTransformPosition(NeckTargetWorld);
	if (NeckTargetCS.ContainsNaN()) return;

	// Save source hand positions before correction (for TwoBoneIK arm restore)
	bool bHandTargetsValid = false;
	FVector HandLTargetCS = FVector::ZeroVector;
	FVector HandRTargetCS = FVector::ZeroVector;
	FVector JointTargetLCS = FVector::ZeroVector;
	FVector JointTargetRCS = FVector::ZeroVector;
	if (SourceMesh && LocalBodyComp)
	{
		const FTransform CompTransform = LocalBodyComp->GetComponentTransform();
		const int32 HandLIdx = SourceMesh->GetBoneIndex(FName("hand_l"));
		const int32 HandRIdx = SourceMesh->GetBoneIndex(FName("hand_r"));
		const int32 LowerArmLIdx = SourceMesh->GetBoneIndex(FName("lowerarm_l"));
		const int32 LowerArmRIdx = SourceMesh->GetBoneIndex(FName("lowerarm_r"));
		if (HandLIdx != INDEX_NONE && HandRIdx != INDEX_NONE &&
			LowerArmLIdx != INDEX_NONE && LowerArmRIdx != INDEX_NONE)
		{
			HandLTargetCS = CompTransform.InverseTransformPosition(
				SourceMesh->GetBoneTransform(HandLIdx).GetLocation());
			HandRTargetCS = CompTransform.InverseTransformPosition(
				SourceMesh->GetBoneTransform(HandRIdx).GetLocation());
			// Elbow targets: use the actual elbow position from source pose
			JointTargetLCS = CompTransform.InverseTransformPosition(
				SourceMesh->GetBoneTransform(LowerArmLIdx).GetLocation());
			JointTargetRCS = CompTransform.InverseTransformPosition(
				SourceMesh->GetBoneTransform(LowerArmRIdx).GetLocation());
			bHandTargetsValid = true;
		}
	}

#if WITH_DEV_AUTOMATION_TESTS
	LocalBodyProxy.TargetFrame = GFrameCounter;
#endif
	// Write base data to proxy
	LocalBodyProxy.SpineLockData.bValid = true;
	LocalBodyProxy.SpineLockData.YawDeltaDeg = ClampedYaw;
	LocalBodyProxy.SpineLockData.NeckPitchDeg = NeckPitch;
	LocalBodyProxy.SpineLockData.NeckTargetCS = NeckTargetCS;
	LocalBodyProxy.SpineLockData.bNeckTargetValid = true;
	LocalBodyProxy.SpineLockData.HandLTargetCS = HandLTargetCS;
	LocalBodyProxy.SpineLockData.HandRTargetCS = HandRTargetCS;
	LocalBodyProxy.SpineLockData.JointTargetLCS = JointTargetLCS;
	LocalBodyProxy.SpineLockData.JointTargetRCS = JointTargetRCS;
	LocalBodyProxy.SpineLockData.bHandTargetsValid = bHandTargetsValid;

	// Let the active correction evaluate and write its results
	ILocalBodyCorrection* Correction = LocalBodyProxy.ActiveCorrection;
	if (Correction && UpperChainMode != ELocalBodyUpperChainMode::Disabled &&
		LocalBodyComp && SourceMesh && Camera)
	{
		FLocalBodyFrameContext Ctx;
		Ctx.ComponentTransform = LocalBodyComp->GetComponentTransform();
		Ctx.CameraTransform = Camera->GetComponentTransform();
		Ctx.CameraWorldPos = CameraWorld;
		Ctx.NeckTargetWorld = NeckTargetWorld;
		Ctx.ControlPitch = ControlPitch;
		Ctx.DeltaSeconds = DeltaSeconds;

		const int32 HeadIdx = SourceMesh->GetBoneIndex(FName("head"));
		if (HeadIdx != INDEX_NONE)
		{
			Ctx.SourceHeadWorld = SourceMesh->GetBoneTransform(HeadIdx).GetLocation();
			Ctx.bHasSourceHead = true;
		}
		const int32 NeckIdx = SourceMesh->GetBoneIndex(FName("neck_01"));
		if (NeckIdx != INDEX_NONE)
		{
			Ctx.SourceNeckWorld = SourceMesh->GetBoneTransform(NeckIdx).GetLocation();
			Ctx.bHasSourceNeck = true;
		}
		const int32 Spine05Idx = SourceMesh->GetBoneIndex(FName("spine_05"));
		if (Spine05Idx != INDEX_NONE)
		{
			Ctx.SourceSpine05World = SourceMesh->GetBoneTransform(Spine05Idx).GetLocation();
			Ctx.bHasSourceSpine05 = true;
		}
		if (UpperChainMode == ELocalBodyUpperChainMode::AngleClamp)
		{
			// Match the two yaw nodes upstream of the downlook correction.
			Ctx.CameraTransform.SetRotation(ControlRot.Quaternion());
			const int32 Pivot = SourceMesh->GetBoneIndex(TEXT("spine_01"));
			const int32 Middle = SourceMesh->GetBoneIndex(TEXT("spine_02"));
			const int32 Root = SourceMesh->GetBoneIndex(TEXT("root"));
			const int32 Left = SourceMesh->GetBoneIndex(TEXT("upperarm_l"));
			const int32 Right = SourceMesh->GetBoneIndex(TEXT("upperarm_r"));
			const int32 LeftClavicle = SourceMesh->GetBoneIndex(TEXT("clavicle_l"));
			const int32 RightClavicle = SourceMesh->GetBoneIndex(TEXT("clavicle_r"));
			if (Pivot != INDEX_NONE && Middle != INDEX_NONE && SourceMesh->GetComponentSpaceTransforms().IsValidIndex(Root)
				&& Left != INDEX_NONE && Right != INDEX_NONE && LeftClavicle != INDEX_NONE && RightClavicle != INDEX_NONE)
			{
				Ctx.SourceRootCS = SourceMesh->GetComponentSpaceTransforms()[Root].GetLocation();
				Ctx.ShouldersWorld[0] = {SourceMesh->GetBoneTransform(LeftClavicle).GetLocation(),
					SourceMesh->GetBoneTransform(Left).GetLocation()};
				Ctx.ShouldersWorld[1] = {SourceMesh->GetBoneTransform(RightClavicle).GetLocation(),
					SourceMesh->GetBoneTransform(Right).GetLocation()};
				Ctx.SourceSpine01World = SourceMesh->GetBoneTransform(Pivot).GetLocation();
				Ctx.bHasSourceSpine01 = true;
				if (!FMath::IsNearlyZero(ClampedYaw))
				{
					const FVector P = Ctx.SourceSpine01World;
					const FVector Q = SourceMesh->GetBoneTransform(Middle).GetLocation();
					const FQuat Lower = FRotator(0, ClampedYaw * LowerSpineYaw, 0).Quaternion();
					const FQuat Both = FRotator(0, ClampedYaw * (LowerSpineYaw + MiddleSpineYaw), 0).Quaternion();
					const FVector Base = P + Lower.RotateVector(Q - P);
					for (auto& Shoulder : Ctx.ShouldersWorld)
					{
						Shoulder.Clavicle = Base + Both.RotateVector(Shoulder.Clavicle - Q);
						Shoulder.UpperArm = Base + Both.RotateVector(Shoulder.UpperArm - Q);
					}
					Ctx.SourceSpine05World = Base + Both.RotateVector(Ctx.SourceSpine05World - Q);
					Ctx.SourceNeckWorld = Base + Both.RotateVector(Ctx.SourceNeckWorld - Q);
					Ctx.SourceHeadWorld = Base + Both.RotateVector(Ctx.SourceHeadWorld - Q);
				}
			}
			Ctx.VerticalHalfFov = FProjectFirstPersonProjection::Resolve(*PawnOwner, *Camera).VerticalHalfFov;
		}

		const ACharacter* CharacterOwner = Cast<ACharacter>(Owner);
		const UCharacterMovementComponent* MoveComp = CharacterOwner
			? CharacterOwner->GetCharacterMovement()
			: nullptr;
#if WITH_DEV_AUTOMATION_TESTS
		auto& Contact = LocalBodyProxy.SpineLockData;
		Contact.StanceOffsetWorld = FVector::ZeroVector;
		Contact.StanceSweeps = 0;
		Contact.bStanceFailed = false;
		Contact.StanceUs = 0.;
#endif
		if (CharacterOwner && UpperChainMode == ELocalBodyUpperChainMode::AngleClamp)
		{
			Ctx.FitTurn = [&](const FQuat& Turn)
			{
#if WITH_DEV_AUTOMATION_TESTS
				const uint64 Start = FPlatformTime::Cycles64();
#endif
				const auto Fit = ProjectVisualStance::Fit(*SourceMesh, *CharacterOwner->GetCapsuleComponent(),
					SourceMesh->GetComponentSpaceTransforms(), &Turn);
				const FVector Shift = SourceMesh->GetComponentTransform().TransformVector(Fit.Offset);
				if (!Fit.bResolved)
					UE_LOG(LogProjectSkeletalCapabilities, Verbose, TEXT("Unresolved turned stance on %s"), *SourceMesh->GetName());
#if WITH_DEV_AUTOMATION_TESTS
				Contact.StanceOffsetWorld = Shift;
				Contact.StanceSweeps = Fit.Sweeps;
				Contact.bStanceFailed = !Fit.bResolved;
				Contact.StanceUs = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Start) * 1000.;
#endif
				return Shift;
			};
		}
		Ctx.HorizontalSpeed = CharacterOwner
			? CharacterOwner->GetVelocity().Size2D()
			: PawnOwner->GetVelocity().Size2D();
		Ctx.bIsFalling = MoveComp && MoveComp->IsFalling();
		Ctx.bIsCrouching = MoveComp && MoveComp->IsCrouching();

		Correction->EvaluateGameThread(Ctx, LocalBodyProxy.SpineLockData);
	}

	// Debug draw
	if (LocalBodyDebug::IsDebugDrawEnabled() && LocalBodyComp)
	{
		FLocalBodyFilterState DebugState;
		if (UpperChainMode == ELocalBodyUpperChainMode::TransitionGuard)
		{
			DebugState.StopGuardAlpha = CorrectionTransitionGuard.State.StopGuardAlpha;
			DebugState.LandingGuardAlpha = CorrectionTransitionGuard.State.LandingGuardAlpha;
			DebugState.StopGuardTimeRemaining = CorrectionTransitionGuard.State.StopGuardTimeRemaining;
			DebugState.LandingGuardTimeRemaining = CorrectionTransitionGuard.State.LandingGuardTimeRemaining;
		}
		LocalBodyDebug::DrawSpineTrackingDebug(
			PawnOwner->GetWorld(),
			PawnOwner,
			SourceMesh,
			LocalBodyComp,
			Camera,
			CameraWorld,
			NeckTargetWorld,
			LocalBodyProxy.SpineLockData.UpperSpineFollowCS,
			LocalBodyProxy.SpineLockData.UpperSpinePitchDeg,
			LocalBodyProxy.SpineLockData.UpperSpineGuardAlpha,
			DebugState);
	}

	if (!bLoggedOnce && SourceMesh && Camera)
	{
		bLoggedOnce = true;
		LocalBodyDebug::LogInitialNeckOffset(SourceMesh, Camera, ActorRot, NeckOffsetFromCamera);
	}
}

#if WITH_DEV_AUTOMATION_TESTS
void ULocalBodyAnimInstance::NativePostEvaluateAnimation()
{
	Super::NativePostEvaluateAnimation();
	LastEvaluation = GFrameCounter;
}
#endif

FAnimInstanceProxy* ULocalBodyAnimInstance::CreateAnimInstanceProxy()
{
	return &LocalBodyProxy;
}

void ULocalBodyAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) {}

void ULocalBodyAnimInstance::RequestDeferredModeReinitialize()
{
	if (bModeReinitPending)
	{
		return;
	}

	USkeletalMeshComponent* MeshComp = GetSkelMeshComponent();
	UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}

	bModeReinitPending = true;
	TWeakObjectPtr<USkeletalMeshComponent> WeakMesh(MeshComp);
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, WeakMesh]()
	{
		bModeReinitPending = false;

		USkeletalMeshComponent* DeferredMesh = WeakMesh.Get();
		if (!DeferredMesh || DeferredMesh->GetAnimInstance() != this)
		{
			return;
		}

		DeferredMesh->InitAnim(true);
	}));
}
