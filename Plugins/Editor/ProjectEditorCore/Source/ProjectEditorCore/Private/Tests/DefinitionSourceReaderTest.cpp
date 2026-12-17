#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS

#include "DefinitionSourceReader.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDefinitionPythonBootstrapTest,
	"Project.DefinitionGenerator.Discovery.PythonBootstrapFallback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDefinitionPythonBootstrapTest::RunTest(const FString& Parameters)
{
	const FString Missing = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / FGuid::NewGuid().ToString());
	const FString Installed = FDefinitionSourceReader::PythonBootstraps()[0];
	FString Python, Error;
	TestTrue(TEXT("UBT found the bundled interpreter"), FPaths::FileExists(Installed));
	TestFalse(TEXT("Missing bootstrap fails closed"), FDefinitionSourceReader::SelectPython({Missing}, Python, Error));
	TestTrue(TEXT("Diagnostic identifies the missing launcher"), Error.Contains(Missing));
	TestTrue(TEXT("Next launcher can run the shared selector"), FDefinitionSourceReader::SelectPython({Missing, Installed}, Python, Error));
	return TestTrue(TEXT("Selector returned an available interpreter"), FPaths::FileExists(Python));
}

#endif
