// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "DefinitionSchemaDiscovery.h"
#include "DefinitionJsonParser.h"

#include "Dom/JsonObject.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogDefinitionSchemaDiscovery, Log, All);

FDefinitionSchemaDiscovery::FSchemaParseResult FDefinitionSchemaDiscovery::ParseSchema(const FString& SchemaPath, const TSharedPtr<FJsonObject>& JsonObject)
{
	FSchemaParseResult Result;

	// Check for x-alis-generator extension block
	const TSharedPtr<FJsonObject>* GeneratorBlock;
	if (!JsonObject->TryGetObjectField(TEXT("x-alis-generator"), GeneratorBlock))
	{
		// No generator block - this schema doesn't define a generated type (not an error)
		return Result;
	}

	// Check for disabled flag (skip generation entirely)
	if ((*GeneratorBlock)->HasField(TEXT("Disabled")) && (*GeneratorBlock)->GetBoolField(TEXT("Disabled")))
	{
		UE_LOG(LogDefinitionSchemaDiscovery, Log, TEXT("Skipping disabled schema: %s"), *SchemaPath);
		return Result;
	}

	// Required fields from x-alis-generator block
	FString TypeName = (*GeneratorBlock)->GetStringField(TEXT("TypeName"));
	FString DefinitionClassPath = (*GeneratorBlock)->GetStringField(TEXT("DefinitionClass"));
	FString GeneratedContentPath = (*GeneratorBlock)->GetStringField(TEXT("GeneratedContentPath"));

	if (TypeName.IsEmpty() || DefinitionClassPath.IsEmpty() || GeneratedContentPath.IsEmpty())
	{
		Result.ErrorMessage = FString::Printf(TEXT("Schema x-alis-generator missing required fields: %s"), *SchemaPath);
		UE_LOG(LogDefinitionSchemaDiscovery, Warning, TEXT("%s"), *Result.ErrorMessage);
		return Result;
	}

	// Infer PluginName from schema path if not specified
	// Path format: .../Plugins/<Category>/<PluginName>/Data/Schemas/<type>.schema.json
	FString PluginName;
	if ((*GeneratorBlock)->HasField(TEXT("PluginName")))
	{
		PluginName = (*GeneratorBlock)->GetStringField(TEXT("PluginName"));
	}
	else
	{
		// Extract from path
		FString NormalizedPath = SchemaPath.Replace(TEXT("\\"), TEXT("/"));
		TArray<FString> PathParts;
		NormalizedPath.ParseIntoArray(PathParts, TEXT("/"));

		// Find "Data" in path and take the previous component
		for (int32 i = PathParts.Num() - 1; i >= 1; --i)
		{
			if (PathParts[i].Equals(TEXT("Data"), ESearchCase::IgnoreCase))
			{
				PluginName = PathParts[i - 1];
				break;
			}
		}
	}

	if (PluginName.IsEmpty())
	{
		Result.ErrorMessage = FString::Printf(TEXT("Could not determine PluginName for schema: %s"), *SchemaPath);
		UE_LOG(LogDefinitionSchemaDiscovery, Warning, TEXT("%s"), *Result.ErrorMessage);
		return Result;
	}

	// Load the definition class
	UClass* DefinitionClass = LoadClass<UObject>(nullptr, *DefinitionClassPath);
	if (!DefinitionClass)
	{
		Result.ErrorMessage = FString::Printf(TEXT("Failed to load definition class '%s' from schema: %s"), *DefinitionClassPath, *SchemaPath);
		UE_LOG(LogDefinitionSchemaDiscovery, Warning, TEXT("%s"), *Result.ErrorMessage);
		return Result;
	}

	// Build FDefinitionTypeInfo
	FDefinitionTypeInfo TypeInfo;
	TypeInfo.DefinitionClass = DefinitionClass;
	TypeInfo.PluginName = PluginName;
	TypeInfo.GeneratedContentPath = GeneratedContentPath;

	bool bEnforceRequiredFields = false;
	if ((*GeneratorBlock)->TryGetBoolField(TEXT("EnforceRequiredFields"), bEnforceRequiredFields) && bEnforceRequiredFields)
	{
		if (!JsonObject->TryGetStringArrayField(TEXT("required"), TypeInfo.RequiredJsonFields) ||
			TypeInfo.RequiredJsonFields.IsEmpty())
		{
			Result.ErrorMessage = FString::Printf(TEXT("Generator requires a top-level required field list: %s"), *SchemaPath);
			UE_LOG(LogDefinitionSchemaDiscovery, Warning, TEXT("%s"), *Result.ErrorMessage);
			return Result;
		}
	}

	// Optional fields with defaults
	TypeInfo.SourceSubDir = (*GeneratorBlock)->HasField(TEXT("SourceSubDir")) ? (*GeneratorBlock)->GetStringField(TEXT("SourceSubDir")) : TEXT("");
	TypeInfo.SchemaPath = FPaths::ConvertRelativePathToFull(SchemaPath);
	TypeInfo.IdPropertyName = (*GeneratorBlock)->HasField(TEXT("IdPropertyName")) ? (*GeneratorBlock)->GetStringField(TEXT("IdPropertyName")) : TEXT("Id");
	TypeInfo.GeneratorVersion = (*GeneratorBlock)->HasField(TEXT("GeneratorVersion")) ? (*GeneratorBlock)->GetIntegerField(TEXT("GeneratorVersion")) : 1;
	TypeInfo.bFlattenGeneratedPath = (*GeneratorBlock)->HasField(TEXT("FlattenGeneratedPath")) ? (*GeneratorBlock)->GetBoolField(TEXT("FlattenGeneratedPath")) : false;

	// Optional metadata property names (with defaults)
	TypeInfo.HashPropertyName = (*GeneratorBlock)->HasField(TEXT("HashPropertyName")) ? (*GeneratorBlock)->GetStringField(TEXT("HashPropertyName")) : TEXT("SourceJsonHash");
	TypeInfo.VersionPropertyName = (*GeneratorBlock)->HasField(TEXT("VersionPropertyName")) ? (*GeneratorBlock)->GetStringField(TEXT("VersionPropertyName")) : TEXT("GeneratorVersion");
	TypeInfo.GeneratedFlagPropertyName = (*GeneratorBlock)->HasField(TEXT("GeneratedFlagPropertyName")) ? (*GeneratorBlock)->GetStringField(TEXT("GeneratedFlagPropertyName")) : TEXT("bGenerated");
	TypeInfo.SourcePathPropertyName = (*GeneratorBlock)->HasField(TEXT("SourcePathPropertyName")) ? (*GeneratorBlock)->GetStringField(TEXT("SourcePathPropertyName")) : TEXT("SourceJsonPath");

	// Parse field mappings
	const TArray<TSharedPtr<FJsonValue>>* FieldMappingsArray;
	if ((*GeneratorBlock)->TryGetArrayField(TEXT("FieldMappings"), FieldMappingsArray))
	{
		for (const TSharedPtr<FJsonValue>& MappingValue : *FieldMappingsArray)
		{
			const TSharedPtr<FJsonObject>* MappingObj;
			if (MappingValue->TryGetObject(MappingObj))
			{
				FDefinitionFieldMapping Mapping;
				Mapping.JsonPath = (*MappingObj)->GetStringField(TEXT("JsonPath"));
				Mapping.PropertyName = (*MappingObj)->GetStringField(TEXT("PropertyName"));

				FString TypeString = (*MappingObj)->HasField(TEXT("FieldType")) ? (*MappingObj)->GetStringField(TEXT("FieldType")) : TEXT("Auto");
				Mapping.FieldType = FDefinitionJsonParser::StringToFieldType(TypeString);

				Mapping.bRequired = (*MappingObj)->HasField(TEXT("bRequired")) && (*MappingObj)->GetBoolField(TEXT("bRequired"));

				TypeInfo.FieldMappings.Add(Mapping);
			}
		}
	}

	Result.TypeName = TypeName;
	Result.TypeInfo = TypeInfo;
	Result.bSuccess = true;
	return Result;
}
