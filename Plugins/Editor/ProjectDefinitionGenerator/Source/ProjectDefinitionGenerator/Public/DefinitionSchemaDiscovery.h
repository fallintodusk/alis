// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "CoreMinimal.h"
#include "DefinitionTypeInfo.h"

/**
 * Schema discovery for definition types.
 * Scans plugin directories for x-alis-generator schema files.
 *
 * SOLID: Single responsibility - only schema parsing and discovery.
 * Extracted from UDefinitionGeneratorSubsystem for maintainability.
 */
class PROJECTDEFINITIONGENERATOR_API FDefinitionSchemaDiscovery
{
public:
	/**
	 * Result of parsing a schema file.
	 */
	struct FSchemaParseResult
	{
		FString TypeName;
		FDefinitionTypeInfo TypeInfo;
		bool bSuccess = false;
		FString ErrorMessage;
	};

	/**
	 * Parse a single schema file.
	 * @param SchemaPath Full path to *.schema.json file
	 * @return Parse result with TypeInfo if successful
	 */
	static FSchemaParseResult ParseSchema(const FString& SchemaPath, const TSharedPtr<class FJsonObject>& JsonObject);
};
