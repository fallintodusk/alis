// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "ClipMatrix/ArmContactEnvelope.h"
#include "ClipMatrix/ContactSurface.h"
#include "ClipMatrix/ClipMatrixHelpers.h"
#include "ClipMatrix/ClipMatrixSampler.h"
#include "ClipMatrix/ClipMatrixReportWriter.h"
#include "Support/CharacterTestArtifactWriter.h"
#include "Support/CharacterTestRunContext.h"
#include "Camera/CameraComponent.h"
#include "DefinitionCharacter.h"
#include "InputKeyEventArgs.h"
#include "VisualBodyContactCapability.h"
#include "Camera/CameraActor.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/PlayerController.h"
#include "SceneView.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "Engine/DirectionalLight.h"
#include "Components/LightComponent.h"
#include "EngineUtils.h"
#include "UnrealClient.h"

namespace ClipMatrixHelpers
{
class FHeroProbe final : public IAutomationLatentCommand
{
	FAutomationTestBase* Test;
	const FString Case;
	const FString Run = ProjectCharacterTest::ResolveCaptureRunId();
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("Validation/ClipMatrix");
	ACharacter* Hero = nullptr;
	APlayerController* PC = nullptr;
	USkeletalMeshComponent* Local = nullptr;
	USkeletalMeshComponent* Source = nullptr;
	UCameraComponent* Camera = nullptr;
	ACameraActor* Observer = nullptr;
	int32 Observations = -1;
	bool bAutoCamera = false;
	FAssemblyViewConfig Authored, Generated;
	FHeroViewReference Reference;
	ELocalBodyUpperChainMode DefaultMode{};
	TArray<TSharedPtr<FJsonValue>> Samples, Images;
	TSet<FString> Errors;
	uint64 Last = 0;
	double Time = 0;
	int32 Stage = 0;
	FVector Origin, Forward;
	float Yaw = 0;
	UStaticMeshComponent* Wall = nullptr;
	UStaticMeshComponent* Roof = nullptr;
	UStaticMeshComponent* Marker = nullptr;
	UStaticMeshComponent* Corner = nullptr;
	TArray<TWeakObjectPtr<ULightComponent>> SunLights;
	UPointLightComponent* Lamp = nullptr;
	int32 ToggleStep = 0;
	const bool bWall;
	TWeakObjectPtr<AWorldSettings> HitchWorld;
	float PreviousMin = 0, PreviousMax = 0;
	static constexpr float HitchSeconds = .328f;
	bool bContact = false, bCrouched = false, bReleased = false;
	enum class EDescent { Interrupt, Wide, Rise, Narrow, Enter, UnderRoof };
	EDescent Descent = EDescent::Interrupt;
	float OriginalFovLock = 0;
	bool bSweepObserved = false;
	FContactSurface WorldSurface, OwnerSurface;
	float MaxRawError = 0;
	float MaxYaw = 0;
	bool bImagePending = false;
	FVector OriginalEye;
	int32 Trial = 0;

	void Require(bool bOK, const FString& Message)
	{
		if (!bOK && !Errors.Contains(Message))
		{
			Errors.Add(Message);
			Test->AddError(Message);
		}
	}

	UStaticMeshComponent* Block(const FVector& Center, const FVector& Extent)
	{
		auto* Mesh = NewObject<UStaticMeshComponent>(Hero->GetWorld()->GetWorldSettings());
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Mesh->SetWorldTransform(FTransform(FRotator(0,Yaw,0), Center, Extent / 50));
		Mesh->SetCollisionProfileName(TEXT("BlockAll"));
		Mesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		Mesh->RegisterComponent();
		return Mesh;
	}

	void RestoreTickLimits()
	{
		if (auto* Settings = HitchWorld.Get())
		{
			Settings->MinUndilatedFrameTime = PreviousMin;
			Settings->MaxUndilatedFrameTime = PreviousMax;
		}
		HitchWorld.Reset();
	}

