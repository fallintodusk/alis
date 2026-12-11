#pragma once

#include "CoreMinimal.h"
#include "StructUtils/InstancedStruct.h"
#include "ProjectWorldMessage.generated.h"

USTRUCT()
struct PROJECTMESSAGING_API FProjectWorldMessage
{
    GENERATED_BODY()

    UPROPERTY()
    FName Topic;

    UPROPERTY()
    FName Subject;

    UPROPERTY()
    int64 Revision = 0;

    UPROPERTY()
    FInstancedStruct Payload;
};

enum class EProjectMessagePublishResult : uint8
{
    Queued,
    NoSubscribers,
    Unavailable,
    Backpressured,
    InvalidMessage
};
