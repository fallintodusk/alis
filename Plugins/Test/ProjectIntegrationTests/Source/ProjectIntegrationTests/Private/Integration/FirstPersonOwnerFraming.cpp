// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "ClipMatrix/ClipMatrixHelpers.h"
#include "ClipMatrix/ClipMatrixMotion.h"
#include "ClipMatrix/ClipMatrixPose.h"
#include "ClipMatrix/ClipMatrixReportWriter.h"
#include "ClipMatrix/ClipMatrixSampler.h"
#include "Support/CharacterTestArtifactWriter.h"
#include "Support/CharacterTestRunContext.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "SceneView.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputKeyEventArgs.h"
#include "InputCoreTypes.h"
#include "Interfaces/IMovementGaitSource.h"
#include "ClipMatrix/ClipMatrixImage.h"
#include "UnrealClient.h"

namespace ClipMatrixHelpers
{
struct FFramingShot
{
	const TCHAR* Name;
	float Seconds;
	float Forward = 0;
	float Strafe = 0;
};

static const FFramingShot Shots[] = {
	{ TEXT("Idle"), .65f },
	{ TEXT("Walk"), 5.f, 1 },
	{ TEXT("Run"), 5.f, 1 },
	{ TEXT("Sprint"), 5.f, 1 },
	{ TEXT("Brake"), .29f },
	{ TEXT("Jump"), .12f },
	{ TEXT("Land"), 0 },
	{ TEXT("Left"), 1.f, 0, -1 },
	{ TEXT("Right"), 1.f, 0, 1 },
	{ TEXT("Crouch"), 1.2f },
	{ TEXT("CrouchRun"), 1.25f, 1 },
	{ TEXT("Recover"), .55f },
	{ TEXT("Turn"), 1.5f, 1 }
};

class FOwnerFramingCommand final : public IAutomationLatentCommand
{
	FAutomationTestBase* Test;
	const FString Run = ProjectCharacterTest::ResolveCaptureRunId();
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("Validation/ClipMatrix");
	APlayerController* PC = nullptr;
	ACharacter* Hero = nullptr;
	USkeletalMeshComponent* Local = nullptr;
	FAssemblyViewConfig Authored, Generated;
	FHeroViewReference Reference;
	TArray<TSharedPtr<FJsonObject>> Samples;
	TArray<TSharedPtr<FJsonValue>> Images;
	TArray<TSharedPtr<FJsonValue>> Selection;
	uint64 Last = 0;
	int32 Phase = 0;
	float Time = 0;
	bool bPending = false, bReleaseWalk = false;
	TSharedPtr<FJsonObject> Descent;
	double IdleYaw = 0.;
	FRotator Original;
	double MinNeck, MinCut;
	int32 Views;
	uint64 WorstFrame;

	void BeginShot()
	{
		Time = 0;
		MinNeck = MinCut = TNumericLimits<double>::Max();
		Views = 0;
		Selection.Reset();
		WorstFrame = 0;
		const FString Name = Shots[Phase].Name;
		if (Name == TEXT("Walk") || Name == TEXT("Run"))
		{
			PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::CapsLock, IE_Pressed, 1.f));
			bReleaseWalk = true;
		}
		if (Name == TEXT("Sprint") || Name == TEXT("Brake"))
		{
			PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftShift,
				Name == TEXT("Sprint") ? IE_Pressed : IE_Released, 1.f));
		}
		if (Name == TEXT("Jump")) Hero->Jump();
		if (Name == TEXT("Crouch")) Hero->Crouch();
		if (Name == TEXT("Recover")) Hero->UnCrouch();
	}

	void MeasureFraming()
	{
		auto* Player = PC->GetLocalPlayer();
		FSceneViewProjectionData View;
		FPlane Bottom;
		if (!Player || !Player->ViewportClient || !Player->GetProjectionData(Player->ViewportClient->Viewport, View)
			|| !View.ComputeViewProjectionMatrix().GetFrustumBottomPlane(Bottom))
		{
			Test->AddError(TEXT("Missing downlook projection"));
			return;
		}
		const double Neck = Bottom.PlaneDot(Local->GetSocketLocation(TEXT("neck_01")));
		const double Cut = Bottom.PlaneDot(Local->GetSocketLocation(TEXT("head")));
		if (!FMath::IsFinite(Neck) || !FMath::IsFinite(Cut))
		{
			Test->AddError(TEXT("Missing neckline pose"));
			return;
		}
		++Views;
		auto Motion = MakeShared<FJsonObject>();
		RecordMotionSelection(*Motion, FindMeshByRole(Hero, TEXT("DriverBody")), FindMeshByRole(Hero, TEXT("WorldBody")));
		Motion->SetNumberField(TEXT("frame"), GFrameCounter);
		Motion->SetNumberField(TEXT("deltaSeconds"), FApp::GetDeltaTime());
		Motion->SetNumberField(TEXT("speed"), Hero->GetVelocity().Size2D());
		Motion->SetBoolField(TEXT("falling"), Hero->GetCharacterMovement()->IsFalling());
		Selection.Add(MakeShared<FJsonValueObject>(Motion));
		if (FMath::Min(Neck, Cut) < FMath::Min(MinNeck, MinCut)) WorstFrame = GFrameCounter;
		MinNeck = FMath::Min(Neck, MinNeck);
		MinCut = FMath::Min(Cut, MinCut);
	}

	bool Finish()
	{
		PC->SetControlRotation(Original);
		TArray<TSharedPtr<FJsonValue>> Rows;
		for (int32 I = 0; I < Samples.Num(); ++I)
		{
			if (!InspectOwnerImage(Dir / Images[I]->AsString(), *Samples[I]))
			{
				Test->AddError(FString::Printf(TEXT("Missing owner body or invalid capture in %s"), Shots[I].Name));
			}
			Rows.Add(MakeShared<FJsonValueObject>(Samples[I]));
		}
		auto Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("case"), TEXT("OwnerFraming"));
		Root->SetStringField(TEXT("runId"), Run);
		Root->SetArrayField(TEXT("samples"), Rows);
		Root->SetArrayField(TEXT("images"), Images);
		FString Json;
		FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Json));
		ProjectCharacterTest::SaveArtifact(*Test, Json, Dir / (Run + TEXT("_OwnerFraming.json")));
		return true;
	}