	void BeginStep()
	{
		Time = 0;
		const bool bPose = Case == TEXT("PoseDirections");
		const float Pitch = bWall ? (Stage == 2 ? -50.f : 0.f) : -79.f;
		PC->SetControlRotation(FRotator(Pitch, Yaw + (Stage == 1 ? 35.f : 0.f), 0));
		if (bWall)
		{
			if (Stage == 0)
			{
				Wall = Block(Origin + Forward * 56, FVector(1, 200, 190));
				Marker = Block(Origin + Forward * 90, FVector(2, 200, 190));
				Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				auto* Shape = LoadObject<UMaterialInterface>(nullptr,
					TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
				if (auto* Material = Marker->CreateDynamicMaterialInstance(0,Shape))
				{
					Material->SetVectorParameterValue(TEXT("Color"),FLinearColor(1,0,1));
				}
			}
			if (Stage == 1)
			{
				const FVector Right = FVector::UpVector ^ Forward;
				Corner = Block(Origin + Right * 46, FVector(120,1,190));
			}
			if (Stage == 4 && Roof) { Roof->DestroyComponent(); Roof = nullptr; PC->PlayerCameraManager->SetFOV(90); }
			if (Stage == 5 && Wall) { Wall->DestroyComponent(); Wall = nullptr; }
		}
		if (bPose)
		{
			// Grounded movement normally snaps the actor to control yaw.
			Hero->GetCharacterMovement()->bUseControllerDesiredRotation = Stage != 1;
			if (auto* Anim = Cast<ULocalBodyAnimInstance>(Local->GetAnimInstance()))
			{
				Anim->bEnableSpineLock = Stage != 0 && Stage != 4;
				Anim->UpperChainMode = Stage == 1 ? ELocalBodyUpperChainMode::Disabled : DefaultMode;
			}
		}
		if (bPose && Stage == 5) Hero->Jump();
		if (Stage == 2) Hero->Crouch();
		if (Stage == 3)
		{
			Hero->UnCrouch();
			if (Case == TEXT("BlockedStandHitch"))
			{
				// Pin only this world's next simulation tick. Screenshot readback
				// contributes a variable delay to the application clock.
				auto* Settings = Hero->GetWorld()->GetWorldSettings();
				HitchWorld = Settings;
				PreviousMin = Settings->MinUndilatedFrameTime;
				PreviousMax = Settings->MaxUndilatedFrameTime;
				Settings->MinUndilatedFrameTime = Settings->MaxUndilatedFrameTime = HitchSeconds;
			}
		}
		if (Case == TEXT("BodyPresentation") && Stage == 3)
		{
			for (TActorIterator<ADirectionalLight> It(Hero->GetWorld()); It; ++It)
			{
				if (auto* Light = It->GetLightComponent(); Light && Light->IsVisible())
				{
					SunLights.Add(Light);
					Light->SetVisibility(false);
				}
			}
			Lamp = NewObject<UPointLightComponent>(Hero->GetWorld()->GetWorldSettings());
			Lamp->SetMobility(EComponentMobility::Movable);
			Lamp->SetWorldLocation(Origin - Forward * 85 + FVector(0,0,215));
			Lamp->SetIntensity(22000);
			Lamp->SetCastShadows(true);
			Lamp->RegisterComponent();
		}
		if (Case == TEXT("BodyPresentation") && Stage == 4) PC->SetControlRotation(FRotator(-79,Yaw+35,0));
		if (Case == TEXT("BodyPresentation") && Stage == 5) Hero->Crouch();
	}

	void MeasurePose(const FFrameSample& Sample)
	{
		auto* Anim = CastChecked<ULocalBodyAnimInstance>(Local->GetAnimInstance());
		Require(Sample.SourceRevision == Sample.FinalRevision, TEXT("WorldBody changed after copy capture"));
		if (Stage == 0 || Stage == 4)
		{
			Require(!Sample.bTargetValid, TEXT("Disabled correction consumed a target"));
			const auto& A = Source->GetComponentSpaceTransforms();
			const auto& B = Local->GetComponentSpaceTransforms();
			Require(A.Num() == B.Num() && A.Num() > 0, TEXT("Incomplete raw copy"));
			for (int32 I=0; I<FMath::Min(A.Num(), B.Num()); ++I)
			{
				MaxRawError = FMath::Max(MaxRawError, float(FVector::Distance(A[I].GetLocation(),B[I].GetLocation())));
				Require(A[I].Equals(B[I],0.01), TEXT("Raw CopyPose differs from WorldBody"));
			}
		}
		else
		{
			Require(Sample.bValidPose, TEXT("Stale, absent or incorrect evaluated target"));
			Require(Anim->GetBoundMode() == (Stage == 1 ? ELocalBodyUpperChainMode::Disabled : DefaultMode),
				TEXT("Wrong evaluated mode"));
			if (Stage == 1) MaxYaw = FMath::Max(MaxYaw, FMath::Abs(Anim->GetPoseDiagnostics().Consumed.YawDeltaDeg));
		}
		for (FString Side : { FString(TEXT("l")), FString(TEXT("r")) })
		{
			const FName Hand(*(TEXT("hand_")+Side));
			const FName Elbow(*(TEXT("lowerarm_")+Side));
			const FTransform A = Source->GetSocketTransform(Hand);
			const FTransform B = Local->GetSocketTransform(Hand);
			if (Stage != 1)
			{
				const auto& Pose = Anim->GetPoseDiagnostics().Consumed;
				const FQuat Basis = Local->GetComponentQuat();
				const FQuat Turn = Basis * Pose.TorsoRotationCS * Basis.Inverse();
				const FVector Pivot = Source->GetSocketLocation(TEXT("spine_01"));
				const FVector Middle = Source->GetSocketLocation(TEXT("spine_02"));
				const FName Clavicle(*(TEXT("clavicle_")+Side));
				const FQuat SpineYaw = FRotator(0, Pose.YawDeltaDeg * .7, 0).Quaternion();
				const FQuat Lower = FRotator(0, Pose.YawDeltaDeg * .4, 0).Quaternion();
				const FVector WorldClavicle = Source->GetSocketLocation(Clavicle);
				const FVector Lever = Lower.RotateVector(Middle - Pivot) + SpineYaw.RotateVector(WorldClavicle - Middle);
				const FVector Shoulder = Pivot + Turn.RotateVector(Lever);
				auto Expected = [&](FTransform T)
				{
					T.SetLocation(Shoulder + SpineYaw.RotateVector(T.GetLocation() - WorldClavicle));
					T.SetRotation(SpineYaw * T.GetRotation());
					return T;
				};
				Require(Expected(A).Equals(B,0.01), Side + TEXT(" wrist diverged from shoulder motion"));
				Require(Expected(Source->GetSocketTransform(Elbow)).Equals(Local->GetSocketTransform(Elbow),0.01),
					Side + TEXT(" elbow diverged from shoulder motion"));
				Require(Expected(Source->GetSocketTransform(Clavicle)).Equals(Local->GetSocketTransform(Clavicle),0.01),
					Side + TEXT(" clavicle failed to preserve the copied arm direction"));
				Require(Sample.CorrectedNeckChainErrorDist < .01f,TEXT("Local correction changed neck length"));
			}
		}
	}

	// Interrupt a free descent, then move the lintel over the shortened capsule
	// while the eye is still above it. Keep the same blocker for the denied stand.
	void AdvanceDescent()
	{
		auto* Manager = PC->PlayerCameraManager.Get();
		if (Descent == EDescent::Interrupt && Hero->bIsCrouched && Reference.Height <= 133)
		{
			Manager->SetFOV(105);
			Descent = EDescent::Wide;
		}
		else if (Descent == EDescent::Wide && Reference.Height <= 120)
		{
			Require(Reference.Height > 105, TEXT("Crouch already settled before reversal"));
			Hero->UnCrouch();
			Descent = EDescent::Rise;
		}
		else if (Descent == EDescent::Rise && !Hero->bIsCrouched && Reference.Height >= 137)
		{
			Manager->SetFOV(90);
			Descent = EDescent::Narrow;
		}
		else if (Descent == EDescent::Narrow && Reference.Height >= 161)
		{
			Hero->Crouch();
			Descent = EDescent::Enter;
		}
		else if (Descent == EDescent::Enter && Hero->bIsCrouched)
		{
			Manager->SetFOV(105);
			Roof = Block(Origin + FVector(0,0,40), FVector(90,90,2));
			Descent = EDescent::UnderRoof;
		}
	}

	void MeasureContact(FJsonObject& Row, double FreeEyeZ)
	{
		auto* Player = PC->GetLocalPlayer();
		FSceneViewProjectionData View;
		if (!Player || !Player->ViewportClient || !Player->GetProjectionData(Player->ViewportClient->Viewport,View))
		{
			Require(false,TEXT("Missing viewport projection"));
			return;
		}
		const auto Inverse = View.ComputeViewProjectionMatrix().Inverse();
		const FVector Right = FVector::UpVector ^ Forward;
		const FPlane FrontFace(Origin + Forward * 55., -Forward);
		const FPlane SideFace(Origin + Right * 45., -Right);
		double SideClearance = SideFace.PlaneDot(View.ViewOrigin);
		double Clearance = FrontFace.PlaneDot(View.ViewOrigin);
		double Ceiling = Origin.Z + 38 - View.ViewOrigin.Z;
		for (int X : {-1,1}) for (int Y : {-1,1})
		{
			const FVector4 P = Inverse.TransformFVector4(FVector4(X,Y,1,1));
			Require(P.W > 0, TEXT("Invalid near corner"));
			if (P.W <= 0) continue;
			const FVector Point = FVector(P) / P.W;
			Clearance = FMath::Min(Clearance, FrontFace.PlaneDot(Point));
			SideClearance = FMath::Min(SideClearance, SideFace.PlaneDot(Point));
			Ceiling = FMath::Min(Ceiling, Origin.Z + 38 - Point.Z);
		}
		const double Distance = FrontFace.PlaneDot(Hero->GetActorLocation());
		Row.SetBoolField(TEXT("frontBlocked"), Wall != nullptr);
		Row.SetBoolField(TEXT("sideBlocked"), Corner != nullptr);
		Row.SetNumberField(TEXT("wallDistance"),Distance);
		Row.SetNumberField(TEXT("nearClearance"),Clearance);
		Row.SetNumberField(TEXT("ceilingClearance"),Ceiling);
		Row.SetNumberField(TEXT("eyeZ"), View.ViewOrigin.Z);
		Row.SetNumberField(TEXT("dt"), FApp::GetDeltaTime());
		Row.SetStringField(TEXT("manager"),PC->PlayerCameraManager->GetCameraLocation().ToString());
		Row.SetStringField(TEXT("eye"), View.ViewOrigin.ToString());
		Row.SetNumberField(TEXT("halfHeight"),Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		if (Corner)
		{
			Row.SetNumberField(TEXT("sideClearance"), SideClearance);
			Require(SideClearance > 0, TEXT("Camera or near plane crossed the corner"));
		}
		for (auto* Mesh : { Source, Local })
		{
			const FString Prefix = Mesh == Source ? TEXT("world_") : TEXT("local_");
			for (const FString& Side : { FString(TEXT("l")), FString(TEXT("r")) })
			{
				FArmContactEnvelope Arm;
				if (!FArmContactEnvelope::Read(*Mesh, Side, Arm))
				{
					Require(false, Prefix + Side + TEXT(" missing arm geometry"));
					continue;
				}
				Row.SetNumberField(Prefix + TEXT("upperLength_") + Side, Arm.UpperLength());
				Row.SetNumberField(Prefix + TEXT("lowerLength_") + Side, Arm.LowerLength());
				Row.SetNumberField(Prefix + TEXT("radius_") + Side, Arm.Radius());
				auto Measure = [&](const FString& Key, const FPlane& Face)
				{
					Row.SetNumberField(Key + TEXT("hand_") + Side, Face.PlaneDot(Arm.Wrist));
					Row.SetNumberField(Key + TEXT("lowerarm_") + Side, Face.PlaneDot(Arm.Elbow));
					Require(Arm.Clears(Face), Key + Side + TEXT(" joint sphere crossed the blocker"));
				};
				if (Wall) Measure(Prefix, FrontFace);
				if (Corner) Measure(TEXT("side_") + Prefix, SideFace);
			}
		}
		if (Wall)
		{
			Require(Clearance > 0,TEXT("Camera or near plane crossed the blocking wall"));
			bContact |= Distance < 24 && Distance > 22.9 && Hero->GetVelocity().Size2D() < 1;
		}
		Row.SetBoolField(TEXT("underRoof"), Roof != nullptr);
		if (Roof)
		{
			const auto* Pawn = Cast<ADefinitionCharacter>(Hero);
			const bool bHit = Pawn && Pawn->LastStanceSweepHitFrame == GFrameCounter;
			const double GapWithoutSweep = Ceiling + View.ViewOrigin.Z - FreeEyeZ;
			Row.SetNumberField(TEXT("freeCeilingClearance"), GapWithoutSweep);
			Row.SetBoolField(TEXT("sweepHit"), bHit);
			bSweepObserved |= Stage == 2 && bHit && GapWithoutSweep < 0 && Ceiling > 0;
			Require(Ceiling > 0 && Hero->bIsCrouched,TEXT("Descent or blocked stand exposed the ceiling"));
		}
		// Cancel a blocked stand with the mapped action, then ask to stand again.
		if (Stage == 3 && ToggleStep < 4 && Time >= .10 * (ToggleStep + 1))
		{
			if (ToggleStep == 0) Require(!Hero->GetCharacterMovement()->bWantsToCrouch, TEXT("Missing pending stand"));
			if (ToggleStep == 2) Require(Hero->GetCharacterMovement()->bWantsToCrouch, TEXT("Crouch did not cancel pending stand"));
			PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftControl,
				ToggleStep % 2 == 0 ? IE_Pressed : IE_Released, 1.f));
			++ToggleStep;
		}
		if (Stage == 2) AdvanceDescent();
		if (Stage == 4 && Time > 0.3) Require(!Hero->bIsCrouched, TEXT("Did not stand after clearance"));
		if (!Wall && Distance < 0 && !bReleased)
		{
			bReleased = true;
			Hero->GetCharacterMovement()->StopMovementImmediately();
		}
	}
	void MeasureLegs(FJsonObject& Row, bool bPose)
	{
		auto* Driver = FindMeshByRole(Hero, TEXT("DriverBody"));
		if (!Driver || Driver->GetBoneIndex(TEXT("head")) == INDEX_NONE)
		{
			Require(false, TEXT("Missing driver head input"));
			return;
		}
		Row.SetNumberField(TEXT("driverHeadZ"), Driver->GetSocketLocation(TEXT("head")).Z);
		Row.SetNumberField(TEXT("worldHeadZ"), Source->GetSocketLocation(TEXT("head")).Z);
		Row.SetNumberField(TEXT("actorZ"), Hero->GetActorLocation().Z);
		// Compare absolute heights against the flat map floor across the crouch change.
		for (auto* Mesh : { Driver, Source, Local })
		{
			const FString Key = Mesh == Driver ? TEXT("driver") : Mesh == Source ? TEXT("world") : TEXT("local");
			Row.SetNumberField(Key + TEXT("MeshZ"), Mesh->GetComponentLocation().Z);
			for (FName Bone : { FName("foot_l"), FName("foot_r"), FName("calf_l"), FName("calf_r") })
			{
				const int32 BoneIndex = Mesh->GetBoneIndex(Bone);
				if (BoneIndex == INDEX_NONE || !Mesh->RequiredBones.Contains(BoneIndex))
				{
					Require(false, TEXT("Missing leg input on ") + Key);
					continue;
				}
				const double Height = Mesh->GetSocketLocation(Bone).Z;
				Row.SetNumberField(Key + TEXT("_") + Bone.ToString(), Height);
				if (bPose && Stage == 2 && Time > .4)
				{
					Require(Height > 0, Key + TEXT(" joint below floor: ") + Bone.ToString());
				}
			}
		}
	}

