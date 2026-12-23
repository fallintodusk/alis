// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "UObject/Interface.h"
#include "IMovementGaitSource.generated.h"

enum class EProjectMovementGait : uint8 { Walk, Run, Sprint };

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UMovementGaitSource : public UInterface
{
	GENERATED_BODY()
};

// The movement owner resolves input and status effects. Animation owns the graph mapping.
class PROJECTCORE_API IMovementGaitSource
{
	GENERATED_BODY()

public:
	virtual EProjectMovementGait GetMovementGait() const = 0;
};
