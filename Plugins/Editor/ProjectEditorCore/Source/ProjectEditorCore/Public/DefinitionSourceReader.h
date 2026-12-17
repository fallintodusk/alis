#pragma once

#include "CoreMinimal.h"

class FJsonObject;

// Editor adapter to the project-relative schema reader used by offline validation.
class PROJECTEDITORCORE_API FDefinitionSourceReader
{
public:
	static bool Read(const FString& Options, TSharedPtr<FJsonObject>& Batch, FString& Error);

private:
	friend class FDefinitionPythonBootstrapTest;
	static TArray<FString> PythonBootstraps();
	static bool SelectPython(TConstArrayView<FString> Bootstraps, FString& Python, FString& Error);
};