	void MeasureBody()
	{
		auto* Head = FindMeshByRole(Hero,TEXT("Head"));
		Require(Head && Head->LeaderPoseComponent.Get() == Source, TEXT("Missing world head leader"));
		Require(Local->bOnlyOwnerSee && Local->FirstPersonPrimitiveType == EFirstPersonPrimitiveType::FirstPerson,
			TEXT("Incorrect LocalBody representation"));
		for (auto* Mesh : { Head, Source })
		{
			Require(Mesh && Mesh->bOwnerNoSee && Mesh->CastShadow && Mesh->bCastDynamicShadow
				&& Mesh->FirstPersonPrimitiveType == EFirstPersonPrimitiveType::WorldSpaceRepresentation,
				TEXT("Incomplete world representation: ") + GetNameSafe(Mesh));
		}
	}

	void Capture(int32 Index)
	{
		const FString Image = FString::Printf(TEXT("%s_%s_%d.png"),*Run,*Case,Index);
		Images.Add(MakeShared<FJsonValueString>(Image));
		FScreenshotRequest::RequestScreenshot(Dir / Image,false,false);
		bImagePending = true;
	}

	bool RunTrial()
	{
		auto* Anim = Cast<ULocalBodyAnimInstance>(Local->GetAnimInstance());
		if (!Anim || !HasPoseInputs(Hero,Local))
		{
			Require(false,TEXT("Trial lost owner animation"));
			return Finish();
		}
		if (Trial == 8)
		{
			Camera->SetRelativeLocation(OriginalEye);
			Anim->NeckOffsetFromCamera = Generated.NeckOffsetFromCamera;
			Anim->bEnableSpineLock = true;
			return Finish();
		}
		// Isolate each axis before comparing unmodified pose at the combined inset.
		const bool bLow = Trial >= 4;
		FVector Eye = Authored.RelativeOffset;
		if (Trial == 1 || Trial == 2 || Trial == 3 || Trial == 7) Eye.X = 11;
		if (Trial >= 5) Eye.Z = 45;
		FVector Neck = Authored.NeckOffsetFromCamera;
		if (Trial == 2 || Trial == 6) Neck -= Eye - Authored.RelativeOffset;
		const bool bRaw = Trial == 3 || Trial == 7;
		if (Time == 0)
		{
			if (bLow) Hero->Crouch(); else Hero->UnCrouch();
			PC->SetControlRotation(FRotator(-79,Yaw,0));
			Anim->bEnableSpineLock = !bRaw;
			Anim->NeckOffsetFromCamera = Neck;
			Time = 0.001;
			return false;
		}
		Camera->SetRelativeLocation(Eye);
		Time += FMath::Min(0.033, FApp::GetDeltaTime());
		if (Time < 0.6) return false;
		auto Sample = CollectSample(Hero,Local,PC,Trial,Time,-79,Neck,Eye);
		Require(Hero->bIsCrouched == bLow && Sample.ExpectedEye.Equals(Sample.CameraWorldPos,0.1)
			&& (bRaw ? Sample.HasCurrentEvaluation() && !Sample.bTargetValid : Sample.bValidPose), TEXT("Trial stance, offset or target mismatch"));
		auto Row = ParseSampleJson(Sample,GPhases,GNumPhases);
		Row->RemoveField(TEXT("phaseName"));
		Row->SetNumberField(TEXT("trial"),Trial);
		Row->SetStringField(TEXT("expectedOffset"), Eye.ToString());
		Row->SetStringField(TEXT("neckOffset"), Neck.ToString());
		Samples.Add(MakeShared<FJsonValueObject>(Row));
		Capture(8 + Trial++);
		Time = 0;
		return false;
	}

