// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "DefinitionCharacter.h"

#if WITH_DEV_AUTOMATION_TESTS && UE_BUILD_DEVELOPMENT && !WITH_EDITOR
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Interfaces/IAssemblyCapability.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UnrealClient.h"

namespace ProjectCharacterLoopback
{
DEFINE_LOG_CATEGORY_STATIC(LogProjectLoopback, Log, All);

static USkeletalMeshComponent* Layer(ACharacter* Pawn, const TCHAR* Role)
{
	const FName Tag(*FString::Printf(TEXT("AssemblyRole=%s"), Role));
	auto Matches = Pawn->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), Tag);
	return Matches.Num() == 1 ? Cast<USkeletalMeshComponent>(Matches[0]) : nullptr;
}

static bool Ready(ADefinitionCharacter* Pawn, bool bOwner)
{
	const auto* Assembly = Pawn->FindComponentByInterface<IAssemblyCapability>();
	auto* Driver = Layer(Pawn, TEXT("DriverBody"));
	auto* Body = Layer(Pawn, TEXT("WorldBody"));
	auto* Head = Layer(Pawn, TEXT("Head"));
	auto* Local = Layer(Pawn, TEXT("LocalBody"));
	return Assembly && Assembly->GetCurrentAssemblyState() == EAssemblyState::Ready &&
		Driver && Driver == Pawn->GetMesh() && Driver->GetAnimInstance() &&
		Driver->GetAnimInstance()->GetClass() == Driver->GetAnimClass() && Driver->GetBoneTransformRevisionNumber() > 0 &&
		Body && Body->GetAnimInstance() && Body->IsVisible() && Body->CastShadow &&
		Head && Head->GetSkeletalMeshAsset() && Head->LeaderPoseComponent.Get() == Body && Head->IsVisible() && Head->CastShadow &&
		Body->FirstPersonPrimitiveType == EFirstPersonPrimitiveType::WorldSpaceRepresentation &&
		Head->FirstPersonPrimitiveType == EFirstPersonPrimitiveType::WorldSpaceRepresentation &&
		Local && Local->GetSkeletalMeshAsset() && Local->bOnlyOwnerSee && (Local->GetAnimInstance() != nullptr) == bOwner;
}

struct FProbe
{
	FString Dir;
	bool bHost = false;
	bool bPlaced = false;
	int32 Phase = 0;
	int32 Stable = 0;
	double StandingZ = 0, StandingHalfHeight = 0;
	FDelegateHandle DrawHandle;
	FString Waiting;

	bool Wait(const TCHAR* Reason)
	{
		Stable = 0;
		if (Waiting != Reason)
		{
			Waiting = Reason;
			UE_LOG(LogProjectLoopback, Display, TEXT("Waiting for %s"), Reason);
		}
		return true;
	}

