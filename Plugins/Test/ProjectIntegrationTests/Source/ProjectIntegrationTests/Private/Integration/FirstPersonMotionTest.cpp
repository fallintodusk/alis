// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Misc/AutomationTest.h"
#include "Serialization/JsonSerializer.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Tests/AutomationCommon.h"
#include "ClipMatrix/ClipMatrixHelpers.h"
#include "ClipMatrix/GroundingAudit.h"
#include "ClipMatrix/StairSurface.h"
#include "VisualBodyContactCapability.h"
#include "ClipMatrix/ClipMatrixSampler.h"
#include "Support/CharacterTestRunContext.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "SceneView.h"
#include "SceneViewExtension.h"
#include "UnrealClient.h"

namespace ClipMatrixHelpers
{
// Read the actual player view after overrides. The observer has separate settings.
class FMotionView final : public FSceneViewExtensionBase
{
public:
	explicit FMotionView(const FAutoRegister& Register) : FSceneViewExtensionBase(Register) {}
	uint64 Frame = 0;
	int32 AntiAliasing = 0, Upscaling = 0;
	float Blur = 0;

	void SetupView(FSceneViewFamily&, FSceneView& View) override
	{
		if (!View.bIsGameView || View.bIsSceneCapture) return;
		Frame = GFrameCounter;
		AntiAliasing = int32(View.AntiAliasingMethod);
		Upscaling = int32(View.PrimaryScreenPercentageMethod);
		Blur = View.FinalPostProcessSettings.MotionBlurAmount;
	}
};

class FHeroMotionCapture final : public IAutomationLatentCommand
{
	FAutomationTestBase* Test;
	FString Root;
	FGroundingAudit DriverGraph, BodyGraph;
	FStairSurface DriverFeet, RetargetFeet, ArmFeet, WorldFeet, LocalFeet;
	TWeakObjectPtr<UVisualBodyContactCapability> Contact;
	int32 Course = INDEX_NONE, Rejected = 0, Shifted = 0;
	double GroundZ = 0;
	FVector Direction;
	FRotator StartRotation;
	FString Selection;
	FString Csv = TEXT("frame,time,dt,phase,falling,speed,vz,step,eval,revision,gap,eyeToWorld,actor_z,pitch,aa,upscale,blur,blurQuality");
	TSharedPtr<FMotionView, ESPMode::ThreadSafe> View;
	bool bLevel = true;
	FHeroViewReference Reference;
	ACharacter* Hero = nullptr;
	APlayerController* PC = nullptr;
	USkeletalMeshComponent* Driver = nullptr;
	USkeletalMeshComponent* WorldBody = nullptr;
	USkeletalMeshComponent* Local = nullptr;
	USceneCaptureComponent2D* Observer = nullptr;
	TWeakObjectPtr<UGameViewportClient> Viewport;
	FDelegateHandle DrawHandle;
	FAssemblyViewConfig Authored;
	TArray<UStaticMeshComponent*> Steps;
	TSet<int32> Treads;
	FVector Origin, Forward;
	FRotator OriginalLook;
	enum class EPhase { Warm, Jump, RunJump, Sprint, Flat, Stairs };
	EPhase Phase = EPhase::Warm;
	double Time = 0, Rest = 0, Peak = 0;
	uint64 AuditStart = 0, Last = 0, DrawFrame = 0, PeakFrame = 0;
	bool bSprintHeld = false, bSprintLoop = false, bAirClip = false;
	bool bRecording = false, bFailed = false, bRising = false, bFalling = false;
	int32 JumpFrames = 0, MovingFrames = 0, StopFrames = 0, RunLoops = 0;

	static constexpr int32 StepCount = 8;
	static constexpr double Depth = 70., ShortDepth = 30., Rise = 16.;
	static constexpr double Travel = StepCount * Depth + 120.;
	// The short course can end inside a single transition. Give both
	// playback controls the same fixed lead-in before the measured descent.
	static constexpr double LeadIn = 2. * Travel;

