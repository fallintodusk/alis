// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "ProjectWorldCanonicalCellDocuments.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tasks/Task.h"
#include "Utilities/ProjectSha256.h"

namespace ProjectWorldCanonical
{
	void Reject(
		FProjectWorldCanonicalValidation& Validation,
		const TCHAR* Code,
		const FString& Message,
		const FString& Detail)
	{
		if (!Validation.ErrorCode.IsEmpty())
		{
			return;
		}

		Validation.ErrorCode = Code;
		Validation.Message = Message;
		Validation.Detail = Detail;
	}

	static bool Decode(const FString& Path, const FString& Text, TSharedPtr<FJsonObject>& OutObject,
		FProjectWorldCanonicalValidation& Validation)
	{
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, OutObject) || !OutObject.IsValid())
		{
			Reject(Validation, TEXT("invalid-json"), TEXT("Canonical JSON is malformed."), Path);
			return false;
		}

		return true;
	}

	bool LoadJsonObject(const FString& Path, TSharedPtr<FJsonObject>& Object,
		FProjectWorldCanonicalValidation& Validation)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			Reject(Validation, TEXT("input-read"), TEXT("Cannot read canonical JSON."), Path);
			return false;
		}
		return Decode(Path, Text, Object, Validation);
	}

	// Workers own their result. Only the caller publishes errors and consumes cells in receipt order.
	template <typename DataType>
	static bool ReadInOrder(const TArray<TSharedPtr<FJsonValue>>& Entries, const TCHAR* TraceName,
		TFunctionRef<bool(const TSharedPtr<FJsonValue>&, DataType&, int64&, FProjectWorldCanonicalValidation&)> Prepare,
		TFunctionRef<void(DataType&, FProjectWorldCanonicalValidation&)> Read,
		TFunctionRef<bool(DataType&)> Consume, FProjectWorldCanonicalValidation& Validation)
	{
		constexpr int32 MaxPending = 8;
		struct FItem
		{
			DataType Data;
			FProjectWorldCanonicalValidation Error;
			int64 Size = 0;
		};
		TArray<UE::Tasks::TTask<FItem>, TInlineAllocator<MaxPending>> Pending;
		int64 Remaining = 32 * 1024 * 1024;
		bool bAccepted = true;
		auto FinishFirst = [&]()
		{
			// A retracted task can outlive its handle. Release its documents here before admitting more.
			FItem Item = MoveTemp(Pending[0].GetResult());
			if (bAccepted)
			{
				if (!Item.Error.ErrorCode.IsEmpty())
				{
					Validation = MoveTemp(Item.Error);
					bAccepted = false;
				}
				else
				{
					bAccepted = Consume(Item.Data);
				}
			}
			const int64 Size = Item.Size;
			Pending.RemoveAt(0, 1, EAllowShrinking::No);
			Remaining += Size;
		};

		for (const TSharedPtr<FJsonValue>& Value : Entries)
		{
			FItem Item;
			const bool bReady = Prepare(Value, Item.Data, Item.Size, Item.Error);
			// A preparation error must wait for earlier entries. An oversized file runs alone.
			while (!Pending.IsEmpty() && (!bReady || Pending.Num() == MaxPending || Item.Size > Remaining))
			{
				FinishFirst();
			}
			if (!bAccepted)
			{
				break;
			}
			if (!bReady)
			{
				Validation = MoveTemp(Item.Error);
				return false;
			}
			Remaining -= Item.Size;
			Pending.Add(UE::Tasks::Launch(TraceName, [&Read, TraceName, Item = MoveTemp(Item)]() mutable
			{
				TRACE_CPUPROFILER_EVENT_SCOPE_TEXT(TraceName);
				Read(Item.Data, Item.Error);
				return MoveTemp(Item);
			}));
		}
		// Workers borrow the read callback. Join even after a failed read or consumption.
		while (!Pending.IsEmpty())
		{
			FinishFirst();
		}
		return bAccepted;
	}

	bool VerifyOutputs(const FString& Root, const TArray<TSharedPtr<FJsonValue>>& Outputs, bool bRefinement,
		TMap<FString, FOutputDescriptor>& Descriptors, FProjectWorldCanonicalValidation& Validation)
	{
		auto Prepare = [&](const TSharedPtr<FJsonValue>& Value, FOutputDescriptor& Descriptor, int64& Size,
			FProjectWorldCanonicalValidation& Error)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			double Bytes = 0;
			if (!Value->TryGetObject(Object) || Object == nullptr ||
				!RequireString(*Object, TEXT("kind"), Descriptor.Kind, Error) ||
				!RequireString(*Object, TEXT("path"), Descriptor.Path, Error) ||
				!RequireString(*Object, TEXT("sha256"), Descriptor.Sha256, Error) ||
				!(*Object)->HasTypedField<EJson::Number>(TEXT("byte_size")) ||
				!(*Object)->TryGetNumberField(TEXT("byte_size"), Bytes) || !FMath::IsFinite(Bytes) ||
				Bytes <= 0 || Bytes >= static_cast<double>(MAX_int64) || Bytes != FMath::FloorToDouble(Bytes) ||
				(Descriptor.Kind != TEXT("compiler_document") && !(bRefinement && Descriptor.Kind == TEXT("source_evidence"))) ||
				Descriptors.Contains(Descriptor.Path))
			{
				Reject(Error, TEXT("output-descriptor"), TEXT("Compiler output descriptor is invalid."));
				return false;
			}
			Size = static_cast<int64>(Bytes);
			Descriptor.ByteSize = Size;
			Descriptors.Add(Descriptor.Path, Descriptor);
			return true;
		};
		auto Verify = [&Root](const FOutputDescriptor& Descriptor, FProjectWorldCanonicalValidation& Error)
		{
			const FString& Path = Descriptor.Path;
			FString FullPath;
			FString ActualHash;
			if (!FProjectWorldCanonicalLoader::ResolveOwnedOutputPath(Root, Path, FullPath) ||
				IFileManager::Get().FileSize(*FullPath) != Descriptor.ByteSize ||
				!FProjectWorldCanonicalLoader::ComputeFileSha256(FullPath, ActualHash) ||
				!ActualHash.Equals(Descriptor.Sha256, ESearchCase::IgnoreCase))
			{
				Reject(Error, TEXT("output-integrity"), TEXT("Compiler output does not match its receipt."), Path);
			}
		};
		return ReadInOrder<FOutputDescriptor>(Outputs, TEXT("ProjectWorld_VerifyOutputs"), Prepare, Verify,
			[](const FOutputDescriptor&) { return true; }, Validation);
	}

	static bool ReadText(const FString& Path, const FOutputDescriptor& Descriptor, FString& Text,
		FProjectWorldCanonicalValidation& Error)
	{
		TArray<uint8> Bytes;
		FString Hash;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			Reject(Error, TEXT("input-read"), TEXT("Cannot read canonical JSON."), Path);
			return false;
		}
		if (Bytes.Num() != Descriptor.ByteSize || !FProjectSha256::HashBuffer(Bytes, Hash) ||
			!Hash.Equals(Descriptor.Sha256, ESearchCase::IgnoreCase))
		{
			Reject(Error, TEXT("output-integrity"), TEXT("Compiler output does not match its receipt."), Descriptor.Path);
			return false;
		}
		FFileHelper::BufferToString(Text, Bytes.GetData(), Bytes.Num());
		return true;
	}

	bool ReadCells(const TArray<TSharedPtr<FJsonValue>>& Cells,
		TFunctionRef<bool(const TSharedPtr<FJsonValue>&, FCellDocuments&, FProjectWorldCanonicalValidation&)> Prepare,
		TFunctionRef<bool(FCellDocuments&)> Consume, FProjectWorldCanonicalValidation& Validation)
	{
		auto PrepareCell = [&](const TSharedPtr<FJsonValue>& Value, FCellDocuments& Data, int64& Size,
			FProjectWorldCanonicalValidation& Error)
		{
			if (!Prepare(Value, Data, Error))
			{
				return false;
			}
			Size = Data.Terrain->ByteSize + Data.Features->ByteSize;
			return true;
		};
		auto Read = [](FCellDocuments& Data, FProjectWorldCanonicalValidation& Error)
		{
			FString TerrainText;
			FString FeatureText;
			if (ReadText(Data.TerrainPath, *Data.Terrain, TerrainText, Error) &&
				ReadText(Data.FeaturePath, *Data.Features, FeatureText, Error) &&
				Decode(Data.TerrainPath, TerrainText, Data.TerrainObject, Error))
			{
				Decode(Data.FeaturePath, FeatureText, Data.FeatureObject, Error);
			}
		};
		return ReadInOrder<FCellDocuments>(Cells, TEXT("ProjectWorld_DecodeCells"), PrepareCell, Read, Consume, Validation);
	}
}
