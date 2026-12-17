// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "ProjectWorldCanonicalBundle.h"
#include "Dom/JsonObject.h"

namespace ProjectWorldCanonical
{
	struct FOutputDescriptor
	{
		FString Kind;
		FString Path;
		FString Sha256;
		int64 ByteSize = 0;
	};

	bool RequireString(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, FString& OutValue,
		FProjectWorldCanonicalValidation& Validation);

	bool VerifyOutputs(const FString& Root, const TArray<TSharedPtr<FJsonValue>>& Outputs, bool bRefinement,
		TMap<FString, FOutputDescriptor>& Descriptors, FProjectWorldCanonicalValidation& Validation);

	void Reject(FProjectWorldCanonicalValidation& Validation, const TCHAR* Code,
		const FString& Message, const FString& Detail = FString());

	bool LoadJsonObject(const FString& Path, TSharedPtr<FJsonObject>& Object,
		FProjectWorldCanonicalValidation& Validation);

	struct FCellDocuments
	{
		FProjectWorldCanonicalCell Cell;
		TSharedPtr<FJsonObject> Coverage;
		TSharedPtr<FJsonObject> Manifest;
		const FOutputDescriptor* Terrain = nullptr;
		const FOutputDescriptor* Features = nullptr;
		FString TerrainPath;
		FString FeaturePath;
		TSharedPtr<FJsonObject> TerrainObject;
		TSharedPtr<FJsonObject> FeatureObject;
	};

	bool ReadCells(const TArray<TSharedPtr<FJsonValue>>& Cells,
		TFunctionRef<bool(const TSharedPtr<FJsonValue>&, FCellDocuments&, FProjectWorldCanonicalValidation&)> Prepare,
		TFunctionRef<bool(FCellDocuments&)> Consume, FProjectWorldCanonicalValidation& Validation);
}