	bool Start()
	{
		for (const auto& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType != (GIsEditor ? EWorldType::PIE : EWorldType::Game) || !Context.World()) continue;
			PC = Context.World()->GetFirstPlayerController();
			auto* Pawn = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
			Local = FindOwnerVisibleMesh(Pawn);
			if (!Pawn || !HasPoseInputs(Pawn, Local) || !Pawn->GetCharacterMovement()->IsMovingOnGround()) continue;
			Viewport = Pawn->GetWorld()->GetGameViewport();
			Driver = FindMeshByRole(Pawn, TEXT("DriverBody"));
			WorldBody = BoundSource(Local);
			auto* Head = FindMeshByRole(Pawn, TEXT("Head"));
			FAssemblyViewConfig Generated;
			if (!Viewport.IsValid() || !Viewport->Viewport || !Driver || !Head
				|| Head->LeaderPoseComponent.Get() != WorldBody || !LoadHeroView(Pawn, Authored, Generated)) continue;

			Hero = Pawn;
			OriginalLook = PC->GetControlRotation();
			StartRotation = Hero->GetActorRotation();
			GroundZ = Hero->GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
			Origin = Hero->GetActorLocation();
			Forward = Hero->GetActorForwardVector();
			IFileManager::Get().MakeDirectory(*Root, true);
			if (!DriverGraph.Begin(*Driver, TEXT("driver"), Root) || !BodyGraph.Begin(*WorldBody, TEXT("world"), Root))
			{
				Test->AddError(TEXT("Unable to record grounding chain or blend weights"));
				bFailed = true;
				return true;
			}
			if (Course != INDEX_NONE)
			{
				Contact = Hero->FindComponentByClass<UVisualBodyContactCapability>();
				if (!Test->TestNotNull(TEXT("Shared contact stages"), Contact.Get()))
				{
					bFailed = true;
					return true;
				}
				Contact->BeginContactProfile(true);
				DrawHandle = Viewport->OnEndDraw().AddSP(SharedThis(this), &FHeroMotionCapture::OnDraw);
				bFailed = !Test->TestTrue(TEXT("Stair course setup"), BeginRun(true));
				return true;
			}
			View = FSceneViewExtensions::NewExtension<FMotionView>();
			PC->SetControlRotation(FRotator(0., Hero->GetActorRotation().Yaw, 0));
			Observer = NewObject<USceneCaptureComponent2D>(Hero->GetWorld()->GetWorldSettings());
			Observer->CaptureSource = SCS_FinalColorLDR;
			Observer->TextureTarget = NewObject<UTextureRenderTarget2D>(Observer);
			Observer->TextureTarget->RenderTargetFormat = RTF_RGBA8;
			Observer->TextureTarget->InitAutoFormat(384, 384);
			Observer->FOVAngle = 50;
			Observer->bCaptureEveryFrame = !GIsEditor;
			const FVector Target = Origin + FVector(0, 0, 45);
			const FVector Position = Target + Hero->GetActorRightVector() * 400.;
			Observer->SetWorldLocationAndRotation(Position, (Target - Position).Rotation());
			Observer->RegisterComponent();
			for (const TCHAR* Point : {TEXT("eye"), TEXT("driver_head"), TEXT("driver_pelvis"), TEXT("driver_root"),
				TEXT("world_head"), TEXT("world_pelvis"), TEXT("world_root"), TEXT("owner_head"), TEXT("owner_pelvis"),
				TEXT("owner_root"), TEXT("owner_hand_l"), TEXT("owner_hand_r")})
			{
				Csv += FString::Printf(TEXT(",%s_x,%s_y,%s_z"), Point, Point, Point);
			}
			Csv += TEXT(",sequence,sequenceHeadZ,sequencePelvisZ,gait,justLanded,landVelocityZ");
			Csv += LINE_TERMINATOR;
			AuditStart = GFrameCounter;
			DrawHandle = Viewport->OnEndDraw().AddSP(SharedThis(this), &FHeroMotionCapture::OnDraw);
			Time = 0;
			return true;
		}
		return false;
	}

	bool SaveImages()
	{
		const FString Suffix = FString::Printf(TEXT("_%llu.png"), DrawFrame);
		auto* Screen = Viewport->Viewport;
		const FIntPoint Size = Screen->GetSizeXY();
		TArray<FColor> Pixels;
		if (!GetViewportScreenShot(Screen, Pixels) || Pixels.IsEmpty() || Pixels.Num() != Size.X * Size.Y) return false;
		for (auto& Pixel : Pixels) Pixel.A = 255;
		if (!FImageUtils::SaveImageByExtension(*(Root / (TEXT("owner") + Suffix)),
			FImageView(Pixels.GetData(), Size.X, Size.Y))) return false;
		if (Observer)
		{
			FImage Image;
			if (!FImageUtils::GetRenderTargetImage(Observer->TextureTarget, Image)
				|| Image.Format != ERawImageFormat::BGRA8) return false;
			for (auto& Pixel : Image.AsBGRA8()) Pixel.A = 255;
			if (!FImageUtils::SaveImageByExtension(*(Root / (TEXT("world") + Suffix)), Image)) return false;
		}
		return true;
	}

