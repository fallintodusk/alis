// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "ClipMatrix/ClipMatrixHelpers.h"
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
	const FString Root = FPaths::ProjectSavedDir() / TEXT("Validation/ClipMatrix")
		/ (ProjectCharacterTest::ResolveCaptureRunId() + TEXT("_Motion"));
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
	uint64 Last = 0, DrawFrame = 0, PeakFrame = 0;
	bool bSprintHeld = false;
	bool bRecording = false, bFailed = false, bRising = false, bFalling = false;
	int32 JumpFrames = 0, MovingFrames = 0, StopFrames = 0;

	static constexpr int32 StepCount = 8;
	static constexpr double Depth = 70., Rise = 16.;
	static constexpr double Travel = StepCount * Depth + 120.;

	bool Start()
	{
		for (const auto& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType != EWorldType::Game || !Context.World()) continue;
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
			Origin = Hero->GetActorLocation();
			Forward = Hero->GetActorForwardVector();
			View = FSceneViewExtensions::NewExtension<FMotionView>();
			PC->SetControlRotation(FRotator(0., Hero->GetActorRotation().Yaw, 0));
			Observer = NewObject<USceneCaptureComponent2D>(Hero->GetWorld()->GetWorldSettings());
			Observer->CaptureSource = SCS_FinalColorLDR;
			Observer->TextureTarget = NewObject<UTextureRenderTarget2D>(Observer);
			Observer->TextureTarget->RenderTargetFormat = RTF_RGBA8;
			Observer->TextureTarget->InitAutoFormat(384, 384);
			Observer->FOVAngle = 50;
			Observer->bCaptureEveryFrame = true;
			const FVector Target = Origin + FVector(0, 0, 45);
			const FVector Position = Target + Hero->GetActorRightVector() * 400.;
			Observer->SetWorldLocationAndRotation(Position, (Target - Position).Rotation());
			Observer->RegisterComponent();
			IFileManager::Get().MakeDirectory(*Root, true);
			for (const TCHAR* Point : {TEXT("eye"), TEXT("driver_head"), TEXT("driver_pelvis"), TEXT("driver_root"),
				TEXT("world_head"), TEXT("world_pelvis"), TEXT("world_root"), TEXT("owner_head"), TEXT("owner_pelvis"),
				TEXT("owner_root"), TEXT("owner_hand_l"), TEXT("owner_hand_r")})
			{
				Csv += FString::Printf(TEXT(",%s_x,%s_y,%s_z"), Point, Point, Point);
			}
			Csv += TEXT(",sequence,sequenceHeadZ,sequencePelvisZ,gait,justLanded,landVelocityZ");
			Csv += LINE_TERMINATOR;
			DrawHandle = Viewport->OnEndDraw().AddSP(SharedThis(this), &FHeroMotionCapture::OnDraw);
			Time = 0;
			return true;
		}
		return false;
	}

	bool SaveFrame(const FFrameSample& Sample)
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
		FString Sequence;
		double Head, Pelvis, Gait, Impact;
		bool bLanded;
		if (!Pose.TryGetStringField(TEXT("playingSequence"), Sequence)
			|| !Pose.TryGetNumberField(TEXT("sequence_head_z"), Head) || !Pose.TryGetNumberField(TEXT("sequence_pelvis_z"), Pelvis)
			|| !Pose.TryGetNumberField(TEXT("gait"), Gait) || !Pose.TryGetBoolField(TEXT("justLanded"), bLanded)
			|| !Pose.TryGetNumberField(TEXT("landVelocityZ"), Impact)) return false;
		Csv += FString::Printf(TEXT(",%s,%.3f,%.3f,%.0f,%d,%.3f"), *Sequence, Head, Pelvis, Gait, int32(bLanded), Impact);
		Csv += LINE_TERMINATOR;
		return true;
	}

	// Sample the rendered frame itself. A screenshot requested on a latent update
	// can land on the opposite side of the apex or touchdown.
	void OnDraw()
	{
		if (!bRecording || bFailed || DrawFrame == GFrameCounter) return;
		DrawFrame = GFrameCounter;
		const float Pitch = bLevel ? 0.f : -79.f;
		const FFrameSample Sample = CollectSample(Hero, Local, PC, 0, float(Time), Pitch,
			Authored.NeckOffsetFromCamera, Reference.Step(Hero));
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
		StopFrames = MovingFrames = 0;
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
			const double Base = Hero->GetCharacterMovement()->CurrentFloor.HitResult.ImpactPoint.Z;
			// Give the first tread a full run-up behind the capsule.
			for (int32 I = 0; I < StepCount; ++I)
			{
				const double Height = Rise * (StepCount - I);
				const double Extra = I == 0 ? Depth : 0.;
				FVector Center = Origin + Forward * ((I + .5) * Depth - Extra * .5);
				Center.Z = Base + Height * .5;
				auto* Mesh = NewObject<UStaticMeshComponent>(Hero->GetWorld()->GetWorldSettings());
				Mesh->SetMobility(EComponentMobility::Movable);
				Mesh->SetStaticMesh(Cube);
				Mesh->SetWorldTransform(FTransform(Hero->GetActorRotation(), Center,
					FVector(Depth + Extra, 300., Height) / 100.));
				Mesh->SetCollisionProfileName(TEXT("BlockAll"));
				Mesh->RegisterComponent();
				Steps.Add(Mesh);
			}
			StartLocation.Z += StepCount * Rise;
		}
		else Phase = EPhase::Flat;
		return Hero->TeleportTo(StartLocation, Hero->GetActorRotation());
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
		Test->TestTrue(TEXT("Restore Hero start"), Hero->TeleportTo(Origin, Hero->GetActorRotation()));
		Test->TestTrue(TEXT("Motion timeline saved"),
			FFileHelper::SaveStringToFile(Csv, *(Root / TEXT("timeline.csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
		Test->AddInfo(FString::Printf(TEXT("Motion %s jump samples=%d peak=%.2f cm frame=%llu distinct treads=%d"),
			*FPaths::GetCleanFilename(Root), JumpFrames, Peak, PeakFrame, Treads.Num()));
		return true;
	}

public:
	explicit FHeroMotionCapture(FAutomationTestBase* InTest) : Test(InTest) {}

	bool Update() override
	{
		if (Last == GFrameCounter) return false;
		Last = GFrameCounter;
		Time += FApp::GetDeltaTime();
		if (!Hero)
		{
			if (Time < 1. || Start() || Time < 10.) return false;
			Test->AddError(TEXT("No game Hero with a complete view, body and world head"));
			return true;
		}
		if (bFailed) return Finish();
		if (Time > 8.)
		{
			Test->AddError(FString::Printf(TEXT("Timed out in motion phase %d"), int32(Phase)));
			return Finish();
		}
		if (Phase == EPhase::Warm)
		{
			if (Time < .6) return false;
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
			if (Time < 2.)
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
		if (((Hero->GetActorLocation() - Origin) | Forward) < Travel)
		{
			Hero->AddMovementInput(Forward);
			return false;
		}
		if (!Hero->GetCharacterMovement()->IsMovingOnGround() || Hero->GetVelocity().Size2D() > 1.) return false;
		Rest += FApp::GetDeltaTime();
		if (Rest < .5) return false;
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
