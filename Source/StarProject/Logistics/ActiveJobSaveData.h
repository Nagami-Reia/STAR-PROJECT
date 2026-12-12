#pragma once

#include "CoreMinimal.h"
#include "ActiveJobSaveData.generated.h"

USTRUCT()
struct FActiveJobPlanActionSave
{
    GENERATED_BODY()

    UPROPERTY() FString ContractId;
    UPROPERTY() FString Kind;
    UPROPERTY() int32 Quantity = 0;
};

USTRUCT()
struct FActiveJobPlanSave
{
    GENERATED_BODY()

    // The ordered actions describe intent. The contract still owns custody.
    UPROPERTY() FString VehicleId;
    UPROPERTY() FString Id;
    UPROPERTY() int32 Revision = 0;
    UPROPERTY() double CreatedAt = 0.;
    UPROPERTY() TArray<FActiveJobPlanActionSave> Actions;
};

USTRUCT()
struct FActiveJobEventSave
{
    GENERATED_BODY()

    UPROPERTY() int64 Sequence = 0;
    UPROPERTY() FString ContractId;
    UPROPERTY() FString Kind;
    UPROPERTY() FString Reason;
    UPROPERTY() double WorldTime = 0.;
    UPROPERTY() TArray<FString> CargoIds;
};

USTRUCT()
struct FActiveJobMetadataSave
{
    GENERATED_BODY()

    UPROPERTY() FActiveJobPlanSave Plan;
    UPROPERTY() int64 NextEventSequence = 1;
    UPROPERTY() TArray<FActiveJobEventSave> Events;
    UPROPERTY() TMap<FString, int32> Priorities;
    UPROPERTY() TSet<FString> Archived;
};
