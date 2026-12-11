// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#if WITH_DEV_AUTOMATION_TESTS
#include "Data/ObjectDefinition.h"
#include "DefinitionJsonParser.h"
#include "Dom/JsonObject.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemTextImportTest,
	"Project.Definitions.Import.ItemTextIdentity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FItemTextImportTest::RunTest(const FString& Parameters)
{
	auto Item = MakeShared<FJsonObject>();
	Item->SetStringField(TEXT("displayName"), TEXT("Cap"));
	Item->SetStringField(TEXT("description"), TEXT("Work cap"));
	auto Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("id"), TEXT("TestCap"));
	Root->SetObjectField(TEXT("item"), Item);
	FDefinitionTypeInfo Type;
	Type.DefinitionClass = UObjectDefinition::StaticClass();
	FString Error;
	UObjectDefinition* Asset = NewObject<UObjectDefinition>();
	UObjectDefinition* Rebuilt = NewObject<UObjectDefinition>();
	if (!TestTrue(TEXT("First clean import"), FDefinitionJsonParser::ParseJsonToAsset(Type, Root, Asset, Error))
		|| !TestTrue(TEXT("Second clean import"), FDefinitionJsonParser::ParseJsonToAsset(Type, Root, Rebuilt, Error))
		|| !TestNotNull(TEXT("First item section"), Asset->GetItemSection())
		|| !TestNotNull(TEXT("Second item section"), Rebuilt->GetItemSection()))
	{
		return false;
	}

	const FTextId NameId = FTextInspector::GetTextId(Asset->GetItemSection()->DisplayName);
	const FTextId DescriptionId = FTextInspector::GetTextId(Asset->GetItemSection()->Description);
	TestFalse(TEXT("Plain name is localizable"), NameId.IsEmpty());
	TestFalse(TEXT("Plain description is localizable"), DescriptionId.IsEmpty());
	TestTrue(TEXT("Name uses the same key on a clean rebuild"), NameId == FTextInspector::GetTextId(Rebuilt->GetItemSection()->DisplayName));
	TestTrue(TEXT("Description uses the same key on a clean rebuild"), DescriptionId == FTextInspector::GetTextId(Rebuilt->GetItemSection()->Description));
	TestTrue(TEXT("Item fields have separate identities"), NameId != DescriptionId);

	Root->SetStringField(TEXT("id"), TEXT("AnotherCap"));
	TestTrue(TEXT("Import a different item with identical wording"), FDefinitionJsonParser::ParseJsonToAsset(Type, Root, Rebuilt, Error));
	TestTrue(TEXT("Another item uses a different key"), NameId != FTextInspector::GetTextId(Rebuilt->GetItemSection()->DisplayName));
	Root->SetStringField(TEXT("id"), TEXT("TestCap"));
	Item->SetStringField(TEXT("displayName"), TEXT("CAP"));
	Item->RemoveField(TEXT("description"));
	if (!TestTrue(TEXT("Import edited text"), FDefinitionJsonParser::ParseJsonToAsset(Type, Root, Asset, Error))
		|| !TestNotNull(TEXT("Reimported item section"), Asset->GetItemSection()))
	{
		return false;
	}
	TestTrue(TEXT("Case-only edit is applied"), Asset->GetItemSection()->DisplayName.ToString().Equals(TEXT("CAP"), ESearchCase::CaseSensitive));
	TestTrue(TEXT("Editing wording retains the same key"), NameId == FTextInspector::GetTextId(Asset->GetItemSection()->DisplayName));
	TestTrue(TEXT("Omitted description is cleared"), Asset->GetItemSection()->Description.IsEmpty());

	Item->SetStringField(TEXT("displayName"), TEXT("NSLOCTEXT(\"ItemTextTest\", \"AuthoredName\", \"Cap\")"));
	Item->SetStringField(TEXT("description"), TEXT(""));
	TestTrue(TEXT("Import explicit localized text"), FDefinitionJsonParser::ParseJsonToAsset(Type, Root, Asset, Error));
	TestTrue(TEXT("Explicit identity is retained"),
		FTextInspector::GetTextId(Asset->GetItemSection()->DisplayName) == FTextId(TEXT("ItemTextTest"), TEXT("AuthoredName")));
	TestTrue(TEXT("Empty description remains empty"), Asset->GetItemSection()->Description.IsEmpty());
	return true;
}
#endif
