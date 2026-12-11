#include "DefinitionFieldMappings.h"
#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"

bool ApplyDefinitionFieldMappings(const FDefinitionTypeInfo& Type, const TSharedPtr<FJsonObject>& Source,
	UObject* Asset, const FJsonObjectConverter::CustomImportCallback& Import, FString& Error)
{
	for (const auto& Mapping : Type.FieldMappings)
	{
		TArray<FString> Keys;
		Mapping.JsonPath.ParseIntoArray(Keys, TEXT("."));
		const FJsonObject* Object = Source.Get();
		TSharedPtr<FJsonValue> Value;
		for (const FString& Key : Keys)
		{
			Value = Object ? Object->TryGetField(Key) : nullptr;
			const TSharedPtr<FJsonObject>* Child;
			Object = Value && Value->TryGetObject(Child) ? Child->Get() : nullptr;
		}
		if (!Value)
		{
			if (!Mapping.bRequired) continue;
			Error = TEXT("Missing mapped JSON field: ") + Mapping.JsonPath;
			return false;
		}

		Mapping.PropertyName.ParseIntoArray(Keys, TEXT("."));
		UStruct* Struct = Asset->GetClass();
		void* Address = Asset;
		FProperty* Property = nullptr;
		for (const FString& Key : Keys)
		{
			Property = Struct ? Struct->FindPropertyByName(FName(*Key)) : nullptr;
			if (!Property) break;
			Address = Property->ContainerPtrToValuePtr<void>(Address);
			const FStructProperty* Nested = CastField<FStructProperty>(Property);
			Struct = Nested ? Nested->Struct : nullptr;
		}
		if (!Property || !FJsonObjectConverter::JsonValueToUProperty(Value, Property, Address, 0, 0, false, nullptr, &Import))
		{
			Error = TEXT("Invalid mapped property: ") + Mapping.PropertyName;
			return false;
		}
	}
	return true;
}
