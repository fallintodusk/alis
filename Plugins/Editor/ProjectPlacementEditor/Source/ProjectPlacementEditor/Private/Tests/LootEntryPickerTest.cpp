#if WITH_DEV_AUTOMATION_TESTS

#include "IDetailTreeNode.h"
#include "IPropertyRowGenerator.h"
#include "LootContainer/LootContainerCapabilityComponent.h"
#include "Misc/AutomationTest.h"
#include "PropertyHandle.h"
#include "Types/LootEntryTypes.h"
#include "Layout/Children.h"
#include "Widgets/SWidget.h"

static bool ContainsComboBox(const TSharedRef<SWidget>& Widget)
{
	if (Widget->GetTypeAsString().StartsWith(TEXT("SComboBox"))) return true;
	FChildren* Children = Widget->GetChildren();
	for (int32 Index = 0; Index < Children->Num(); ++Index)
	{
		if (ContainsComboBox(Children->GetChildAt(Index))) return true;
	}
	return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLootEntryPickerTest, "Project.PlacementEditor.LootEntry.Picker",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FLootEntryPickerTest::RunTest(const FString& Parameters)
{
	auto* Container = NewObject<ULootContainerCapabilityComponent>();
	Container->InstanceLoot.AddDefaulted();
	auto& Editor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
	auto Generator = Editor.CreatePropertyRowGenerator(FPropertyRowGeneratorArgs());
	Generator->SetObjects({Container});

	TArray<TSharedRef<IDetailTreeNode>> Nodes = Generator->GetRootTreeNodes();
	while (!Nodes.IsEmpty())
	{
		const auto Node = Nodes.Pop();
		const auto Handle = Node->CreatePropertyHandle();
		const FStructProperty* Entry = Handle ? CastField<FStructProperty>(Handle->GetProperty()) : nullptr;
		TArray<TSharedRef<IDetailTreeNode>> Children;
		Node->GetChildren(Children);
		if (!Entry || Entry->Struct != FLootEntryView::StaticStruct())
		{
			Nodes.Append(Children);
			continue;
		}

		bool bObjectPicker = false;
		bool bQuantityEdited = false;
		for (const auto& Child : Children)
		{
			const auto Field = Child->CreatePropertyHandle();
			if (!Field)
			{
				const auto Widget = Child->CreateNodeWidgets().ValueWidget;
				bObjectPicker |= Widget && ContainsComboBox(Widget.ToSharedRef());
			}
			else if (Field->GetProperty() == FLootEntryView::StaticStruct()->FindPropertyByName(
				GET_MEMBER_NAME_CHECKED(FLootEntryView, Quantity)))
			{
				bQuantityEdited = Field->SetValue(3) == FPropertyAccess::Success;
			}
		}
		TestTrue(TEXT("Object selection uses the custom combo box"), bObjectPicker);
		TestTrue(TEXT("Quantity edits reach the loot entry"), bQuantityEdited && Container->InstanceLoot[0].Quantity == 3);
		return true;
	}
	AddError(TEXT("The details view did not generate the loot entry"));
	return false;
}

#endif
