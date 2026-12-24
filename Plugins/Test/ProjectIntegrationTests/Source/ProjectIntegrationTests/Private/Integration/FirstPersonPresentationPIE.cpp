// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Misc/AutomationTest.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "ClipMatrix/ArmContactEnvelope.h"
#include "ClipMatrix/ClipMatrixHelpers.h"
#include "Components/BoxComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "ImageUtils.h"
#include "VisualBodyContactCapability.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Support/CharacterTestRunContext.h"
#include "Tests/AutomationEditorCommon.h"
#include "Tests/ProjectEditorPlaySession.h"
#include "UnrealClient.h"

namespace
{
class FCheckTwoHeroClients final : public IAutomationLatentCommand
{
	FAutomationTestBase& Test;
	const FString Run = ProjectCharacterTest::ResolveCaptureRunId();
	double Start = 0;
	uint64 Last = 0;
	int32 Phase = 0;
	int32 Frames = 0;
	double StandingHeadZ[2] = {};
	FPlane Corner[2][2];

	// Query-only geometry in each client world isolates the simulated proxy's contact cost.
	void PlaceCorner(USkeletalMeshComponent* Body, int32 Client)
	{
		const FVector Hand = Body->GetSocketLocation(TEXT("hand_r"));
		const FVector Radial = (Hand - Body->GetSocketLocation(TEXT("spine_03"))).GetSafeNormal2D();
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FVector Out = Radial.RotateAngleAxis(Side ? 45. : -45., FVector::UpVector);
			const FVector Face = Hand + Out * 3.;
			Corner[Client][Side] = FPlane(Face, -Out);
			auto* Wall = NewObject<UBoxComponent>(Body->GetWorld()->GetWorldSettings());
			Wall->InitBoxExtent(FVector(1., 90., 90.));
			Wall->SetWorldTransform(FTransform(Out.Rotation(), Face + Out));
			Wall->SetCollisionProfileName(TEXT("BlockAll"));
			Wall->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Wall->RegisterComponent();
		}
	}

	bool Wait(const FString& Reason)
	{
		Frames = 0;
		if (FPlatformTime::Seconds() - Start < 30.) return false;
		Test.AddError(FString::Printf(TEXT("TwoClients %s phase=%d timed out: %s"), *Run, Phase, *Reason));
		return true;
	}

	bool Save(FViewport* Viewport, int32 Client)
	{
		const FIntPoint Size = Viewport->GetSizeXY();
		TArray<FColor> Pixels;
		if (!GetViewportScreenShot(Viewport, Pixels) || Pixels.IsEmpty() || Pixels.Num() != Size.X * Size.Y) return false;
		for (auto& Pixel : Pixels) Pixel.A = 255;
		const FString Dir = FPaths::ProjectSavedDir() / TEXT("Validation/ClipMatrix");
		IFileManager::Get().MakeDirectory(*Dir, true);
		const FString File = Dir / FString::Printf(TEXT("%s_TwoClients_%d_%d.png"), *Run, Client, Phase);
		return FImageUtils::SaveImageByExtension(*File, FImageView(Pixels.GetData(), Size.X, Size.Y));
	}

public:
	explicit FCheckTwoHeroClients(FAutomationTestBase& InTest) : Test(InTest) {}

	bool Update() override
	{
		if (Last == GFrameCounter) return false;
		Last = GFrameCounter;
		if (!Start) Start = FPlatformTime::Seconds();
		TArray<UWorld*> Clients;
		UWorld* Server = nullptr;
		for (const auto& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType != EWorldType::PIE || !Context.World()) continue;
			if (Context.World()->GetNetMode() == NM_Client) Clients.Add(Context.World());
			if (Context.World()->GetNetMode() == NM_DedicatedServer) Server = Context.World();
		}
		if (!Server || Clients.Num() != 2) return Wait(FString::Printf(TEXT("server=%d client worlds=%d"), !!Server, Clients.Num()));
		TArray<ACharacter*> Pawns;
		for (auto It = Server->GetPlayerControllerIterator(); It; ++It)
		{
			if (It->IsValid())
			{
				if (auto* Pawn = Cast<ACharacter>(It->Get()->GetPawn())) Pawns.Add(Pawn);
			}
		}
		if (Pawns.Num() != 2) return Wait(FString::Printf(TEXT("%d possessed server characters"), Pawns.Num()));
		if (!Phase)
		{
			const FVector Goal = Pawns[0]->GetActorLocation() + Pawns[0]->GetActorForwardVector() * 320;
			if (!Test.TestTrue(TEXT("Place second pawn on clean floor"),
				Pawns[1]->TeleportTo(Goal, Pawns[1]->GetActorRotation()))) return true;
			Pawns[1]->ForceNetUpdate();
			Phase = 1;
			return false;
		}

