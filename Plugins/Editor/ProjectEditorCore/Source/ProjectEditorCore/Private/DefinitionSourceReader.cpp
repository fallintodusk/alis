#include "DefinitionSourceReader.h"

#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

bool FDefinitionSourceReader::SelectPython(TConstArrayView<FString> Bootstraps, FString& Python, FString& Error)
{
	Python.Reset();
	Error.Reset();
	const FString Selector = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("scripts/config/schema_python.py"));
	const FString Args = FString::Printf(TEXT("-E -B \"%s\""), *Selector);
	TArray<FString> Failures;
	for (const FString& Bootstrap : Bootstraps)
	{
		int32 ExitCode = -1;
		FString Output, Detail;
		if (FPaths::IsRelative(Bootstrap) || FPaths::FileExists(Bootstrap))
		{
			if (FPlatformProcess::ExecProcess(*Bootstrap, *Args, &ExitCode, &Output, &Detail) && ExitCode == 0)
			{
				Output.TrimStartAndEndInline();
				if (!FPaths::IsRelative(Output) && FPaths::FileExists(Output))
				{
					Python = MoveTemp(Output);
					return true;
				}
			}
		}
		Failures.Add(FString::Printf(TEXT("%s (exit %d) %s"), *Bootstrap, ExitCode, *Detail.TrimStartAndEnd()));
	}
	Error = TEXT("Cannot launch a compatible Python for definition discovery: ") + FString::Join(Failures, TEXT("\n"));
	return false;
}

bool FDefinitionSourceReader::Read(const FString& Options, TSharedPtr<FJsonObject>& Batch, FString& Error)
{
	check(IsInGameThread());
	Batch.Reset();
	Error.Reset();
	static FString SchemaPython;
	FString Output, Errors;
	int32 ExitCode = -1;
	if (!FPaths::FileExists(SchemaPython))
	{
		TArray<FString> Bootstraps;
#if PLATFORM_WINDOWS
		Bootstraps.Add(FPaths::ConvertRelativePathToFull(FPaths::EngineDir() / TEXT("Binaries/ThirdParty/Python3/Win64/python.exe")));
#endif
		Bootstraps.Add(TEXT("python3"));
		Bootstraps.Add(TEXT("python"));
#if PLATFORM_WINDOWS
		Bootstraps.Add(TEXT("py"));
#endif
		if (!SelectPython(Bootstraps, SchemaPython, Error)) return false;
	}
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
	const FString Script = Root / TEXT("scripts/ue/check/data/_lib/definition_sources.py");
	const FString Args = FString::Printf(TEXT("-E -B \"%s\" --repo \"%s\" %s"), *Script, *Root, *Options);
	const bool bStarted = FPlatformProcess::ExecProcess(*SchemaPython, *Args, &ExitCode, &Output, &Errors);
	const bool bReadBatch = FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Output), Batch) && Batch.IsValid();
	if (!bStarted || ExitCode != 0)
	{
		if (!bReadBatch) SchemaPython.Reset();
		Error = FString::Printf(TEXT("Definition discovery failed (%d): %s"), ExitCode, *Errors.TrimStartAndEnd());
		return false;
	}
	if (!bReadBatch) Error = TEXT("Invalid definition discovery response");
	return bReadBatch;
}