	bool SaveFrame(const FFrameSample& Sample)
	{
		// Avoid synchronous pixel readback during the PIE graph audit.
		if (!GIsEditor && !SaveImages()) return false;

		const auto* Movement = Hero->GetCharacterMovement();
		const auto* Floor = Movement->CurrentFloor.HitResult.GetComponent();
		const int32 Step = Steps.IndexOfByPredicate([Floor](auto* Item) { return Item == Floor; });
		if (Step >= 0 && Movement->IsMovingOnGround()) Treads.Add(Step);
		const auto Velocity = Hero->GetVelocity();
		const TCHAR* Label = Phase == EPhase::RunJump ? TEXT("runJump") :
			Phase == EPhase::Sprint ? TEXT("sprint") : bLevel ? TEXT("level") :
			Observer ? TEXT("jump") : Phase == EPhase::Flat ? TEXT("flat") : TEXT("stairs");
		Csv += FString::Printf(TEXT("%llu,%.6f,%.6f,%s,%d,%.3f,%.3f,%d,%lld,%u,%.3f,%.3f,%.3f"),
			DrawFrame, Hero->GetWorld()->GetTimeSeconds(), Hero->GetWorld()->GetDeltaSeconds(), Label,
			int32(Sample.bIsFalling), Velocity.Size2D(), Velocity.Z, Step, Sample.EvalFrame, Sample.FinalRevision,
			Sample.ArmPose->GetNumberField(TEXT("openingBottomGapCm")), Sample.SourceHeadCameraDist,
			Hero->GetActorLocation().Z);
		const auto* Quality = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlurQuality"));
		if (View->Frame != DrawFrame || !Quality) return false;
		Csv += FString::Printf(TEXT(",%.2f,%d,%d,%.3f,%d"), Sample.CameraPitchDeg, View->AntiAliasing,
			View->Upscaling, View->Blur, Quality->GetInt());
		auto Point = [&](FVector WorldPoint)
		{
			const auto P = Hero->GetActorTransform().InverseTransformPosition(WorldPoint);
			Csv += FString::Printf(TEXT(",%.3f,%.3f,%.3f"), P.X, P.Y, P.Z);
		};
		Point(Sample.CameraWorldPos);
		for (auto* Mesh : { Driver, WorldBody, Local })
		{
			for (const TCHAR* Name : {TEXT("head"), TEXT("pelvis"), TEXT("root")})
			{
				const int32 Bone = Mesh->GetBoneIndex(FName(Name));
				if (Bone == INDEX_NONE || !Mesh->RequiredBones.Contains(Bone) || !Mesh->GetBoneTransform(Bone).IsValid())
					return false;
				Point(Mesh->GetBoneTransform(Bone).GetLocation());
			}
		}
		Point(Local->GetSocketLocation(TEXT("hand_l")));
		Point(Local->GetSocketLocation(TEXT("hand_r")));
		const auto& Pose = *Sample.ArmPose;
		if (!RecordSelection(Sample)) return false;
		FString Sequence;
		double Head, Pelvis, Gait, Impact;
		bool bLanded;
		if (!Pose.TryGetStringField(TEXT("playingSequence"), Sequence)
			|| !Pose.TryGetNumberField(TEXT("sequence_head_z"), Head) || !Pose.TryGetNumberField(TEXT("sequence_pelvis_z"), Pelvis)
			|| !Pose.TryGetNumberField(TEXT("gait"), Gait) || !Pose.TryGetBoolField(TEXT("justLanded"), bLanded)
			|| !Pose.TryGetNumberField(TEXT("landVelocityZ"), Impact)) return false;
		if (GIsEditor)
		{
			bAirClip |= Sample.bIsFalling && Sequence.StartsWith(TEXT("M_Neutral_Jump"));
			if ((Phase == EPhase::Flat || Phase == EPhase::Stairs) && Velocity.Size2D() >= 450.)
			{
				bool bLoop = false;
				RunLoops = Sequence.StartsWith(TEXT("M_Neutral_Run_Loop_")) &&
					Pose.TryGetBoolField(TEXT("playingLoop"), bLoop) && bLoop ? RunLoops + 1 : 0;
			}
			bSprintLoop |= Phase == EPhase::Sprint && Velocity.Size2D() >= 600. && Sequence.StartsWith(TEXT("M_Neutral_Sprint_Loop"));
			if ((Velocity.Size2D() >= 450. || ((Phase == EPhase::Flat || Phase == EPhase::Stairs)
				&& Velocity.Size2D() >= 1.)) && Sequence.StartsWith(TEXT("M_Neutral_Stand_Idle")))
			{
				Test->AddError(TEXT("Grounding audit observed idle during locomotion"));
				return false;
			}
		}
		Csv += FString::Printf(TEXT(",%s,%.3f,%.3f,%.0f,%d,%.3f"), *Sequence, Head, Pelvis, Gait, int32(bLanded), Impact);
		Csv += LINE_TERMINATOR;
		return true;
	}