		ACharacter* Own[2] = {};
		ACharacter* Other[2] = {};
		FViewport* Views[2] = {};
		for (int32 I = 0; I < 2; ++I)
		{
			auto* PC = Clients[I]->GetFirstPlayerController();
			auto* Player = PC ? PC->GetLocalPlayer() : nullptr;
			if (!Player || !Player->ViewportClient || !Player->ViewportClient->Viewport) return Wait(TEXT("missing local viewport"));
			Views[I] = Player->ViewportClient->Viewport;
			Own[I] = Cast<ACharacter>(PC->GetPawn());
			for (TActorIterator<ACharacter> It(Clients[I]); It; ++It)
			{
				if (It->GetLocalRole() == ROLE_SimulatedProxy && It->GetPlayerState()) Other[I] = *It;
			}
			auto* Hero = Own[I];
			auto* Remote = Other[I];
			if (!Hero || Hero->GetLocalRole() != ROLE_AutonomousProxy || !Hero->GetPlayerState() || !Remote)
				return Wait(FString::Printf(TEXT("client=%d owner=%s remote=%s"), I, *GetNameSafe(Hero), *GetNameSafe(Remote)));
			const FVector Delta = Remote->GetActorLocation() - Hero->GetActorLocation();
			if (FMath::Abs(Delta.Size2D() - 320) > 10) return Wait(TEXT("replicated pawn placement"));
			PC->SetControlRotation(FRotator(-10, Delta.Rotation().Yaw, 0));
			auto* Local = ClipMatrixHelpers::FindMeshByRole(Hero, TEXT("LocalBody"));
			auto* Body = ClipMatrixHelpers::FindMeshByRole(Remote, TEXT("WorldBody"));
			auto* Head = ClipMatrixHelpers::FindMeshByRole(Remote, TEXT("Head"));
			auto* Copy = ClipMatrixHelpers::FindMeshByRole(Remote, TEXT("LocalBody"));
			if (!Local || !Body || !Head || !Copy || !ClipMatrixHelpers::HasPoseInputs(Hero, Local) ||
				!Body->GetAnimInstance() || !Head->GetSkeletalMeshAsset() || Head->LeaderPoseComponent.Get() != Body)
				return Wait(FString::Printf(TEXT("client=%d owner=%s local=%s proxy=%s body=%s head=%s copy=%s serverBody=%s"),
					I, *GetNameSafe(Hero), *GetNameSafe(Local), *GetNameSafe(Remote), *GetNameSafe(Body), *GetNameSafe(Head),
					*GetNameSafe(Copy), *GetNameSafe(ClipMatrixHelpers::FindMeshByRole(Pawns[0], TEXT("WorldBody")))));
			if (!Test.TestTrue(TEXT("Owner-only pose and complete remote representation"),
				PC->GetViewTarget() == Hero && Local->bOnlyOwnerSee && Local->GetAnimInstance()
				&& Copy->bOnlyOwnerSee && !Copy->GetAnimInstance()
				&& Body->IsVisible() && Head->IsVisible() && Body->CastShadow && Head->CastShadow
				&& Body->FirstPersonPrimitiveType == EFirstPersonPrimitiveType::WorldSpaceRepresentation
				&& Head->FirstPersonPrimitiveType == EFirstPersonPrimitiveType::WorldSpaceRepresentation)) return true;
			if (Hero->bIsCrouched != (Phase >= 2) || Remote->bIsCrouched != (Phase >= 2)) return Wait(TEXT("replicated stance"));
			if (Phase == 3 && Frames > 0)
			{
				for (const FString& Side : { FString(TEXT("l")), FString(TEXT("r")) })
				{
					ClipMatrixHelpers::FArmContactEnvelope Arm;
					if (!Test.TestTrue(TEXT("Remote arm geometry"),
						ClipMatrixHelpers::FArmContactEnvelope::Read(*Body, Side, Arm))) return true;
					for (const auto& Plane : Corner[I])
					{
						if (Arm.Clears(Plane)) continue;
						Test.AddError(FString::Printf(TEXT("Remote corner client=%d frame=%llu arm=%s elbow=%.3f wrist=%.3f radius=%.3f"),
							I, Last, *Side, Plane.PlaneDot(Arm.Elbow), Plane.PlaneDot(Arm.Wrist), Arm.Radius()));
						return true;
					}
				}
			}
		}
		for (int32 I = 0; I < 2; ++I)
		{
			if (Own[I]->GetPlayerState()->GetPlayerId() != Other[1-I]->GetPlayerState()->GetPlayerId()
				|| Own[I]->GetPlayerState()->GetPlayerId() == Other[I]->GetPlayerState()->GetPlayerId())
				return Wait(TEXT("distinct reciprocal remote identities"));
		}
		if (!Frames)
		{
			for (auto* Remote : Other)
			{
				auto* Capability = Remote->FindComponentByClass<UVisualBodyContactCapability>();
				if (!Test.TestNotNull(TEXT("Remote presentation capability"), Capability)) return true;
				Capability->BeginContactProfile();
			}
		}
		if (++Frames < 50) return false;
		if (!Test.TestTrue(TEXT("Independent player views"), Views[0] != Views[1])) return true;
		for (int32 I = 0; I < 2; ++I)
		{
			auto* Capability = Other[I]->FindComponentByClass<UVisualBodyContactCapability>();
			if (!Test.TestNotNull(TEXT("Remote capability remained active"), Capability)) return true;
			const FProjectContactProfile Profile = Capability->EndContactProfile();
			Test.TestTrue(TEXT("Remote world contact evaluated"), Profile.World.IsClear() && Profile.Owner.Poses == 0);
			Test.AddInfo(Profile.World.Describe(TEXT("Remote")));
			auto* Body = ClipMatrixHelpers::FindMeshByRole(Other[I], TEXT("WorldBody"));
			const double Z = Body->GetSocketLocation(TEXT("head")).Z;
			Test.AddInfo(FString::Printf(TEXT("TwoClients %s client=%d phase=%d owner=%d remote=%d headZ=%.2f"),
				*Run, I, Phase, Own[I]->GetPlayerState()->GetPlayerId(), Other[I]->GetPlayerState()->GetPlayerId(), Z));
			if (Phase == 1) StandingHeadZ[I] = Z;
			else Test.TestTrue(TEXT("Remote head follows crouch"), Z < StandingHeadZ[I] - 15);
			if (Phase == 3)
			{
				Test.TestTrue(TEXT("Remote corrected contact"), Profile.World.ContactPoses > 0 && Profile.World.VisitedBones > 0);
			}
			else Test.TestTrue(TEXT("Read this client's viewport"), Save(Views[I], I));
			if (Phase == 2) PlaceCorner(Body, I);
			if (Phase == 1) Own[I]->Crouch();
		}
		Frames = 0;
		Start = FPlatformTime::Seconds();
		return ++Phase > 3;
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectHeroTwoClients, "ProjectIntegrationTests.Character.FirstPerson.TwoClients",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FProjectHeroTwoClients::RunTest(const FString&)
{
	if (!TestTrue(TEXT("Requires an idle editor"), GEditor && !GEditor->IsPlaySessionInProgress())) return false;
	auto* Settings = NewObject<ULevelEditorPlaySettings>();
	Settings->SetPlayNetMode(PIE_Client);
	Settings->SetPlayNumberOfClients(2);
	Settings->SetRunUnderOneProcess(true);
	Settings->bLaunchSeparateServer = false;
	FRequestPlaySessionParams Request;
	Request.EditorPlaySettings = Settings;
	Request.bAllowOnlineSubsystem = false;
	auto& Automation = FAutomationTestFramework::Get();
	Automation.EnqueueLatentCommand(ProjectEditorAutomation::StartPIE(Request));
	Automation.EnqueueLatentCommand(MakeShared<FCheckTwoHeroClients>(*this));
	Automation.EnqueueLatentCommand(MakeShared<FEndPlayMapCommand>());
	return true;
}
#endif
