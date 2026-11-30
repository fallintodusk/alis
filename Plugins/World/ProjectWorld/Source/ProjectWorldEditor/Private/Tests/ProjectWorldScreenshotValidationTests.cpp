// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "Misc/AutomationTest.h"
#include "Presentation/ProjectWorldScreenshotValidation.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "Misc/Paths.h"
#include "Utilities/ProjectSha256.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FProjectWorldScreenshotValidationTest,
	"Project.World.Presentation.ScreenshotValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectWorldScreenshotValidationTest::RunTest(const FString& Parameters)
{
	constexpr int32 Width = 64;
	constexpr int32 Height = 64;
	FString Error;
	TArray<FColor> White;
	White.Init(FColor::White, Width * Height);
	TestFalse(TEXT("A white frame is rejected."),
		ProjectWorldScreenshotValidation::ValidatePixels(Width, Height, White, Error));

	TArray<FColor> Varied;
	Varied.SetNumUninitialized(Width * Height);
	for (int32 Index = 0; Index < Varied.Num(); ++Index)
	{
		Varied[Index] = Index % 2 == 0 ? FColor(30, 90, 20) : FColor(160, 180, 120);
	}
	Error.Reset();
	TestTrue(TEXT("A varied rendered frame is accepted."),
		ProjectWorldScreenshotValidation::ValidatePixels(Width, Height, Varied, Error));

	const FString Folder = FPaths::ProjectDir() / TEXT("tmp/world/screenshot_validation") /
		FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString AcceptedPath = Folder / TEXT("tour.png");
	const FString RejectedPath = Folder / TEXT("tour.rejected.png");
	FImage Image(Width, Height, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
	for (int32 Index = 0; Index < Width * Height; ++Index)
	{
		Image.AsBGRA8()[Index] = Index % 8 == 0 ? FColor(13, 4, 4) : FColor(2, 2, 2);
	}
	TestFalse(TEXT("A near-black image fails with evidence retention enabled."),
		ProjectWorldScreenshotValidation::ValidateAndSaveImage(Image, AcceptedPath, RejectedPath, Error));
	TestFalse(TEXT("Rejection never creates an accepted image."), IFileManager::Get().FileExists(*AcceptedPath));
	FString Hash;
	TestTrue(TEXT("The error binds the rejected PNG to its SHA-256."),
		FProjectSha256::HashFile(RejectedPath, Hash) && Hash.Len() == 64 && Error.Contains(Hash));
	FString FileError;
	TestFalse(TEXT("The retained image reproduces the original rejection."),
		ProjectWorldScreenshotValidation::ValidateFile(RejectedPath, FileError));
	TestTrue(TEXT("The retained image has the original rejection metrics."),
		FileError.StartsWith(TEXT("The screenshot is visually blank (range=11,")) && Error.StartsWith(FileError));

	IFileManager::Get().Delete(*RejectedPath);
	Error.Reset();
	TestFalse(TEXT("Default capture behavior rejects without emitting failure pixels."),
		ProjectWorldScreenshotValidation::ValidateAndSaveImage(Image, AcceptedPath, FString(), Error));
	TestFalse(TEXT("Default capture leaves no PNG."), IFileManager::Get().FileExists(*AcceptedPath) ||
		IFileManager::Get().FileExists(*RejectedPath));
	FMemory::Memcpy(Image.AsBGRA8().GetData(), Varied.GetData(), Varied.Num() * sizeof(FColor));
	Error.Reset();
	TestTrue(TEXT("A varied frame writes the accepted image."),
		ProjectWorldScreenshotValidation::ValidateAndSaveImage(Image, AcceptedPath, RejectedPath, Error));
	TestTrue(TEXT("The accepted image still passes file validation."),
		ProjectWorldScreenshotValidation::ValidateFile(AcceptedPath, FileError));
	TestFalse(TEXT("Acceptance emits no rejection image."), IFileManager::Get().FileExists(*RejectedPath));
	IFileManager::Get().Delete(*AcceptedPath);
	IFileManager::Get().DeleteDirectory(*Folder);
	return true;
}

#endif
