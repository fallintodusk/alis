// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Misc/AutomationTest.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "ClipMatrix/ClipMatrixHelpers.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Materials/MaterialInterface.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Support/CharacterTestRunContext.h"
#include "Tests/AutomationEditorCommon.h"
#include "Tests/ProjectEditorPlaySession.h"
#include "UnrealClient.h"

namespace
{
class FCheckHeroMirror final : public IAutomationLatentCommand
{
	FAutomationTestBase& Test;
	const FString Run = ProjectCharacterTest::ResolveCaptureRunId();
	const FString Prefix = FPaths::ProjectSavedDir() / TEXT("Validation/ClipMatrix") / (Run + TEXT("_Reflection_"));
	FVector Surface = FVector::ZeroVector;
	FVector Normal = FVector::ZeroVector;
	FVector2D HeadPixel, ChestPixel;
	FIntPoint Size;
	uint64 Last = 0;
	int32 Shot = 0, Frames = 0;
	bool bPending = false;
	FImage Full;

	// Compare each missing part to the intact reflection at its projected position.
	// An off-axis patch gives the temporal noise floor on the same mirror.
	double Difference(const FImage& Control, FVector2D Center) const
	{
		const int32 Radius = FMath::Max(3, Size.Y / 50);
		double Total = 0;
		for (int32 Y = -Radius; Y <= Radius; ++Y)
		{
			for (int32 X = -Radius; X <= Radius; ++X)
			{
				const int32 U = FMath::RoundToInt(Center.X) + X;
				const int32 V = FMath::RoundToInt(Center.Y) + Y;
				if (U < 0 || V < 0 || U >= Size.X || V >= Size.Y) return -1;
				const auto Diff = Full.GetOnePixelLinear(U,V) - Control.GetOnePixelLinear(U,V);
				Total += FMath::Max3(FMath::Abs(Diff.R), FMath::Abs(Diff.G), FMath::Abs(Diff.B));
			}
		}
		return Total / FMath::Square(2 * Radius + 1);
	}

public:
	explicit FCheckHeroMirror(FAutomationTestBase& InTest) : Test(InTest) {}

	bool Update() override
	{
		if (Last == GFrameCounter) return false;
		Last = GFrameCounter;
		UWorld* World = GEditor->PlayWorld;
		auto* PC = World ? World->GetFirstPlayerController() : nullptr;
		auto* Hero = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
		auto* Player = PC ? PC->GetLocalPlayer() : nullptr;
		auto* Head = ClipMatrixHelpers::FindMeshByRole(Hero, TEXT("Head"));
		auto* Body = ClipMatrixHelpers::FindMeshByRole(Hero, TEXT("WorldBody"));
		if (!Test.TestTrue(TEXT("Hero owner camera and world representation"),
			Hero && PC->GetViewTarget() == Hero && Player && Player->ViewportClient &&
			Player->ViewportClient->Viewport && Head && Body && Head->LeaderPoseComponent.Get() == Body)) return true;

		if (!Shot && !Frames)
		{
			auto* Material = LoadObject<UMaterialInterface>(nullptr,
				TEXT("/Engine/EditorMeshes/ColorCalibrator/M_ChromeBall.M_ChromeBall"));
			auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			if (!Test.TestTrue(TEXT("Chrome fixture and world ray visibility"),
				Material && Cube && Head->bVisibleInRayTracing && Body->bVisibleInRayTracing)) return true;
			Normal = FRotator(0, PC->GetControlRotation().Yaw, 0).Vector();
			Surface = Hero->GetActorLocation() + Normal * 155;
			auto* Mirror = NewObject<UStaticMeshComponent>(World->GetWorldSettings());
			Mirror->SetMobility(EComponentMobility::Movable);
			Mirror->SetStaticMesh(Cube);
			Mirror->SetMaterial(0, Material);
			Mirror->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mirror->SetCastShadow(false);
			Mirror->SetWorldTransform(FTransform(Normal.Rotation(), Surface + Normal, FVector(.02, 4, 3)));
			Mirror->RegisterComponent();
			PC->SetControlRotation(FRotator(-12, Normal.Rotation().Yaw, 0));
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(Prefix), true);
		}
		const FString File = Prefix + FString::FromInt(Shot) + TEXT(".png");
		if (!bPending)
		{
			if (++Frames < 80) return false;
			if (!Shot)
			{
				Size = Player->ViewportClient->Viewport->GetSizeXY();
				auto Project = [&](FName Joint, FVector2D& Pixel)
				{
					const FVector P = Body->GetSocketLocation(Joint);
					const FVector Image = P + 2. * ((Surface - P) | Normal) * Normal;
					return PC->ProjectWorldLocationToScreen(Image, Pixel);
				};
				if (!Test.TestTrue(TEXT("Projected reflected joints"),
					Project(TEXT("head"), HeadPixel) && Project(TEXT("spine_05"), ChestPixel))) return true;
			}
			FScreenshotRequest::RequestScreenshot(File, false, false, false, FIntRect(), true);
			bPending = true;
			return false;
		}
		if (FScreenshotRequest::IsScreenshotRequested()) return false;
		FImage Image;
		if (!Test.TestTrue(TEXT("Read mirror viewport"), FImageUtils::LoadImage(*File, Image)
			&& Image.SizeX == Size.X && Image.SizeY == Size.Y)) return true;
		Test.AddInfo(FString::Printf(TEXT("Reflection %s shot=%d image=%s"), *Run, Shot, *File));
		if (!Shot)
		{
			Full = MoveTemp(Image);
			Head->SetVisibleInRayTracing(false);
		}
		else
		{
			const FVector2D Pixel = Shot == 1 ? HeadPixel : ChestPixel;
			const double Signal = Difference(Image, Pixel);
			const double Noise = Difference(Image, Pixel + FVector2D(Size.X * .22, 0));
			Test.TestTrue(FString::Printf(TEXT("Mirror %s image delta %.4f background %.4f pixel %s"),
				Shot == 1 ? TEXT("head") : TEXT("body"), Signal, Noise, *Pixel.ToString()),
				Noise >= 0 && Signal > .02 && Signal > 2. * Noise);
			Head->SetVisibleInRayTracing(true);
			Body->SetVisibleInRayTracing(Shot == 2);
		}
		Frames = 0;
		bPending = false;
		return ++Shot == 3;
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectHeroReflection, "ProjectIntegrationTests.Character.FirstPerson.Reflection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FProjectHeroReflection::RunTest(const FString&)
{
	if (!TestTrue(TEXT("Requires an idle editor"), GEditor && !GEditor->IsPlaySessionInProgress())) return false;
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
	Automation.EnqueueLatentCommand(MakeShared<FCheckHeroMirror>(*this));
	Automation.EnqueueLatentCommand(MakeShared<FEndPlayMapCommand>());
	return true;
}
#endif
