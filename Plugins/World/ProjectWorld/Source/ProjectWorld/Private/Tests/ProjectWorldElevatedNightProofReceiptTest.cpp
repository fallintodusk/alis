// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#if UE_BUILD_DEVELOPMENT && WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Presentation/ProjectWorldGroundedNightProof.h"

using ProjectWorldGroundedNightProof::WriteTourComparisonReceipt;


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectWorldElevatedNightProofReceiptTest,
	"Project.World.Presentation.ElevatedNightProofReceipt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectWorldElevatedNightProofReceiptTest::RunTest(const FString& Parameters)
{
	const FString Root = FPaths::ProjectDir() / TEXT("tmp/world/elevated_night_proof") / FGuid::NewGuid().ToString();
	const FString ImagePath = Root / TEXT("tour-main-viewport.png");
	const FString ReportPath = Root / TEXT("tour-main-viewport.txt");
	if (!TestTrue(TEXT("The test evidence directory is created."), IFileManager::Get().MakeDirectory(*Root, true)))
	{
		return false;
	}

	FImage Image(64, 64, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
	for (FColor& Pixel : Image.AsBGRA8())
	{
		Pixel = FColor::Black;
	}
	if (!TestTrue(TEXT("The blank PNG fixture is written."), FImageUtils::SaveImageByExtension(*ImagePath, Image)))
	{
		return false;
	}
	FString Error, Report;
	TestFalse(TEXT("Recording an invalid image still rejects the proof."), WriteTourComparisonReceipt(ImagePath, ReportPath, Error));
	TestTrue(TEXT("The PNG and its rejection details are retained."),
		IFileManager::Get().FileExists(*ImagePath) && FFileHelper::LoadFileToString(Report, *ReportPath) &&
		Report.StartsWith(TEXT("accepted=0\n")) && Error.Contains(TEXT("visually blank")) && Report.Contains(Error));

	for (int64 Index = 0; Index < Image.AsBGRA8().Num(); Index += 2)
	{
		Image.AsBGRA8()[Index] = FColor(60, 90, 130);
	}
	if (!TestTrue(TEXT("The valid PNG fixture is written."), FImageUtils::SaveImageByExtension(*ImagePath, Image)))
	{
		return false;
	}
	Error.Reset();
	TestTrue(TEXT("A valid image produces an accepted comparison."), WriteTourComparisonReceipt(ImagePath, ReportPath, Error));
	TestTrue(TEXT("The accepted report agrees with the in-process result."),
		FFileHelper::LoadFileToString(Report, *ReportPath) && Report.StartsWith(TEXT("accepted=1\n")) && Error.IsEmpty());
	TestFalse(TEXT("A valid image requires a written comparison report."), WriteTourComparisonReceipt(ImagePath, Root, Error));
	TestEqual(TEXT("Report write refusal is explicit."), Error, FString(TEXT("tour-comparison-write-failed")));
	return true;
}
#endif