	bool OnPlayerDraw()
	{
		// The runner advances only after both processes have recorded the same stance.
		if (Phase == 2)
		{
			if (!FPaths::FileExists(Dir / TEXT("finish"))) return true;
			FPlatformMisc::RequestExit(false);
			return false;
		}
		UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
		if (!World || World->GetNetMode() != (bHost ? NM_ListenServer : NM_Client) ||
			World->GetOutermost()->GetName() != TEXT("/Game/Project/Maps/Test/ClipMatrix_CleanMap"))
			return Wait(TEXT("network world"));
		auto* Net = World->GetNetDriver();
		if (!Net || (bHost && Net->ClientConnections.Num() != 1)) return Wait(TEXT("single connection"));
		auto* Peer = bHost ? Net->ClientConnections[0].Get() : Net->ServerConnection.Get();
		if (!Peer || Peer->LowLevelGetRemoteAddress(false) != TEXT("127.0.0.1")) return Wait(TEXT("loopback peer"));

		auto* PC = World->GetFirstPlayerController();
		auto* Own = PC ? Cast<ADefinitionCharacter>(PC->GetPawn()) : nullptr;
		ADefinitionCharacter* Other = nullptr;
		for (TActorIterator<ADefinitionCharacter> It(World); It; ++It)
		{
			if (*It != Own && It->GetPlayerState()) Other = *It;
		}
		if (!Own || !Other || !Own->IsLocallyControlled() || Other->IsLocallyControlled() ||
			!Own->GetPlayerState() || Own->GetPlayerState() == Other->GetPlayerState() ||
			Own->GetLocalRole() != (bHost ? ROLE_Authority : ROLE_AutonomousProxy) ||
			Other->GetLocalRole() != (bHost ? ROLE_Authority : ROLE_SimulatedProxy)) return Wait(TEXT("two possessed pawns"));
		if (!bPlaced && bHost)
		{
			bPlaced = Own->TeleportTo(Other->GetActorLocation() + Other->GetActorForwardVector() * 320., Own->GetActorRotation());
			Own->ForceNetUpdate();
			return Wait(TEXT("host placement"));
		}
		const FVector Delta = Other->GetActorLocation() - Own->GetActorLocation();
		if (FMath::Abs(Delta.Size2D() - 320.) > 10.) return Wait(TEXT("replicated placement"));
		PC->SetControlRotation(FRotator(-10., Delta.Rotation().Yaw, 0.));
		if (PC->GetViewTarget() != Own || !Own->GetFirstPersonCamera() || !Ready(Own, true) || !Ready(Other, false))
			return Wait(TEXT("owner view and complete external presentation"));
		if (Phase == 1)
		{
			if (!FPaths::FileExists(Dir / TEXT("crouch"))) return true;
			if (!Own->bIsCrouched) Own->Crouch();
		}
		if (Own->bIsCrouched != (Phase == 1) || Other->bIsCrouched != (Phase == 1)) return Wait(TEXT("replicated stance"));
		const double Z = Layer(Other, TEXT("WorldBody"))->GetSocketLocation(TEXT("head")).Z;
		const double HalfHeight = Other->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (!FMath::IsFinite(Z) || (Phase && (HalfHeight >= StandingHalfHeight || StandingZ - Z < StandingHalfHeight - HalfHeight)))
			return Wait(TEXT("remote head follows crouch"));
		if (++Stable < 30) return true;

		auto* View = GEngine->GameViewport->Viewport;
		TArray<FColor> Pixels;
		if (!View || !GetViewportScreenShot(View, Pixels)) return Wait(TEXT("viewport"));
		const FIntPoint Size = View->GetSizeXY();
		if (Pixels.IsEmpty() || Pixels.Num() != Size.X * Size.Y) return Wait(TEXT("complete viewport"));
		for (auto& Pixel : Pixels) Pixel.A = 255;
		const TCHAR* Side = bHost ? TEXT("host") : TEXT("client");
		const FString Path = Dir / FString::Printf(TEXT("%s-%d.png"), Side, Phase);
		if (!FImageUtils::SaveImageByExtension(*Path, FImageView(Pixels.GetData(), Size.X, Size.Y)))
			return Wait(TEXT("image export"));
		UE_LOG(LogProjectLoopback, Display, TEXT("Captured %s phase=%d own=%d remote=%d headZ=%.2f"), Side, Phase,
			Own->GetPlayerState()->GetPlayerId(), Other->GetPlayerState()->GetPlayerId(), Z);
		StandingZ = Z;
		StandingHalfHeight = HalfHeight;
		Stable = 0;
		++Phase;
		return true;
	}
};

static FAutoConsoleCommand Verify(TEXT("Project.Character.PackagedLoopback"), TEXT("Check the two local packaged views."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		const TCHAR* Args = FCommandLine::Get();
		FString Address;
		auto Probe = MakeShared<FProbe>();
		if (!FPlatformProperties::RequiresCookedData() || !FParse::Value(Args, TEXT("MULTIHOME="), Address) ||
			Address != TEXT("127.0.0.1") || !FParse::Value(Args, TEXT("ProjectLoopbackDir="), Probe->Dir) ||
			!FPaths::DirectoryExists(Probe->Dir)) return;
		Probe->bHost = FParse::Param(Args, TEXT("ProjectLoopbackHost"));
		// In packaged offscreen mode the back buffer is blank outside the viewport draw.
		auto* Viewport = GEngine ? GEngine->GameViewport.Get() : nullptr;
		if (!Viewport) return;
		Probe->DrawHandle = Viewport->OnEndDraw().AddLambda([Probe, Viewport]()
		{
			if (!Probe->OnPlayerDraw()) Viewport->OnEndDraw().Remove(Probe->DrawHandle);
		});
	}));
}
#endif
