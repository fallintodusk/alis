#pragma once

#include "DefinitionTypeInfo.h"
#include "JsonObjectConverter.h"
class FJsonObject;

bool ApplyDefinitionFieldMappings(const FDefinitionTypeInfo& Type, const TSharedPtr<FJsonObject>& Source,
	UObject* Asset, const FJsonObjectConverter::CustomImportCallback& Import, FString& Error);
