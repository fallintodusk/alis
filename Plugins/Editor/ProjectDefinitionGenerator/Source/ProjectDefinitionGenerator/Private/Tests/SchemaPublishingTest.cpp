// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#if WITH_DEV_AUTOMATION_TESTS

#include "DefinitionGeneratorEditorSubsystem.h"
#include "DefinitionGeneratorSubsystem.h"
#include "DefinitionEvents.h"
#include "DefinitionSourceScope.h"
#include "DefinitionSourceReader.h"
#include "GenerateDefinitionsCommandlet.h"
#include "Editor.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "ObjectTools.h"
#include "UObject/Package.h"

#if PLATFORM_WINDOWS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDefinitionPythonBootstrapTest,
	"Project.DefinitionGenerator.Discovery.PythonBootstrapFallback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDefinitionPythonBootstrapTest::RunTest(const FString& Parameters)
{
	const FString Missing = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / FGuid::NewGuid().ToString());
	const FString Installed = FPaths::ConvertRelativePathToFull(FPaths::EngineDir() / TEXT("Binaries/ThirdParty/Python3/Win64/python.exe"));
	FString Python, Error;
	TestFalse(TEXT("Missing bootstrap fails closed"), FDefinitionSourceReader::SelectPython({Missing}, Python, Error));
	TestTrue(TEXT("Diagnostic identifies the missing launcher"), Error.Contains(Missing));
	TestTrue(TEXT("Next launcher can run the shared selector"), FDefinitionSourceReader::SelectPython({Missing, Installed}, Python, Error));
	return TestTrue(TEXT("Selector returned an available interpreter"), FPaths::FileExists(Python));
}
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDefinitionSchemaDismissTest,
	"Project.DefinitionGenerator.SharedSchema.DismissAndPublish",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDefinitionSchemaDismissTest::RunTest(const FString& Parameters)
{
	auto* Generator = UDefinitionGeneratorSubsystem::Get();
	auto* Editor = GEditor->GetEditorSubsystem<UDefinitionGeneratorEditorSubsystem>();
	const FString Suffix = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Type = TEXT("TestType") + Suffix;
	const TArray<FString> Owners = {TEXT("TestDesign") + Suffix, TEXT("TestResource") + Suffix};
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectPluginsDir() / TEXT("Test"));
	TArray<FString> Dirs, Descriptors, Mounted, Sources;
	TArray<UObject*> Assets;
	auto& Plugins = IPluginManager::Get();
	auto& Files = IFileManager::Get();
	const auto Pending = Editor->PendingRegenerationFiles;
	const auto Counts = Editor->OutOfDateCounts;
	const bool bDismissed = Editor->bDismissedUntilChange;
	ON_SCOPE_EXIT
	{
		if (!Assets.IsEmpty()) ObjectTools::DeleteObjects(Assets, false);
		Editor->OnDismissClicked();
		Editor->PendingRegenerationFiles = Pending;
		Editor->OutOfDateCounts = Counts;
		Editor->bDismissedUntilChange = bDismissed;
		FText Reason;
		for (const FString& Owner : Mounted) Plugins.UnmountExplicitlyLoadedPlugin(Owner, &Reason);
		for (const FString& Desc : Descriptors) Plugins.RemoveFromPluginsList(Desc, &Reason);
		Generator->UnregisterDefinitionType(Type);
		Generator->UnregisterDefinitionType(Owners[1] + TEXT("/") + Type);
		for (const FString& Dir : Dirs) Files.DeleteDirectory(*Dir, false, true);
	};
	for (int32 Index = 0; Index < Owners.Num(); ++Index)
	{
		const FString& Owner = Owners[Index];
		const FString Dir = Root / Owner;
		if (Files.DirectoryExists(*Dir) || !Files.MakeDirectory(*(Dir / TEXT("Data/Entries")), true)) return false;
		Dirs.Add(Dir);
		Files.MakeDirectory(*(Dir / TEXT("Content")), true);
		const FString Extra = Index == 0 ? FString() : FString::Printf(
			TEXT(",\"ProjectDefinitionSources\":{\"%s\":{\"SourceSubDir\":\"Entries\",\"GeneratedContentPath\":\"/%s/Published\"}}"), *Type, *Owner);
		const FString Desc = Dir / (Owner + TEXT(".uplugin"));
		const FString Config = TEXT("{\"FileVersion\":3,\"CanContainContent\":true,\"ExplicitlyLoaded\":true,\"Modules\":[]") + Extra + TEXT("}");
		if (!FFileHelper::SaveStringToFile(Config, *Desc) || !Plugins.AddToPluginsList(Desc)) return false;
		Descriptors.Add(Desc);
		if (!Plugins.MountExplicitlyLoadedPlugin(Owner)) return false;
		Mounted.Add(Owner);
	}
	const FString Schema = Dirs[0] / TEXT("Data/Schemas/fixture.schema.json");
	Files.MakeDirectory(*FPaths::GetPath(Schema), true);
	auto WriteSchema = [&](int32 Version, const FString& Mapping = FString())
	{
		return FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"type\":\"object\",\"x-alis-generator\":{")
			TEXT("\"TypeName\":\"%s\",\"DefinitionClass\":\"/Script/ProjectCore.ProjectExperienceDefinition\",")
			TEXT("\"IdPropertyName\":\"ExperienceName\",\"SourceSubDir\":\"Entries\",\"GeneratedContentPath\":\"/%s/Published\",")
			TEXT("\"GeneratorVersion\":%d%s}}"), *Type, *Owners[0], Version, *Mapping), *Schema);
	};
	if (!WriteSchema(1)) return false;
	for (int32 Index = 0; Index < Owners.Num(); ++Index)
	{
		const FString File = Dirs[Index] / TEXT("Data/Entries/Design.json");
		FString Ref = Schema;
		FPaths::MakePathRelativeTo(Ref, *(FPaths::GetPath(File) / TEXT("")));
		const FString Data = FString::Printf(TEXT("{\"$schema\":\"%s\",\"ExperienceName\":\"%s\",\"Map\":\"/Engine/Maps/Entry.Entry\"}"),
			*Ref, *Owners[Index]);
		if (!FFileHelper::SaveStringToFile(Data, *File)) return false;
		Sources.Add(File);
	}
	const auto Results = Generator->GenerateAllForType(Type);
	if (!TestEqual(TEXT("One semantic type discovers both publishers"), Results.Num(), 2)) return false;
	for (int32 Index = 0; Index < Owners.Num(); ++Index)
	{
		auto Result = Generator->GenerateFromJson(Type, Sources[Index], false);
		if (!TestTrue(TEXT("Repeat publication skips"), Result.bSkipped)) return false;
		UObject* Asset = Generator->FindExistingAssetForType(Type, Owners[Index]);
		if (!TestNotNull(TEXT("Published asset"), Asset)) return false;
		Assets.Add(Asset);
		TestEqual(TEXT("Package belongs to author"), Asset->GetOutermost()->GetName(),
			TEXT("/") + Owners[Index] + TEXT("/Published/") + Owners[Index]);
		TestEqual(TEXT("Semantic result type"), Result.TypeName, Type);
	}
	auto& Regenerate = ProjectDefinitionCommands::RegenerateFromSource();
	if (!TestTrue(TEXT("Generator contributes the browser command"), Regenerate.IsBound())) return false;
	FString Message;
	TestFalse(TEXT("Unknown selection refuses"), Regenerate.Execute(nullptr, Message));
	TestTrue(TEXT("Command resolves the selected additional publisher"), Regenerate.Execute(Assets[1], Message));
	TestTrue(TEXT("Feedback names the selected asset"), Message.Contains(Owners[1]));
	auto Process = [&](const FString& Changed)
	{
		Editor->DirtyFiles.Add(Changed);
		Editor->ProcessDirtyFiles();
	};
	if (!FFileHelper::SaveStringToFile(TEXT(" "), *Sources[0], FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
		&IFileManager::Get(), FILEWRITE_Append)) return false;
	Process(Sources[0]);
	TestEqual(TEXT("One source pending"), Editor->GetOutOfDateCount(Type), 1);
	Editor->OnDismissClicked();
	Process(Schema);
	TestTrue(TEXT("Same set stays dismissed"), Editor->bDismissedUntilChange);
	if (!WriteSchema(2)) return false;
	Process(Schema);
	TestEqual(TEXT("Schema change includes the other publisher"), Editor->GetOutOfDateCount(Type), 2);
	TestFalse(TEXT("New pending work reopens confirmation"), Editor->bDismissedUntilChange);
	TestTrue(TEXT("Editor shows the confirmation"), Editor->ActiveNotification.IsValid());
	for (const auto& Result : Editor->ValidateType(Type))
		TestTrue(TEXT("Confirmation is still required"), Result.bNeedsRegeneration);

	for (const auto& Row : Editor->ValidateAll())
	{
		if (Row.TypeName != Type && Row.bNeedsRegeneration)
		{
			AddError(TEXT("Bulk fixture requires current unrelated definitions: ") + Row.JsonPath);
			return false;
		}
	}
	const FString Package = Dirs[1] / TEXT("Content/Published") / (Owners[1] + TEXT(".uasset"));
	TArray<uint8> Before, After;
	if (!FFileHelper::LoadFileToArray(Before, *Package)) return false;
	int32 Broadcasts = 0;
	auto& Events = FDefinitionEvents::OnDefinitionRegenerated();
	const auto Handle = Events.AddLambda([&](const FString& Name, UObject*) { if (Name == Type) ++Broadcasts; });
	ON_SCOPE_EXIT { Events.Remove(Handle); };
	FString Document;
	if (!FFileHelper::LoadFileToString(Document, *Sources[1])) return false;
	// The second source has never published this ID. The first owner's package survives source removal.
	FString FirstSource;
	const FString Transfer = Dirs[1] / TEXT("Data/Entries/Transfer.json");
	const FString Incoming = Document.Replace(*Owners[1], *Owners[0]);
	const FString OldFile = Dirs[0] / TEXT("Content/Published") / (Owners[0] + TEXT(".uasset"));
	const FString NewFile = Dirs[1] / TEXT("Content/Published") / (Owners[0] + TEXT(".uasset"));
	TArray<uint8> OldBytes;
	if (!FFileHelper::LoadFileToString(FirstSource, *Sources[0]) || !FFileHelper::LoadFileToArray(OldBytes, *OldFile)
		|| !Files.Delete(*Sources[0]) || !FFileHelper::SaveStringToFile(Incoming, *Transfer)) return false;
	const auto Conflict = Generator->GenerateFromJson(Type, Transfer, false);
	TestTrue(TEXT("Orphaned primary ID is reserved by its publisher"),
		!Conflict.bSuccess && Conflict.ErrorMessage.Contains(Assets[0]->GetPathName()));
	TestFalse(TEXT("Conflicting package never created"), Files.FileExists(*NewFile));
	TestTrue(TEXT("Reservation preserves old package"), FFileHelper::LoadFileToArray(After, *OldFile) && OldBytes == After);
	TestEqual(TEXT("Refusal never notifies subscribers"), Broadcasts, 0);
	if (Conflict.bSuccess)
	{
		if (UObject* Unexpected = FindObject<UObject>(nullptr, *(TEXT("/") + Owners[1] + TEXT("/Published/") + Owners[0] + TEXT(".") + Owners[0])))
			Assets.Add(Unexpected);
		return false;
	}
	if (!Files.Delete(*Transfer) || !FFileHelper::SaveStringToFile(FirstSource, *Sources[0])) return false;
	{
		FDefinitionSourceScope Batch(*Generator);
		if (!WriteSchema(3)) return false;
		AddExpectedError(TEXT("changed during generation:"), EAutomationExpectedErrorFlags::Contains, 1);
		auto Changed = Generator->GenerateFromJson(Type, Sources[1], true);
		TestTrue(TEXT("Changed schema refuses a previously validated batch"),
			!Changed.bSuccess && Changed.ErrorMessage.Contains(TEXT("changed during generation")));
	}
	if (!WriteSchema(2)) return false;
	{
		FDefinitionSourceScope Batch(*Generator);
		if (!FFileHelper::SaveStringToFile(Document + TEXT(" "), *Sources[1])) return false;
		const auto Changed = Generator->GenerateFromJson(Type, Sources[1], true);
		TestTrue(TEXT("Changed source refuses a previously validated batch"),
			!Changed.bSuccess && Changed.ErrorMessage.Contains(TEXT("changed during validation")));
	}
	if (!FFileHelper::SaveStringToFile(Document, *Sources[1])) return false;
	auto CheckRefusal = [&]()
	{
		const auto Single = Generator->GenerateFromJson(Type, Sources[1], true);
		TestTrue(TEXT("Per-file refusal has a reason"), !Single.bSuccess && !Single.ErrorMessage.IsEmpty());
		const auto Failed = [](const auto& Result) { return !Result.bSuccess; };
		TestTrue(TEXT("Per-type refuses"), Generator->GenerateAllForType(Type).ContainsByPredicate(Failed));
		TestTrue(TEXT("Bulk refuses"), Generator->GenerateAll().ContainsByPredicate(Failed));
		TestTrue(TEXT("Commandlet reports failure with cleanup requested"),
			NewObject<UGenerateDefinitionsCommandlet>()->GenerateType(Type, false, true) > 0);
		Editor->OnRegenerateChangedFilesClicked();
		TestEqual(TEXT("Watcher keeps work available to retry"), Editor->GetOutOfDateCount(Type), 2);
		TestEqual(TEXT("No accepted publication event"), Broadcasts, 0);
		TestFalse(TEXT("Accepted package stays clean"), Assets[1]->GetOutermost()->IsDirty());
		TestTrue(TEXT("Accepted package is byte-identical"), FFileHelper::LoadFileToArray(After, *Package) && Before == After);
	};
	if (!WriteSchema(3, TEXT(",\"FieldMappings\":[{\"JsonPath\":\"Map\",\"PropertyName\":\"ExperienceName\"}]"))) return false;
	AddExpectedError(TEXT("disagrees with discovered ID"), EAutomationExpectedErrorFlags::Contains, 0);
	CheckRefusal();
	if (!WriteSchema(2) || !FFileHelper::SaveStringToFile(TEXT("{"), *Sources[1])) return false;
	AddExpectedError(TEXT("FAILED:  - Definition discovery failed"), EAutomationExpectedErrorFlags::Contains, 0);
	CheckRefusal();
	if (!FFileHelper::SaveStringToFile(Document, *Sources[1])) return false;
	Editor->OnRegenerateChangedFilesClicked();
	TestEqual(TEXT("Corrected files can retry"), Editor->GetOutOfDateCount(Type), 0);
	TestEqual(TEXT("Both accepted writes broadcast"), Broadcasts, 2);
	if (!FFileHelper::LoadFileToArray(Before, *Package)) return false;
	for (const FString& InvalidId : {FString(TEXT("None")), FString(TEXT("Invalid Name"))})
	{
		const FString InvalidSource = Document.Replace(*Owners[1], *InvalidId);
		if (!FFileHelper::SaveStringToFile(InvalidSource, *Sources[1])) return false;
		auto Refusal = Generator->GenerateFromJson(Type, Sources[1], true);
		TestFalse(TEXT("Invalid ID refused"), Refusal.bSuccess);
		TestTrue(TEXT("Offending ID reported"), Refusal.ErrorMessage.Contains(InvalidId));
		TestTrue(TEXT("Refusal preserves the package"), FFileHelper::LoadFileToArray(After, *Package) && Before == After);
	}
	if (!FFileHelper::SaveStringToFile(Document, *Sources[1]) || !Files.Delete(*Sources[0])) return false;
	if (!TestEqual(TEXT("Explicit retirement removes the old publisher's package"), Generator->CleanupOrphanedAssets(Type), 1)) return false;
	Assets.RemoveAt(0);
	if (!FFileHelper::SaveStringToFile(Incoming, *Transfer)) return false;
	const auto Reused = Generator->GenerateFromJson(Type, Transfer, false);
	TestTrue(TEXT("Second publisher can use the retired ID"), Reused.bSuccess && Files.FileExists(*NewFile) && !Files.FileExists(*OldFile));
	if (Reused.bSuccess) Assets.Add(Generator->FindExistingAssetForType(Type, Owners[0]));
	return true;
}

#endif