	bool Finish()
	{
		if (bWall && PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetFOV(OriginalFovLock);
		if (Observer) Observer->Destroy();
		if (Marker) Marker->DestroyComponent();
		if (Corner) Corner->DestroyComponent();
		for (auto Light : SunLights) if (Light.IsValid()) Light->SetVisibility(true);
		if (Wall) Wall->DestroyComponent();
		if (Roof) Roof->DestroyComponent();
		if (Lamp) Lamp->DestroyComponent();
		if (Hero)
		{
			Hero->GetCharacterMovement()->bUseControllerDesiredRotation = true;
			Hero->UnCrouch();
			if (PC) PC->SetControlRotation(FRotator(0,Yaw,0));
		}
		if (bWall)
		{
			Require(WorldSurface.Measure(*Source, TEXT("world_"), Samples, *Test), TEXT("Missing world skin evidence"));
			Require(OwnerSurface.Measure(*Local, TEXT("local_"), Samples, *Test), TEXT("Missing owner skin evidence"));
			Require(bSweepObserved, TEXT("No sweep stopped an obstructed descending eye"));
			Require(bContact && bReleased && ToggleStep == 4,TEXT("Missing blocked motion, stance toggle or open control"));
			// Decode screenshots after movement so image readback cannot distort the next stance step.
			for (int32 Index = 0; Index < Images.Num(); ++Index)
			{
				FImage Pixels;
				const FString Path = Dir / Images[Index]->AsString();
				if (FImageUtils::LoadImage(*Path, Pixels))
				{
					int32 Marked = 0;
					for (int32 Y=0; Y<Pixels.SizeY; Y+=4)
					{
						for (int32 X=0; X<Pixels.SizeX; X+=4)
						{
							const FLinearColor C = Pixels.GetOnePixelLinear(X,Y);
							if (C.R > .15f && C.B > .15f && C.G < FMath::Min(C.R,C.B)*.4f) ++Marked;
						}
					}
					Require(Index == 5 ? Marked > 100 : Marked == 0, FString::Printf(
						TEXT("Unexpected marker count %d at step %d"),Marked,Index));
				}
				else Require(false,TEXT("Unreadable contact image"));
			}
		}
		if (Case == TEXT("PoseDirections")) Require(MaxYaw > 1,TEXT("Missing yaw control"));
		Require(bCrouched, TEXT("No crouch observed"));
		auto Root = MakeShared<FJsonObject>();
		if (bWall)
		{
			auto* Capability = Hero->FindComponentByClass<UVisualBodyContactCapability>();
			const auto Profile = Capability ? Capability->EndContactProfile() : FProjectContactProfile{};
			auto Record = [&](const TCHAR* Role, const FProjectContactTotals& Stats)
			{
				const FString Details = Stats.Describe(Role);
				Test->AddInfo(Details);
				Require(Stats.IsClear() && Stats.ContactPoses > 0, Details);
				auto Report = MakeShared<FJsonObject>();
				Report->SetNumberField(TEXT("poses"), Stats.Poses);
				Report->SetNumberField(TEXT("freePoses"), Stats.FreePoses);
				Report->SetNumberField(TEXT("contactPoses"), Stats.ContactPoses);
				Report->SetNumberField(TEXT("skippedPoses"), Stats.SkippedPoses);
				Report->SetNumberField(TEXT("missingArms"), Stats.MissingArms);
				Report->SetNumberField(TEXT("skippedArms"), Stats.SkippedArms);
				Report->SetNumberField(TEXT("initialOverlaps"), Stats.InitialOverlaps);
				Report->SetNumberField(TEXT("unresolved"), Stats.Unresolved);
				Report->SetNumberField(TEXT("sweeps"), Stats.Sweeps);
				Report->SetNumberField(TEXT("maxSweeps"), Stats.MaxSweeps);
				Report->SetNumberField(TEXT("stanceSweeps"), Stats.StanceSweeps);
				Report->SetNumberField(TEXT("stanceOverlaps"), Stats.StanceOverlaps);
				Report->SetNumberField(TEXT("stancePenetrations"), Stats.StancePenetrations);
				Report->SetNumberField(TEXT("supportQueries"), Stats.SupportQueries);
				Report->SetNumberField(TEXT("maxStanceSweeps"), Stats.MaxStanceSweeps);
				Report->SetNumberField(TEXT("visitedBones"), Stats.VisitedBones);
				Report->SetNumberField(TEXT("freeUs"), Stats.FreeUs);
				Report->SetNumberField(TEXT("contactUs"), Stats.ContactUs);
				Report->SetNumberField(TEXT("peakUs"), Stats.PeakUs);
				Root->SetObjectField(Role, Report);
			};
			Record(TEXT("contactWorld"), Profile.World);
			Record(TEXT("contactOwner"), Profile.Owner);
			Require(Profile.World.FreePoses > 0, TEXT("Missing free-space arm contact control"));
		}
		Root->SetStringField(TEXT("case"), Case);
		Root->SetStringField(TEXT("runId"), Run);
		Root->SetStringField(TEXT("authoredEye"), Authored.RelativeOffset.ToString());
		Root->SetStringField(TEXT("generatedEye"), Generated.RelativeOffset.ToString());
		Root->SetStringField(TEXT("authoredNeck"), Authored.NeckOffsetFromCamera.ToString());
		Root->SetStringField(TEXT("generatedNeck"), Generated.NeckOffsetFromCamera.ToString());
		for (const TCHAR* Name : { TEXT("r.FirstPerson.Shadow.Virtual.Clipmap"), TEXT("r.FirstPerson.SelfShadow"),
			TEXT("r.FirstPerson.SelfShadow.LightTypes"), TEXT("r.Shadow.Virtual.Enable"), TEXT("r.RayTracing"),
			TEXT("r.Lumen.HardwareRayTracing"), TEXT("r.AntiAliasingMethod"), TEXT("r.MotionBlurQuality") })
		{
			const auto* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
			Root->SetStringField(Name, Variable ? Variable->GetString() : TEXT("unavailable"));
		}
		Root->SetNumberField(TEXT("maxRawErrorCm"), MaxRawError);
		Root->SetNumberField(TEXT("maxYaw"), MaxYaw);
		Root->SetArrayField(TEXT("samples"), Samples);
		Root->SetArrayField(TEXT("images"), Images);
		FString Json;
		FJsonSerializer::Serialize(Root,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json));
		ProjectCharacterTest::SaveArtifact(*Test,Json,Dir / (Run + TEXT("_") + Case + TEXT(".json")));
		return true;
	}

public:
	FHeroProbe(FAutomationTestBase* InTest, const FString& InCase)
		: Test(InTest), Case(InCase), bWall(InCase == TEXT("ViewContact") || InCase == TEXT("BlockedStandHitch")) {}

