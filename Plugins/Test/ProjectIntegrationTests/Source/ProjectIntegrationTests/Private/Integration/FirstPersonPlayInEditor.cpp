// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Misc/AutomationTest.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ClipMatrix/ClipMatrixHelpers.h"
#include "Editor.h"
#include "LocalFirstPersonCapability.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "SceneView.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Support/CharacterTestRunContext.h"
#include "Tests/AutomationEditorCommon.h"
#include "Tests/ProjectEditorPlaySession.h"
#include "UnrealClient.h"

namespace
{
struct FTurnPhase
{
	const TCHAR* Name;
	float Seconds;
	float Turn;
	bool bCrouch;
	float Forward = 0;
	float Pitch = -79;
};

static const FTurnPhase TurnPhases[] = {
	{ TEXT("Stand"), 1.2f, 0, false },
	{ TEXT("StandRight"), 1.6f, 360, false },
	{ TEXT("StandLeft"), .7f, -360, false },
	{ TEXT("Crouch"), 1.6f, 0, true },
	{ TEXT("LowRight"), 1.6f, 360, true },
	{ TEXT("LowLeft"), .7f, -360, true },
	{ TEXT("LowReverse"), .35f, 180, true },
	{ TEXT("LowMove"), 1.3f, -180, true, 1 },
	{ TEXT("LowLook"), 1.2f, 360, true, 0, -55 },
	{ TEXT("RiseTurn"), .8f, -180, false },
	{ TEXT("MoveTurn"), 1.4f, 360, false, 1 },
	{ TEXT("DropTurn"), .8f, -180, true },
	{ TEXT("LowSettle"), 1.5f, 0, true },
	{ TEXT("Recover"), 1.2f, 0, false },
	{ TEXT("LevelDrop"), .8f, 180, true, 0, 0 },
	{ TEXT("LowLevel"), 1.3f, -360, true, 1, 0 },
	{ TEXT("MidMove"), 1.2f, 360, true, 1, -35 },
	{ TEXT("MidReverse"), .7f, -360, true, 0, -45 },
	{ TEXT("LevelRise"), .8f, 180, false, 0, 0 }
};

// An editor frame can advance without ticking the PIE actors. Compare the
// copy and evaluation to the actual game tick, independently of the mesh.
class FCharacterPIECommand : public IAutomationLatentCommand
{
	FDelegateHandle Handle;
	uint64 ActorFrame = 0;
	uint64 Last = 0;

	virtual bool Sample(UWorld* World, uint64 Frame) = 0;

protected:
	FAutomationTestBase& Test;

public:
	explicit FCharacterPIECommand(FAutomationTestBase& InTest) : Test(InTest) {}

	~FCharacterPIECommand() override
	{
		FWorldDelegates::OnWorldPostActorTick.Remove(Handle);
	}

	bool Update() final
	{
		if (!Handle.IsValid())
		{
			Handle = FWorldDelegates::OnWorldPostActorTick.AddLambda([this](UWorld* World, ELevelTick, float)
			{
				if (World == GEditor->PlayWorld) ActorFrame = GFrameCounter;
			});
		}
		if (ActorFrame == Last) return false;
		if (Last && ActorFrame > Last + 1)
		{
			Test.AddInfo(FString::Printf(TEXT("PIE character sample moved from actor frame %llu to %llu"), Last, ActorFrame));
		}
		Last = ActorFrame;
		return Sample(GEditor->PlayWorld, ActorFrame);
	}
};

static bool ValidTurnStance(bool bFailed, const FVector& Shift, int32 Sweeps, const FQuat& Facing)
{
	return !bFailed && (Shift.IsNearlyZero() ||
		(Sweeps > 0 && FMath::IsNearlyZero(Shift.Z) && !Facing.Equals(FQuat::Identity)));
}

static bool ValidTurnContact(const FProjectContactTotals& Stats, int32 Samples)
{
	// An unchanged owner copy can skip every arm sweep in a phase.
	return Stats.Poses >= Samples && Stats.Poses > 0 && !Stats.MissingArms &&
		!Stats.InitialOverlaps && !Stats.Unresolved;
}

class FCrouchTurnPIE final : public FCharacterPIECommand
{
	const FString Run = ProjectCharacterTest::ResolveCaptureRunId();
	const FString Prefix = FPaths::ProjectSavedDir() / TEXT("Validation/ClipMatrix") / (Run + TEXT("_CrouchTurn"));
	FString Csv, Image;
	int32 Phase = 0, Samples = 0;
	float Time = 0;
	bool bAtEnd = false;
	double LastYaw = 0, YawTravel = 0, PeakSpeed = 0;
	double InitialYaw = 0, MinNeck = 0, MinChest = 0, MinLeg = 0;
	int32 BadLeg = 0, BadView = 0;
	bool bShot = false;
	FVector LastStanding = FVector::ZeroVector;
	bool bLeavingBlocker = false;
	TWeakObjectPtr<ULocalFirstPersonCapability> Contact;