	bool RecordSelection(const FFrameSample& Sample)
	{
		auto& Row = *Sample.ArmPose;
		Row.SetNumberField(TEXT("frame"), DrawFrame);
		if (!DriverGraph.Sample(Row, TEXT("driver")) || !BodyGraph.Sample(Row, TEXT("world")))
		{
			Test->AddError(TEXT("Missing grounding chain or blend weights"));
			return false;
		}
		FString Line;
		auto Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Line);
		if (!FJsonSerializer::Serialize(Sample.ArmPose.ToSharedRef(), Writer)) return false;
		Selection += Line + LINE_TERMINATOR;
		return true;
	}

	bool CaptureStages(const FFrameSample& Sample)
	{
		const auto* Stages = Contact.IsValid() ? Contact->WorldStages(DrawFrame) : nullptr;
		if (!Stages || !Sample.ArmPose.IsValid() ||
			!DriverFeet.Capture(*Driver, *Driver, DrawFrame) ||
			!RetargetFeet.Capture(*WorldBody, *Driver, DrawFrame, &Stages->Retarget) ||
			!ArmFeet.Capture(*WorldBody, *Driver, DrawFrame, &Stages->Arms) ||
			!WorldFeet.Capture(*WorldBody, *Driver, DrawFrame) ||
			!LocalFeet.Capture(*Local, *Driver, DrawFrame)) return false;
		auto& Row = *Sample.ArmPose;
		if (Course == 3)
		{
			auto& Shared = WorldFeet.Samples.Last();
			auto& Owner = LocalFeet.Samples.Last();
			DriverGraph.ReadPlantSignals(Shared.Plant);
			bool bLooping = false;
			if (Rest > 0. && !WorldFeet.HoldFrame && Shared.Speed < 1. && Hero->GetCharacterMovement()->IsMovingOnGround()
				&& Row.TryGetBoolField(TEXT("playingLoop"), bLooping) && FPlantSignal::CanStartHold(bLooping, Shared.Plant))
			{
				// Stop clips can take a recovery step long after the capsule stops.
				WorldFeet.HoldFrame = LocalFeet.HoldFrame = DrawFrame;
				Rest = 0.;
			}
			for (int32 Side : {0, 1})
			{
				Owner.Plant[Side].Speed = Shared.Plant[Side].Speed;
				Owner.Plant[Side].Threshold = Shared.Plant[Side].Threshold;
			}
		}
		auto Vector = [&](const FString& Key, const FVector& V)
		{
			Row.SetNumberField(Key + TEXT("_x"), V.X);
			Row.SetNumberField(Key + TEXT("_y"), V.Y);
			Row.SetNumberField(Key + TEXT("_z"), V.Z);
		};
		Row.SetNumberField(TEXT("course"), Course);
		Row.SetNumberField(TEXT("speed2D"), Hero->GetVelocity().Size2D());
		Rejected += !Stages->bResolved;
		Shifted += !Stages->Offset.IsNearlyZero();
		Row.SetBoolField(TEXT("resolved"), Stages->bResolved);
		Vector(TEXT("sharedShift"), Stages->Offset);
		const auto& Floor = Hero->GetCharacterMovement()->CurrentFloor;
		Row.SetBoolField(TEXT("walkableFloor"), Floor.IsWalkableFloor());
		if (Floor.IsWalkableFloor()) Vector(TEXT("floor"), Floor.HitResult.ImpactPoint);
		for (const TCHAR* Bone : {TEXT("pelvis"), TEXT("foot_l"), TEXT("foot_r"), TEXT("ball_l"), TEXT("ball_r")})
		{
			const int32 Id = WorldBody->GetBoneIndex(Bone);
			if (!Stages->Retarget.IsValidIndex(Id) || !Stages->Arms.IsValidIndex(Id)) return false;
			const FTransform Frame = WorldBody->GetComponentTransform();
			Row.SetStringField(FString(TEXT("driver_")) + Bone, Driver->GetSocketTransform(Bone).ToString());
			Row.SetStringField(FString(TEXT("retarget_")) + Bone, (Stages->Retarget[Id] * Frame).ToString());
			Row.SetStringField(FString(TEXT("arms_")) + Bone, (Stages->Arms[Id] * Frame).ToString());
			Row.SetStringField(FString(TEXT("shared_")) + Bone, WorldBody->GetSocketTransform(Bone).ToString());
			Row.SetStringField(FString(TEXT("owner_")) + Bone, Local->GetSocketTransform(Bone).ToString());
		}
		for (const TCHAR* Target : {TEXT("ik_foot_l"), TEXT("ik_foot_r")})
		{
			if (!Driver->RequiredBones.Contains(Driver->GetBoneIndex(Target))) return false;
			Row.SetStringField(Target, Driver->GetSocketTransform(Target).ToString());
		}
		return RecordSelection(Sample);
	}

	// Sample the rendered frame itself. A screenshot requested on a latent update
	// can land on the opposite side of the apex or touchdown.
	void OnDraw()
	{
		if (!bRecording || bFailed || DrawFrame == GFrameCounter) return;
		DrawFrame = GFrameCounter;
		const float Pitch = bLevel && Course == INDEX_NONE ? 0.f : -79.f;
		const FFrameSample Sample = CollectSample(Hero, Local, PC, 0, float(Time), Pitch,
			Authored.NeckOffsetFromCamera, Reference.Step(Hero));
		if (Course != INDEX_NONE)
		{
			if (!Sample.bValidPose || Sample.EvalFrame != int64(DrawFrame) ||
				!CaptureStages(Sample))
			{
				Test->AddError(TEXT("Missing synchronized shoe geometry"));
				bFailed = true;
			}
			return;
		}
		if (!Sample.bValidPose || FMath::Abs(Sample.CameraPitchDeg - Pitch) > 1.f || !SaveFrame(Sample))
		{
			Test->AddError(FString::Printf(TEXT("Motion capture failed at frame %llu, valid pose %d, evaluation %lld"),
				DrawFrame, int32(Sample.bValidPose), Sample.EvalFrame));
			bFailed = true;
			return;
		}
		if (Observer && Phase != EPhase::Sprint)
		{
			++JumpFrames;
			bRising |= Sample.bIsFalling && Hero->GetVelocity().Z > 0;
			bFalling |= bRising && Sample.bIsFalling && Hero->GetVelocity().Z < 0;
			if (Sample.SourceHeadCameraDist > Peak)
			{
				Peak = Sample.SourceHeadCameraDist;
				PeakFrame = DrawFrame;
			}
		}
		else if (Hero->GetVelocity().Size2D() > 100.) ++MovingFrames;
		else if (Rest > 0) ++StopFrames;
	}

	bool BeginRun(bool bStairs)
	{
		bRecording = false;
		Time = Rest = 0;
		StopFrames = MovingFrames = RunLoops = 0;
		if (Observer)
		{
			Observer->DestroyComponent();
			Observer = nullptr;
		}
		FVector StartLocation = Origin;
		if (bStairs)
		{
			Phase = EPhase::Stairs;
			auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			if (!Cube) return false;
			const double Base = Course == INDEX_NONE ? Hero->GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z : GroundZ;
			const double Run = Course > 0 && Course < 4 ? ShortDepth : Depth;
			// Give the first tread a full run-up behind the capsule.
			for (int32 I = 0; I < StepCount; ++I)
			{
				const double Height = Rise * (StepCount - I);
				const double Approach = Course == INDEX_NONE ? LeadIn : 0.;
				const double Extra = I == 0 ? Depth + Approach : 0.;
				FVector Center = Origin + Forward * (Approach + (I + .5) * Run - Extra * .5);
				Center.Z = Base + Height * .5;
				auto* Mesh = NewObject<UStaticMeshComponent>(Hero->GetWorld()->GetWorldSettings());
				Mesh->SetMobility(EComponentMobility::Movable);
				Mesh->SetStaticMesh(Cube);
				Mesh->SetWorldTransform(FTransform(StartRotation, Center,
					FVector(Run + Extra, 300., Height) / 100.));
				Mesh->SetCollisionProfileName(TEXT("BlockAll"));
				Mesh->RegisterComponent();
				Steps.Add(Mesh);
			}
			if (Course == 2) StartLocation += Forward * (Run * StepCount + Depth);
			else StartLocation.Z += StepCount * Rise;
			if (Course != INDEX_NONE)
			{
				Direction = Course == 2 ? -Forward : Course == 3 ? Forward.RotateAngleAxis(25., FVector::UpVector) : Forward;
				PC->SetControlRotation(FRotator(-79., Direction.Rotation().Yaw, 0));
				return Hero->TeleportTo(StartLocation, Direction.Rotation());
			}
		}
		else Phase = EPhase::Flat;
		return Hero->TeleportTo(StartLocation, Hero->GetActorRotation());
	}

	bool Traverse()
	{
		if (Time < .6) return false;
		bRecording = true;
		const double Distance = (Hero->GetActorLocation() - Origin) | Forward;
		const double Goal = Course == 0 || Course == 4 ? Travel : Course == 1 ? StepCount * ShortDepth + Depth :
			Course == 2 ? 0. : 3. * ShortDepth;
		auto* Movement = Hero->GetCharacterMovement();
		const int32 Tread = Steps.IndexOfByPredicate([&](auto* Step) { return Step == Movement->CurrentFloor.HitResult.GetComponent(); });
		if (Movement->IsMovingOnGround() && Tread >= 0) Treads.Add(Tread);
		if (Rest == 0. && !WorldFeet.HoldFrame && (Course == 2 ? Distance > Goal : Distance < Goal))
		{
			Hero->AddMovementInput(Direction, Course == 0 ? 1.f : .35f);
			return false;
		}
		if (!Movement->IsMovingOnGround() || Hero->GetVelocity().Size2D() > 1.) return false;
		Rest += Hero->GetWorld()->GetDeltaSeconds();
		if (Course == 3)
		{
			constexpr double HoldSeconds = 1.2, TurnSeconds = 1.6;
			if (!WorldFeet.HoldFrame) return false;
			if (Rest >= HoldSeconds && !WorldFeet.TurnFrame)
				WorldFeet.TurnFrame = LocalFeet.TurnFrame = GFrameCounter;
			const double TurnTime = Rest - HoldSeconds;
			PC->SetControlRotation(FRotator(-79., Direction.Rotation().Yaw + 90. * FMath::Clamp(TurnTime, 0., 1.), 0));
			if (TurnTime < TurnSeconds) return false;
		}
		else if (Rest < .5) return false;
		bRecording = false;
		Test->TestTrue(TEXT("Actual tread traversal"), Treads.Num() >= (Course == 3 ? 2 : 5));
		const TCHAR* Names[] = { TEXT("down70"), TEXT("down30"), TEXT("up30"), TEXT("diagonalStopTurn30"), TEXT("matchedDown70") };
		const FString Label = Names[Course];
		Test->TestEqual(Label + TEXT(" rejected shared fits"), Rejected, 0);
		Test->TestEqual(Label + TEXT(" lateral obstacle shifts on open stairs"), Shifted, 0);
		Rejected = Shifted = 0;
		Test->TestTrue(TEXT("Driver shoe evidence"), DriverFeet.Measure(*Driver, Steps, Label + TEXT("_driver"), Root, *Test, false, true));
		Test->TestTrue(TEXT("Retarget shoe evidence"), RetargetFeet.Measure(*WorldBody, Steps, Label + TEXT("_retarget"), Root, *Test, false, true));
		Test->TestTrue(TEXT("Arm pass shoe evidence"), ArmFeet.Measure(*WorldBody, Steps, Label + TEXT("_arms"), Root, *Test, false, true));
		Test->TestTrue(TEXT("World shoe evidence"), WorldFeet.Measure(*WorldBody, Steps, Label + TEXT("_world"), Root, *Test, Course == 3));
		Test->TestTrue(TEXT("Owner shoe evidence"), LocalFeet.Measure(*Local, Steps, Label + TEXT("_owner"), Root, *Test, Course == 3));
		if (++Course == UE_ARRAY_COUNT(Names)) return Finish();
		DriverFeet = {};
		RetargetFeet = {};
		ArmFeet = {};
		WorldFeet = {};
		LocalFeet = {};
		for (auto* Step : Steps) Step->DestroyComponent();
		Steps.Reset();
		Treads.Reset();
		if (!Test->TestTrue(TEXT("Next stair course"), BeginRun(true))) return Finish();
		return false;
	}

	void SetSprint(bool bActive)
	{
		if (bSprintHeld == bActive) return;
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftShift,
			bActive ? IE_Pressed : IE_Released, 1.f));
		bSprintHeld = bActive;
	}

	bool Finish()
	{
		SetSprint(false);
		if (Viewport.IsValid()) Viewport->OnEndDraw().Remove(DrawHandle);
		if (Observer) Observer->DestroyComponent();
		for (auto* Step : Steps) Step->DestroyComponent();
		Hero->GetCharacterMovement()->StopMovementImmediately();
		PC->SetControlRotation(OriginalLook);
		Test->TestTrue(TEXT("Restore Hero start"), Hero->TeleportTo(Origin, StartRotation));
		if (Course != INDEX_NONE)
		{
			if (Contact.IsValid()) Contact->EndContactProfile();
			Test->TestTrue(TEXT("Stair graph evidence"), !Selection.IsEmpty() &&
				FFileHelper::SaveStringToFile(Selection, *(Root / TEXT("selection.jsonl")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
			Test->AddInfo(FString::Printf(TEXT("Stair contacts %s"), *FPaths::GetCleanFilename(Root)));
			return true;
		}
		if (GIsEditor)
			Test->TestTrue(TEXT("Live jumping and sprint loop"), bAirClip && bSprintLoop);
		Test->TestTrue(TEXT("Motion selection saved"),
			FFileHelper::SaveStringToFile(Selection, *(Root / TEXT("selection.jsonl")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
		Test->TestTrue(TEXT("Motion timeline saved"),
			FFileHelper::SaveStringToFile(Csv, *(Root / TEXT("timeline.csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
		Test->AddInfo(FString::Printf(TEXT("Motion %s jump samples=%d peak=%.2f cm frame=%llu distinct treads=%d"),
			*FPaths::GetCleanFilename(Root), JumpFrames, Peak, PeakFrame, Treads.Num()));
		return true;
	}

public:
	explicit FHeroMotionCapture(FAutomationTestBase* InTest, bool bShoes = false) : Test(InTest)
	{
		if (bShoes) Course = 0;
		Root = FPaths::ProjectSavedDir() / TEXT("Validation/ClipMatrix") /
			(ProjectCharacterTest::ResolveCaptureRunId() + (bShoes ? TEXT("_StairContact") : GIsEditor ? TEXT("_Grounding") : TEXT("_Motion")));
	}

	bool Update() override
	{
		if (Last == GFrameCounter) return false;
		Last = GFrameCounter;
		// Deferred CPU skinning between courses can stall the automation host.
		// Warm the next fixture in game time before accepting input.
		Time += Hero && Course != INDEX_NONE ? Hero->GetWorld()->GetDeltaSeconds() : FApp::GetDeltaTime();
		if (!Hero)
		{
			if (Time < 1. || Start() || Time < 10.) return false;
			Test->AddError(TEXT("No game Hero with a complete view, body and world head"));
			return true;
		}
		if (bFailed) return Finish();
		if (Time > 8.)
		{
			Test->AddError(Course == 3 && Rest > 0. && !WorldFeet.HoldFrame
				? FString(TEXT("Stair stop never reached a grounded loop with both foot speeds below threshold"))
				: FString::Printf(TEXT("Timed out in motion phase %d"), int32(Phase)));
			return Finish();
		}
		if (Course != INDEX_NONE) return Traverse();
		if (Phase == EPhase::Warm)
		{
			if (Time < .6 || GFrameCounter < AuditStart + 3) return false;
			bRecording = true;
			if (JumpFrames < 3) return false;
			Hero->Jump();
			Phase = EPhase::Jump;
			Time = 0;
			return false;
		}
		if (Phase == EPhase::Jump)
		{
			if (bRising) Hero->StopJumping();
			if (!bFalling || !Hero->GetCharacterMovement()->IsMovingOnGround()) return false;
			Rest += FApp::GetDeltaTime();
			if (Rest < .6) return false;
			if (bLevel)
			{
				bLevel = bRecording = bRising = bFalling = false;
				Time = Rest = 0;
				JumpFrames = 0;
				Phase = EPhase::Warm;
				PC->SetControlRotation(FRotator(-79., Hero->GetActorRotation().Yaw, 0));
				return false;
			}
			// Match the matrix's forward input starting on the jump frame.
			Observer->AttachToComponent(Hero->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
			Phase = EPhase::RunJump;
			Time = Rest = 0;
			bRising = bFalling = false;
			Hero->AddMovementInput(Forward);
			Hero->Jump();
			return false;
		}
		if (Phase == EPhase::RunJump)
		{
			if (bRising) Hero->StopJumping();
			if (Time < 2.)
			{
				Hero->AddMovementInput(Forward);
				return false;
			}
			if (!bFalling || !Hero->GetCharacterMovement()->IsMovingOnGround() || Hero->GetVelocity().Size2D() > 1.) return false;
			Rest += FApp::GetDeltaTime();
			if (Rest < .6) return false;
			Phase = EPhase::Sprint;
			Time = Rest = 0;
			SetSprint(true);
			return false;
		}
		if (Phase == EPhase::Sprint)
		{
			if (Time < 5.)
			{
				Hero->AddMovementInput(Forward);
				return false;
			}
			SetSprint(false);
			if (Hero->GetVelocity().Size2D() > 1.) return false;
			Rest += FApp::GetDeltaTime();
			if (Rest < 1.6) return false;
			if (!Test->TestTrue(TEXT("Flat run setup"), BeginRun(false))) return Finish();
			return false;
		}

		if (Time < .6) return false;
		bRecording = true;
		if (((Hero->GetActorLocation() - Origin) | Forward) < LeadIn + Travel)
		{
			Hero->AddMovementInput(Forward);
			return false;
		}
		if (!Hero->GetCharacterMovement()->IsMovingOnGround() || Hero->GetVelocity().Size2D() > 1.) return false;
		Rest += FApp::GetDeltaTime();
		if (Rest < .5) return false;
		if (GIsEditor)
			Test->TestTrue(Phase == EPhase::Flat ? TEXT("Flat run loop") : TEXT("Stair run loop"), RunLoops >= 2);
		Test->TestTrue(TEXT("Recorded moving and stopped frames"), MovingFrames >= 6 && StopFrames >= 3);
		if (Phase == EPhase::Flat)
		{
			if (!Test->TestTrue(TEXT("Stair setup"), BeginRun(true))) return Finish();
			return false;
		}
		Test->TestTrue(TEXT("Traversed descending steps and returned to the floor"),
			Treads.Num() >= 5 && FMath::Abs(Hero->GetActorLocation().Z - Origin.Z) < 3.);
		return Finish();
	}
};

TSharedRef<IAutomationLatentCommand> CaptureMotion(FAutomationTestBase& Test)
{
	return MakeShared<FHeroMotionCapture>(&Test);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectHeroMotionTest,
	"ProjectIntegrationTests.Character.Motion.JumpAndStairs",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

bool FProjectHeroMotionTest::RunTest(const FString&)
{
	AutomationOpenMap(TEXT("/Game/Project/Maps/Test/ClipMatrix_CleanMap"));
	ADD_LATENT_AUTOMATION_COMMAND(ClipMatrixHelpers::FHeroMotionCapture(this));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectStairContactTest,
	"ProjectIntegrationTests.Character.Motion.StairContact",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

bool FProjectStairContactTest::RunTest(const FString&)
{
	AutomationOpenMap(TEXT("/Game/Project/Maps/Test/ClipMatrix_CleanMap"));
	ADD_LATENT_AUTOMATION_COMMAND(ClipMatrixHelpers::FHeroMotionCapture(this, true));
	return true;
}