public:
	explicit FOwnerFramingCommand(FAutomationTestBase* InTest) : Test(InTest) {}

	virtual bool Update() override
	{
		if (Last == GFrameCounter) return false;
		Last = GFrameCounter;
		Time += FMath::Min(.033f, float(FApp::GetDeltaTime()));
		if (!Hero)
		{
			for (const auto& Context : GEngine->GetWorldContexts())
			{
				if (Context.WorldType != EWorldType::Game || !Context.World()) continue;
				PC = Context.World()->GetFirstPlayerController();
				auto* Pawn = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
				Local = FindOwnerVisibleMesh(Pawn);
				if (!Pawn || !HasPoseInputs(Pawn, Local) || Time < .5f) continue;
				if (!LoadHeroView(Pawn, Authored, Generated)) break;
				const auto* Intent = Cast<IMovementGaitSource>(Pawn);
				if (!Test->TestTrue(TEXT("Hero starts with default Run intent"),
					Intent && Intent->GetMovementGait() == EProjectMovementGait::Run)) return true;
				Hero = Pawn;
				Original = PC->GetControlRotation();
				PC->SetControlRotation(FRotator(-79, Original.Yaw, 0));
				IFileManager::Get().MakeDirectory(*Dir, true);
				BeginShot();
				return false;
			}
			if (Time < 10) return false;
			Test->AddError(TEXT("Missing Hero pose or view"));
			return true;
		}
		if (bReleaseWalk)
		{
			PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::CapsLock, IE_Released, 1.f));
			bReleaseWalk = false;
		}
		if (bPending)
		{
			if (FScreenshotRequest::IsScreenshotRequested()) return false;
			bPending = false;
			if (Phase == UE_ARRAY_COUNT(Shots))
			{
				Local->SetVisibility(true);
				FJsonObject Control;
				const bool bDetected = InspectOwnerImage(Dir / (Run + TEXT("_OwnerFraming_hidden.png")), Control);
				Test->TestTrue(TEXT("Valid negative capture without visible owner clothing"),
					Control.HasField(TEXT("lowerGarment")) && !bDetected);
				return Finish();
			}
			if (++Phase == UE_ARRAY_COUNT(Shots))
			{
				// Leave WorldBody and its shadow intact for the missing-body control.
				if (!Test->TestTrue(TEXT("Owner visible before control"), Local->IsVisible())) return Finish();
				Local->SetVisibility(false);
				FScreenshotRequest::RequestScreenshot(Dir / (Run + TEXT("_OwnerFraming_hidden.png")), false, false);
				bPending = true;
				return false;
			}
			BeginShot();
		}
		const auto& Shot = Shots[Phase];
		Hero->AddMovementInput(Hero->GetActorForwardVector(), Shot.Forward);
		Hero->AddMovementInput(Hero->GetActorRightVector(), Shot.Strafe);
		const FVector Expected = Reference.Step(Hero);
		if (Phase || Time > .1f) MeasureFraming();
		const FString Name = Shot.Name;
		if (Name == TEXT("Turn"))
		{
			const float Alpha = FMath::Clamp(Time / Shot.Seconds, 0.f, 1.f);
			PC->SetControlRotation(FRotator(-79 + 19 * FMath::Sin(UE_PI * Alpha), Original.Yaw + 120 * Alpha, 0));
		}
		if (Time < Shot.Seconds) return false;
		const auto S = CollectSample(Hero, Local, PC, Phase, Time, -79, Authored.NeckOffsetFromCamera, Expected);
		if (!S.bValidPose || !S.bDownlook) Test->AddError(TEXT("Missing valid downlook pose"));
		if (Name == TEXT("Land") && Time < 2 && S.bIsFalling)
		{
			if (MatchesMotion(S, EMotionStage::Descent, S.ActorRotation.Yaw, FVector2D::ZeroVector))
			{
				if (!Descent) Descent = MakeShared<FJsonObject>();
				WriteMotionFields(*Descent, S);
			}
			return false;
		}
		if (Name == TEXT("Idle")) IdleYaw = S.ActorRotation.Yaw;
		const auto Stage = Name == TEXT("Jump") ? EMotionStage::Ascent : EMotionStage::Ground;
		const bool bCrouch = Name == TEXT("Crouch") || Name == TEXT("CrouchRun");
		if (!MatchesMotion(S, Stage, S.ActorRotation.Yaw, FVector2D(Shot.Forward, Shot.Strafe), Name == TEXT("Sprint"))
			|| S.bIsCrouched != bCrouch
			|| (Name == TEXT("Turn") && FMath::Abs(FMath::FindDeltaAngleDegrees(IdleYaw, S.ActorRotation.Yaw)) < 100)
			|| (Name == TEXT("Land") && !Descent))
		{
			Test->AddError(FString::Printf(TEXT("Missed motion %s"), Shot.Name));
		}
		auto Row = ParseSampleJson(S, GPhases, GNumPhases);
		if (Name == TEXT("Walk") || Name == TEXT("Run") || Name == TEXT("Sprint"))
		{
			const auto ExpectedGait = Name == TEXT("Walk") ? EProjectMovementGait::Walk :
				Name == TEXT("Run") ? EProjectMovementGait::Run : EProjectMovementGait::Sprint;
			const double Cap = Hero->GetCharacterMovement()->GetMaxSpeed();
			Row->SetNumberField(TEXT("speedCap"), Cap);
			double GraphGait = -1.;
			Test->TestTrue(FString::Printf(TEXT("%s intent, graph gait and settled speed"), Shot.Name),
				CastChecked<IMovementGaitSource>(Hero)->GetMovementGait() == ExpectedGait
				&& Row->TryGetNumberField(TEXT("gait"), GraphGait) && GraphGait == int32(ExpectedGait)
				&& FMath::IsNearlyEqual(S.Velocity.Size2D(), Cap, 1.));
		}
		if (Name == TEXT("Land") && Descent) Row->SetObjectField(TEXT("descent"), Descent);
		Row->SetStringField(TEXT("phaseName"), Name);
		Row->SetNumberField(TEXT("views"), Views);
		Row->SetArrayField(TEXT("selection"), Selection);
		Row->SetNumberField(TEXT("worstFrame"), WorstFrame);
		Row->SetNumberField(TEXT("neckClearance"), MinNeck);
		Row->SetNumberField(TEXT("cutClearance"), MinCut);
		if (!Views || MinNeck < 6 || MinCut < 6)
		{
			Test->AddError(FString::Printf(TEXT("%s: neck %.2f cut %.2f at %llu"), *Name, MinNeck, MinCut, WorstFrame));
		}
		Samples.Add(Row);
		const FString Image = FString::Printf(TEXT("%s_OwnerFraming_%d.png"), *Run, Phase);
		Images.Add(MakeShared<FJsonValueString>(Image));
		FScreenshotRequest::RequestScreenshot(Dir / Image, false, false);
		bPending = true;
		return false;
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectOwnerFramingTest, "ProjectIntegrationTests.Character.FirstPerson.OwnerFraming",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FProjectOwnerFramingTest::RunTest(const FString&)
{
	AutomationOpenMap(TEXT("/Game/Project/Maps/Test/ClipMatrix_CleanMap"));
	ADD_LATENT_AUTOMATION_COMMAND(ClipMatrixHelpers::FOwnerFramingCommand(this));
	return true;
}