	void Begin(ACharacter* Hero, APlayerController* PC)
	{
		Contact->BeginContactProfile();
		const auto& P = TurnPhases[Phase];
		InitialYaw = PC->GetControlRotation().Yaw;
		LastYaw = PC->PlayerCameraManager->GetCameraRotation().Yaw;
		YawTravel = PeakSpeed = 0;
		if (P.bCrouch) Hero->Crouch(); else Hero->UnCrouch();
		Time = 0;
		MinNeck = MinChest = MinLeg = 1000;
		BadLeg = BadView = Samples = 0;
		bShot = bAtEnd = bLeavingBlocker = false;
	}

public:
	using FCharacterPIECommand::FCharacterPIECommand;

	bool Sample(UWorld* World, uint64 Frame) override
	{
		auto* PC = World ? World->GetFirstPlayerController() : nullptr;
		auto* Hero = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
		if (!Test.TestNotNull(TEXT("Turn matrix pawn"), Hero)) return true;
		const FName Bones[] = { TEXT("root"), TEXT("pelvis"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"),
			TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("spine_05"), TEXT("neck_01"), TEXT("head"),
			TEXT("upperarm_l"), TEXT("upperarm_r") };
		if (Csv.IsEmpty())
		{
			Contact = Hero->FindComponentByClass<ULocalFirstPersonCapability>();
			if (!Test.TestNotNull(TEXT("Turn contact capability"), Contact.Get())) return true;
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(Prefix), true);
			Csv = TEXT("phase,frame,time,crouch,speed,yaw,actor,pitch,neck,head,chest,shoulder,tilt,eye_x,eye_y,eye_z");
			for (const TCHAR* Role : {TEXT("driver"), TEXT("world"), TEXT("owner")})
			{
				for (FName Bone : Bones) for (const TCHAR* Axis : {TEXT("x"), TEXT("y"), TEXT("z")})
					Csv += FString::Printf(TEXT(",%s_%s_%s"),Role,*Bone.ToString(),Axis);
			}
			Csv += LINE_TERMINATOR;
			Begin(Hero,PC);
		}
		if (!Image.IsEmpty())
		{
			if (FScreenshotRequest::IsScreenshotRequested()) return false;
			Test.TestTrue(TEXT("Turn screenshot saved"), IFileManager::Get().FileSize(*Image) > 0);
			Image.Reset();
		}
		const auto& P = TurnPhases[Phase];
		const bool bFinalPose = bAtEnd;
		Time += FMath::Min(World->GetDeltaSeconds(), .033f);
		const double Alpha = FMath::Min(Time / P.Seconds, 1.f);
		bAtEnd = Alpha >= 1;
		PC->SetControlRotation(FRotator(P.Pitch, InitialYaw + P.Turn * Alpha, 0));
		if (P.Forward) Hero->AddMovementInput(Hero->GetActorForwardVector(), P.Forward);
		if (!Hero->bIsCrouched) LastStanding = Hero->GetActorLocation();
		else if (!P.bCrouch && !Hero->GetCharacterMovement()->bWantsToCrouch && Time > .1f)
		{
			// A moving turn can finish under a rail. Prove the standing volume is
			// blocked before walking back toward the last standing position.
			if (!bLeavingBlocker)
			{
				const auto* Capsule = Hero->GetCapsuleComponent();
				const auto* Default = Hero->GetClass()->GetDefaultObject<ACharacter>()->GetCapsuleComponent();
				const double Height = Default->GetUnscaledCapsuleHalfHeight() * Capsule->GetShapeScale();
				const FVector Center = Capsule->GetComponentLocation() +
					Capsule->GetUpVector() * (Height - Capsule->GetScaledCapsuleHalfHeight());
				bLeavingBlocker = World->OverlapBlockingTestByChannel(Center, Capsule->GetComponentQuat(),
					Capsule->GetCollisionObjectType(), FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Height),
					FCollisionQueryParams(SCENE_QUERY_STAT(StandClearance), false, Hero),
					FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
				if (bLeavingBlocker) Test.AddInfo(FString::Printf(TEXT("Blocked stand in %s, moving clear"), P.Name));
			}
			if (bLeavingBlocker) Hero->AddMovementInput((LastStanding - Hero->GetActorLocation()).GetSafeNormal2D());
		}
		if (Phase == 0 && Time < .5f)
		{
			// The initial player camera cache can predate possession on a streaming map.
			LastYaw = PC->PlayerCameraManager->GetCameraRotation().Yaw;
			return false;
		}
		auto* Driver = ClipMatrixHelpers::FindMeshByRole(Hero, TEXT("DriverBody"));
		auto* Local = ClipMatrixHelpers::FindOwnerVisibleMesh(Hero);
		auto* Source = ClipMatrixHelpers::BoundSource(Local);
		auto* Anim = Local ? Cast<ULocalBodyAnimInstance>(Local->GetAnimInstance()) : nullptr;
		auto* Player = PC->GetLocalPlayer();
		auto* Camera = Hero->FindComponentByClass<UCameraComponent>();
		FSceneViewProjectionData View;
		FPlane Bottom;
		if (!Test.TestTrue(TEXT("Turn pawn and viewport"), Driver && Source && Anim && Player
			&& Camera && Camera->IsActive() && PC->GetViewTarget() == Hero
			&& Player->ViewportClient && Player->GetProjectionData(Player->ViewportClient->Viewport,View)
			&& View.ComputeViewProjectionMatrix().GetFrustumBottomPlane(Bottom))) return true;
		const auto& Pose = Anim->GetPoseDiagnostics();
		const double EyeError = FVector::Dist(Camera->GetComponentLocation(), View.ViewOrigin);
		if (!Camera->GetComponentLocation().Equals(View.ViewOrigin, .1)
			|| !ClipMatrixHelpers::HasPoseInputs(Hero,Local) || !Pose.Consumed.HasNeckTarget()
			|| Pose.ConsumedFrame != Anim->LastEvaluation || Pose.CopyFrame != Anim->LastEvaluation
			|| Anim->LastEvaluation != Frame || Pose.SourceRevision != Source->GetBoneTransformRevisionNumber())
		{
			Test.AddError(FString::Printf(TEXT("TurnMatrix %s frame=%llu eyeError=%.3f inputs=%d target=%d targetFrame=%llu copy=%llu eval=%llu revision=%u/%u editor=%llu"),
				P.Name, Frame, EyeError, ClipMatrixHelpers::HasPoseInputs(Hero,Local), Pose.Consumed.HasNeckTarget(),
				Pose.ConsumedFrame, Pose.CopyFrame, Anim->LastEvaluation, Pose.SourceRevision,
				Source->GetBoneTransformRevisionNumber(), GFrameCounter));
			return true;
		}
		const double Neck = Bottom.PlaneDot(Local->GetSocketLocation(TEXT("neck_01")));
		const double Head = Bottom.PlaneDot(Local->GetSocketLocation(TEXT("head")));
		const double Chest = FVector::Dist(View.ViewOrigin, Local->GetSocketLocation(TEXT("spine_05")));
		const double Shoulder = FMath::Min(FVector::Dist(View.ViewOrigin,Local->GetSocketLocation(TEXT("upperarm_l"))),
			FVector::Dist(View.ViewOrigin,Local->GetSocketLocation(TEXT("upperarm_r"))));
		const auto Rotation = PC->PlayerCameraManager->GetCameraRotation();
		YawTravel += FMath::FindDeltaAngleDegrees(LastYaw, Rotation.Yaw);
		LastYaw = Rotation.Yaw;
		PeakSpeed = FMath::Max(PeakSpeed, Hero->GetVelocity().Size2D());
		const FVector Eye = Hero->GetActorTransform().InverseTransformPosition(View.ViewOrigin);
		Csv += FString::Printf(TEXT("%s,%llu,%.4f,%d,%.1f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.2f,%.3f,%.3f,%.3f"),
			P.Name, Frame, Time, int(Hero->bIsCrouched), Hero->GetVelocity().Size2D(), Rotation.Yaw,
			Hero->GetActorRotation().Yaw, Rotation.Pitch, Neck, Head, Chest, Shoulder,
			FMath::RadiansToDegrees(Anim->GetPoseDiagnostics().Consumed.TorsoRotationCS.GetAngle()), Eye.X, Eye.Y, Eye.Z);
		for (auto* Mesh : { Driver, Source, Local })
		{
			for (FName Bone : Bones)
			{
				const int32 Index = Mesh->GetBoneIndex(Bone);
				if (!Test.TestTrue(TEXT("Required leg and torso pose"), Index != INDEX_NONE && Mesh->RequiredBones.Contains(Index)
					&& Mesh->GetBoneTransform(Index).IsValid())) return true;
				const FVector Point = Hero->GetActorTransform().InverseTransformPosition(Mesh->GetBoneTransform(Index).GetLocation());
				Csv += FString::Printf(TEXT(",%.3f,%.3f,%.3f"), Point.X, Point.Y, Point.Z);
			}
		}
		Csv += LINE_TERMINATOR;
		++Samples;
		MinChest = FMath::Min(MinChest,Chest);
		const FVector Span = Local->GetSocketLocation(TEXT("upperarm_r")) - Local->GetSocketLocation(TEXT("upperarm_l"));
		const FVector Right = FRotationMatrix(Rotation).GetUnitAxis(EAxis::Y);
		// At shallow pitches a segment behind the eye can be above the bottom plane.
		const FVector Look = Rotation.Vector();
		const double Behind = FMath::Min((View.ViewOrigin - Local->GetSocketLocation(TEXT("neck_01"))) | Look,
			(View.ViewOrigin - Local->GetSocketLocation(TEXT("head"))) | Look);
		const double Clearance = FMath::Max(FMath::Min(Neck, Head), Behind);
		MinNeck = FMath::Min(MinNeck, Clearance);
		const bool bView = !FMath::IsFinite(Clearance + Chest + Shoulder) || Clearance < 6 || Chest < 12 || Shoulder < 12 ||
			(Span.GetSafeNormal2D() | Right) < FMath::Cos(FMath::DegreesToRadians(30.));
		const FQuat Basis = Local->GetComponentQuat();
		const FQuat Facing = Basis * Anim->GetPoseDiagnostics().Consumed.FacingRotationCS * Basis.Inverse();
		const FVector Center = Local->GetComponentLocation();
		const FVector Shift = Pose.Consumed.StanceOffsetWorld;
		if (!ValidTurnStance(Pose.Consumed.bStanceFailed, Shift, Pose.Consumed.StanceSweeps, Facing)) ++BadLeg;
		auto MatchesCopy = [&](FName Bone)
		{
			FTransform Expected = Source->GetSocketTransform(Bone);
			Expected.SetLocation(Center + Shift + Facing.RotateVector(Expected.GetLocation() - Center));
			Expected.SetRotation(Facing * Expected.GetRotation());
			return Expected.Equals(Local->GetSocketTransform(Bone), .01);
		};
		if (bView) ++BadView;
		if (!MatchesCopy(TEXT("root")) || !MatchesCopy(TEXT("pelvis"))) ++BadLeg;
		for (const auto* Side : {TEXT("l"), TEXT("r")})
		{
			const FName Knee(*FString::Printf(TEXT("calf_%s"),Side));
			const FName Foot(*FString::Printf(TEXT("foot_%s"),Side));
			auto Rise = [&](auto* Mesh){ return Mesh->GetSocketLocation(Knee).Z - Mesh->GetSocketLocation(Foot).Z; };
			MinLeg = FMath::Min(MinLeg,Rise(Source));
			if ((Rise(Driver) > 5 && Rise(Source) <= 0) || FMath::Abs(Rise(Driver) - Rise(Source)) > 9
				|| !MatchesCopy(Knee) || !MatchesCopy(Foot)) ++BadLeg;
		}
		if (!bShot && (bView || Alpha >= .78))
		{
			bShot = true;
			Image = Prefix + TEXT("_") + P.Name + TEXT(".png");
			FScreenshotRequest::RequestScreenshot(Image, false, false, false, FIntRect(), true);
			return false;
		}
		if (!bFinalPose) return false;
		if (!Test.TestNotNull(TEXT("Turn profile owner"), Contact.Get())) return true;
		const auto Profile = Contact->EndContactProfile();
		auto CheckContact = [&](const TCHAR* Role, const FProjectContactTotals& Stats)
		{
			const FString Detail = FString::Printf(TEXT("TurnContact %s %s %s"), *Run, P.Name, *Stats.Describe(Role));
			Test.AddInfo(Detail);
			Test.TestTrue(Detail, ValidTurnContact(Stats, Samples));
		};
		CheckContact(TEXT("WorldBody"), Profile.World);
		CheckContact(TEXT("LocalBody"), Profile.Owner);
		const FString Report = FString::Printf(TEXT("TurnMatrix %s %s samples=%d turn=%.1f speed=%.1f neck=%.2f chest=%.2f knee=%.2f badView=%d badLeg=%d"),
			*Run, P.Name, Samples, YawTravel, PeakSpeed, MinNeck, MinChest, MinLeg, BadView, BadLeg);
		Test.AddInfo(Report);
		Test.TestTrue(Report, !BadLeg && !BadView && Samples > 2 && Hero->bIsCrouched == P.bCrouch
			&& (!P.Forward || PeakSpeed > 10) && FMath::Abs(YawTravel - P.Turn) < 1
			&& FMath::IsNearlyEqual(Rotation.Pitch, double(P.Pitch), .1));
		if (++Phase < UE_ARRAY_COUNT(TurnPhases))
		{
			Begin(Hero,PC);
			return false;
		}
		Test.TestTrue(TEXT("Save turn timeline"), FFileHelper::SaveStringToFile(Csv, *(Prefix + TEXT(".csv")),
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
		return true;
	}
};

class FCheckPlayerViewPIE final : public FCharacterPIECommand
{
	const FString Run = ProjectCharacterTest::ResolveCaptureRunId();
	FString Image;
	float Time = 0;
	int32 Shot = 0;

public:
	using FCharacterPIECommand::FCharacterPIECommand;

	bool Sample(UWorld* World, uint64 Frame) override
	{
		auto* PC = World ? World->GetFirstPlayerController() : nullptr;
		auto* Hero = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
		if (!Test.TestNotNull(TEXT("Possessed PIE character"), Hero)) return true;
		if (!Image.IsEmpty())
		{
			if (FScreenshotRequest::IsScreenshotRequested()) return false;
			Test.TestTrue(TEXT("PIE screenshot saved"), IFileManager::Get().FileSize(*Image) > 0);
			Image.Reset();
			Time = 0;
			if (++Shot == 2) return true;
		}
		Time += FMath::Min(World->GetDeltaSeconds(), .033f);
		PC->SetControlRotation(FRotator(-79, PC->GetControlRotation().Yaw, 0));
		if (Shot) Hero->AddMovementInput(Hero->GetActorForwardVector());
		if (Time < 1.f) return false;

		auto* Camera = Hero->FindComponentByClass<UCameraComponent>();
		auto* Local = ClipMatrixHelpers::FindOwnerVisibleMesh(Hero);
		auto* Anim = Local ? Cast<ULocalBodyAnimInstance>(Local->GetAnimInstance()) : nullptr;
		auto* Player = PC->GetLocalPlayer();
		FSceneViewProjectionData View;
		FPlane Bottom;
		if (!Test.TestTrue(TEXT("PIE player projection"), Player && Player->ViewportClient &&
			Player->GetProjectionData(Player->ViewportClient->Viewport, View) &&
			View.ComputeViewProjectionMatrix().GetFrustumBottomPlane(Bottom))) return true;
		Test.TestTrue(TEXT("PIE uses the assembled camera"), Camera && Camera->IsActive()
			&& PC->GetViewTarget() == Hero && Camera->GetComponentLocation().Equals(View.ViewOrigin, .1));
		auto* Source = ClipMatrixHelpers::BoundSource(Local);
		Test.TestTrue(TEXT("Owner copied the current world pose"), Anim && Source && ClipMatrixHelpers::HasPoseInputs(Hero, Local)
			&& Anim->GetPoseDiagnostics().Consumed.HasNeckTarget()
			&& Anim->GetPoseDiagnostics().ConsumedFrame == Anim->LastEvaluation
			&& Anim->GetPoseDiagnostics().CopyFrame == Frame && Anim->LastEvaluation == Frame
			&& Anim->GetPoseDiagnostics().SourceRevision == Source->GetBoneTransformRevisionNumber());
		if (!Local) return true;
		const double Neck = Bottom.PlaneDot(Local->GetSocketLocation(TEXT("neck_01")));
		const double Head = Bottom.PlaneDot(Local->GetSocketLocation(TEXT("head")));
		Test.TestTrue(TEXT("PIE neckline outside lower edge"), Neck >= 6 && Head >= 6);
		Test.TestTrue(TEXT("Maximum downlook"), FMath::IsNearlyEqual(PC->PlayerCameraManager->GetCameraRotation().Pitch, -79., .1));
		if (Shot) Test.TestTrue(TEXT("PIE moved"), Hero->GetVelocity().Size2D() > 10);
		const FString Dir = FPaths::ProjectSavedDir() / TEXT("Validation/ClipMatrix");
		IFileManager::Get().MakeDirectory(*Dir, true);
		Image = Dir / FString::Printf(TEXT("%s_PIE_%d.png"), *Run, Shot);
		Test.AddInfo(FString::Printf(TEXT("PIE %s %s camera=%s eye=%s neck=%.2f head=%.2f speed=%.1f image=%s"),
			*World->GetMapName(), *Hero->GetName(), *GetNameSafe(Camera), *View.ViewOrigin.ToString(),
			Neck, Head, Hero->GetVelocity().Size2D(), *FPaths::GetCleanFilename(Image)));
		FScreenshotRequest::RequestScreenshot(Image, false, false, false, FIntRect(), true);
		return false;
	}
};

bool StartCharacterViewTest(FAutomationTestBase& Test, TSharedRef<IAutomationLatentCommand> Command)
{
	if (!Test.TestTrue(TEXT("Requires an idle editor"), GEditor && !GEditor->IsPlaySessionInProgress())) return false;
	auto* Settings = NewObject<ULevelEditorPlaySettings>();
	Settings->SetPlayNetMode(PIE_Standalone);
	Settings->SetPlayNumberOfClients(1);
	Settings->SetRunUnderOneProcess(true);
	Settings->bLaunchSeparateServer = false;
	FRequestPlaySessionParams Request;
	Request.EditorPlaySettings = Settings;
	Request.bAllowOnlineSubsystem = false;
	auto& Automation = FAutomationTestFramework::Get();
	Automation.EnqueueLatentCommand(ProjectEditorAutomation::StartPIE(Request));
	Automation.EnqueueLatentCommand(Command);
	Automation.EnqueueLatentCommand(MakeShared<FEndPlayMapCommand>());
	return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectTurnContactTest, "ProjectIntegrationTests.Character.FirstPerson.TurnContact",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FProjectTurnContactTest::RunTest(const FString&)
{
	const FQuat Turn(FVector::UpVector, UE_HALF_PI);
	TestFalse(TEXT("Failed stance with zero displacement"), ValidTurnStance(true, FVector::ZeroVector, 2, Turn));
	TestTrue(TEXT("Clear stance needs no shift"), ValidTurnStance(false, FVector::ZeroVector, 0, FQuat::Identity));
	TestFalse(TEXT("Shift needs a sweep"), ValidTurnStance(false, FVector::ForwardVector, 0, Turn));
	TestTrue(TEXT("Resolved turned stance"), ValidTurnStance(false, FVector::ForwardVector, 2, Turn));
	FProjectContactTotals Stats;
	TestFalse(TEXT("Missing profile"), ValidTurnContact(Stats, 1));
	Stats.Poses = 1;
	TestTrue(TEXT("Observed clear pose"), ValidTurnContact(Stats, 1));
	Stats.Unresolved = 1;
	TestFalse(TEXT("Unresolved without shift"), ValidTurnContact(Stats, 1));
	Stats.Unresolved = 0;
	Stats.InitialOverlaps = 1;
	TestFalse(TEXT("Initially blocked without shift"), ValidTurnContact(Stats, 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectCrouchTurnTest, "ProjectIntegrationTests.Character.FirstPerson.CrouchTurn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FProjectCrouchTurnTest::RunTest(const FString&)
{
	return StartCharacterViewTest(*this, MakeShared<FCrouchTurnPIE>(*this));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectFirstPersonPIETest, "ProjectIntegrationTests.Character.FirstPerson.PlayInEditor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FProjectFirstPersonPIETest::RunTest(const FString&)
{
	return StartCharacterViewTest(*this, MakeShared<FCheckPlayerViewPIE>(*this));
}
#endif