	virtual ~FHeroProbe() override { RestoreTickLimits(); }

	virtual bool Update() override
	{
		if (GFrameCounter == Last) return false;
		Last = GFrameCounter;
		const bool bHitch = HitchWorld.IsValid();
		if (bHitch) RestoreTickLimits();
		if (bImagePending)
		{
			if (FScreenshotRequest::IsScreenshotRequested()) return false;
			bImagePending = false;
			if (Stage < 6) BeginStep();
			return false;
		}
		if (Stage == 9) return RunTrial();
		Time += FMath::Min(0.033, FApp::GetDeltaTime());
		if (!Hero)
		{
			for (const auto& Context : GEngine->GetWorldContexts())
			{
				if (Context.WorldType != EWorldType::Game || !Context.World()) continue;
				PC = Context.World()->GetFirstPlayerController();
				auto* Pawn = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
				Local = FindOwnerVisibleMesh(Pawn);
				if (!Pawn || !HasPoseInputs(Pawn,Local) || Time < .5) continue;
				Hero = Pawn;
				Source = BoundSource(Local);
				Camera = Hero->FindComponentByClass<UCameraComponent>();
				if (!Camera || !LoadHeroView(Hero, Authored, Generated))
				{
					Test->AddError(TEXT("Missing camera or invalid Hero view"));
					return true;
				}
				DefaultMode = CastChecked<ULocalBodyAnimInstance>(Local->GetAnimInstance())->UpperChainMode;
				Origin = Hero->GetActorLocation();
				Yaw = Hero->GetActorRotation().Yaw;
				Forward = FRotator(0,Yaw,0).Vector();
				if (bWall)
				{
					auto* Capability = Hero->FindComponentByClass<UVisualBodyContactCapability>();
					if (!Test->TestNotNull(TEXT("Missing arm contact capability"), Capability)) return true;
					OriginalFovLock = PC->PlayerCameraManager->GetLockedFOV();
					PC->PlayerCameraManager->SetFOV(90);
					Capability->BeginContactProfile();
				}
				IFileManager::Get().MakeDirectory(*Dir,true);
				BeginStep();
				return false;
			}
			if (Time < 10) return false;
			Test->AddError(TEXT("No usable Hero pose"));
			return true;
		}
		if (Stage == 6 && Case == TEXT("BodyPresentation"))
		{
			if (Time < 0.2) return false;
			Observer = Hero->GetWorld()->SpawnActor<ACameraActor>();
			if (!Observer)
			{
				Require(false, TEXT("Missing external camera"));
				return Finish();
			}
			bAutoCamera = PC->bAutoManageActiveCameraTarget;
			PC->bAutoManageActiveCameraTarget = false;
			PC->UnPossess();
			const FVector Target = Hero->GetActorLocation();
			const FVector Position = Target + Forward * 210 + FVector(0, 0, 30);
			Observer->SetActorLocationAndRotation(Position, (Target - Position).Rotation());
			Require(!Local->GetAnimInstance(), TEXT("Owner animation remained after unpossess"));
			MeasureBody();
			Stage = 7;
			Time = 0;
			return false;
		}
		if (Stage == 7)
		{
			if (Observations == -1)
			{
				if (Time < 0.1) return false;
				PC->SetViewTarget(Observer);
				++Observations;
				return false;
			}
			if (Observations == 0 && Time > .5)
			{
				Require(PC->GetViewTarget() == Observer, FString::Printf(
					TEXT("Expected external front camera, got %s"), *GetNameSafe(PC->GetViewTarget())));
				Capture(6);
				++Observations;
				return false;
			}
			if (Observations == 1)
			{
				const FVector Target = Hero->GetActorLocation();
				const FVector Position = Target + (FVector::UpVector ^ Forward) * 210 + FVector(0, 0, 20);
				Observer->SetActorLocationAndRotation(Position, (Target - Position).Rotation());
				++Observations;
				return false;
			}
			if (Observations == 2 && Time > 1.5)
			{
				Require(!Local->GetAnimInstance() && PC->GetViewTarget() == Observer, TEXT("Wrong external side view"));
				Capture(7);
				++Observations;
				return false;
			}
			if (Time < 3.25) return false;
			PC->bAutoManageActiveCameraTarget = bAutoCamera;
			PC->Possess(Hero);
			PC->SetViewTarget(Hero);
			Observer->Destroy();
			Observer = nullptr;
			Stage = 8;
			Time = 0;
			return false;
		}
		if (Stage == 8)
		{
			if (Time < 0.25) return false;
			Require(HasPoseInputs(Hero,Local),TEXT("Local pose missing on late possession"));
			MeasureBody();
			OriginalEye = Camera->GetRelativeLocation();
			Stage = 9;
			Time = 0;
			return false;
		}
		if (Stage == 6)
		{
			if (FScreenshotRequest::IsScreenshotRequested() && Time < 3) return false;
			return Finish();
		}
		if (!HasPoseInputs(Hero,Local))
		{
			if (Time < 0.2) return false;
			Require(false,TEXT("Lost bound source or required pose inputs"));
			return Finish();
		}
		if (bWall && Stage != 5)
		{
			Hero->AddMovementInput(Forward);
			if (Stage == 1 || Stage == 2)
			{
				Hero->AddMovementInput(FVector::UpVector ^ Forward, Stage == 1 ? 1.f : -0.25f);
			}
		}
		if (bWall && Stage == 5 && !bReleased) Hero->AddMovementInput(Forward);
		const bool bPose = Case == TEXT("PoseDirections");
		if (bPose && (Stage == 2 || Stage == 3)) Hero->AddMovementInput(Forward);
		bCrouched |= Hero->bIsCrouched;
		FVector Expected = Reference.Step(Hero);
		const float Fov = PC->PlayerCameraManager->GetFOVAngle();
		if (bWall && Fov == 105) Expected.X = 8;
		const double FreeEyeZ = Hero->GetActorLocation().Z + Expected.Z;
		if (Roof)
		{
			// At 105 degrees the desktop near sphere needs 11 cm below the 38 cm lintel.
			Expected.Z = FMath::Min(Expected.Z, Origin.Z + 27 - Hero->GetActorLocation().Z);
			Reference.Height = Expected.Z + Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		}
		const FFrameSample Sample = CollectSample(Hero,Local,PC,Stage,float(Time),
			PC->GetControlRotation().Pitch,Authored.NeckOffsetFromCamera,Expected);
		Require(Sample.HasCurrentEvaluation(), TEXT("Stale pose evaluation"));
		if (!bPose) Require(Sample.bValidPose, TEXT("Missing current pose or incorrect eye"));
		auto Row = ParseSampleJson(Sample,GPhases,GNumPhases);
		Row->RemoveField(TEXT("phaseName"));
		MeasureLegs(*Row, bPose);
		if (bWall)
		{
			Row->SetNumberField(TEXT("fov"), Fov);
			Require(WorldSurface.Capture(*Source, Wall, Corner), TEXT("Missing world skin matrices"));
			Require(OwnerSurface.Capture(*Local, Wall, Corner), TEXT("Missing owner skin matrices"));
			if (bHitch)
			{
				const double Delta = Hero->GetWorld()->GetDeltaSeconds();
				Row->SetNumberField(TEXT("blockedStandDelta"), Delta);
				Test->AddInfo(FString::Printf(TEXT("Blocked stand dt=%.6f"), Delta));
				Require(Stage == 3 && Roof && Hero->bIsCrouched && FMath::IsNearlyEqual(Delta, double(HitchSeconds), 1.e-6),
					TEXT("Missing blocked-stand hitch"));
			}
			MeasureContact(*Row, FreeEyeZ);
			if (Time > 0.35)
			{
				Require(Sample.CameraWorldPos.Equals(Sample.ExpectedEye,0.1),TEXT("Settled eye does not match fixture"));
			}
		}
		else if (Case == TEXT("BodyPresentation")) MeasureBody();
		else if (Stage == 5 || Time > 0.15) MeasurePose(Sample);
		Samples.Add(MakeShared<FJsonValueObject>(Row));
		const double Duration = bWall && Stage == 2 ? .85 : bPose && Stage == 5 ? 2.0 : bPose && Stage == 2 ? 1.25 : .55;
		if (Time < Duration) return false;
		if (bPose && Stage == 2)
		{
			Capture(0);
			++Stage;
			Time = 0;
			return false;
		}
		if (!bPose)
		{
			Capture(Stage++);
			Time = 0;
			return false;
		}
		if (++Stage < 6) BeginStep();
		else Time = 0;
		return false;
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroPoseDirectionsTest,
	"ProjectIntegrationTests.Character.FirstPerson.PoseDirections",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FHeroPoseDirectionsTest::RunTest(const FString&)
{
	AutomationOpenMap(TEXT("/Game/Project/Maps/Test/ClipMatrix_CleanMap"));
	ADD_LATENT_AUTOMATION_COMMAND(ClipMatrixHelpers::FHeroProbe(this, TEXT("PoseDirections")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroBodyPresentationTest,
	"ProjectIntegrationTests.Character.FirstPerson.BodyPresentation",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FHeroBodyPresentationTest::RunTest(const FString&)
{
	AutomationOpenMap(TEXT("/Game/Project/Maps/Test/ClipMatrix_CleanMap"));
	ADD_LATENT_AUTOMATION_COMMAND(ClipMatrixHelpers::FHeroProbe(this, TEXT("BodyPresentation")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroViewContactTest,
	"ProjectIntegrationTests.Character.FirstPerson.ViewContact",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FHeroViewContactTest::RunTest(const FString&)
{
	AutomationOpenMap(TEXT("/Game/Project/Maps/Test/ClipMatrix_CleanMap"));
	ADD_LATENT_AUTOMATION_COMMAND(ClipMatrixHelpers::FHeroProbe(this, TEXT("ViewContact")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroBlockedStandHitchTest,
	"ProjectIntegrationTests.Character.FirstPerson.BlockedStandHitch",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)
bool FHeroBlockedStandHitchTest::RunTest(const FString&)
{
	AutomationOpenMap(TEXT("/Game/Project/Maps/Test/ClipMatrix_CleanMap"));
	ADD_LATENT_AUTOMATION_COMMAND(ClipMatrixHelpers::FHeroProbe(this, TEXT("BlockedStandHitch")));
	return true;
}
