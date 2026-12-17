// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "Async/ParallelFor.h"
#include "ProjectWorldCanonicalBundle.h"

namespace ProjectWorldCellBatch
{
	template <typename T>
	struct TResult
	{
		T Value{};
		FString Error;
		bool bSucceeded = false;
	};

	// Compute reads immutable inputs only. Join before the caller checks actors,
	// reports the first failure or mutates any world state in canonical order.
	template <typename T, typename ComputeType, typename ConsumeType>
	bool ForEach(TConstArrayView<FProjectWorldCanonicalCell> Cells, const ComputeType& Compute, const ConsumeType& Consume)
	{
		constexpr int32 BatchSize = 8;
		while (!Cells.IsEmpty())
		{
			const auto Batch = Cells.Left(BatchSize);
			TArray<TResult<T>> Results;
			Results.SetNum(Batch.Num());
			ParallelFor(TEXT("ProjectWorld_ComputeCells"), Batch.Num(), 1, [&](int32 Index)
			{
				TResult<T>& Result = Results[Index];
				Result.bSucceeded = Compute(Batch[Index], Result.Value, Result.Error);
			});
			for (int32 Index = 0; Index < Batch.Num(); ++Index)
			{
				if (!Consume(Batch[Index], Results[Index]))
				{
					return false;
				}
			}
			Cells = Cells.RightChop(Batch.Num());
		}
		return true;
	}

	template <typename ComputeType>
	bool Hash(TConstArrayView<FProjectWorldCanonicalCell> Cells, const ComputeType& Compute,
		TMap<FString, FString>& OutHashes, FString& OutError)
	{
		return ForEach<FString>(Cells, Compute, [&](const FProjectWorldCanonicalCell& Cell, TResult<FString>& Result)
		{
			if (!Result.bSucceeded)
			{
				OutError = MoveTemp(Result.Error);
				return false;
			}
			OutHashes.Add(Cell.CellId, MoveTemp(Result.Value));
			return true;
		});
	}
}
