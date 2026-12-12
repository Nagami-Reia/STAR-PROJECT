#pragma once

#include "CoreMinimal.h"
#include "AcceptanceSaveData.generated.h"

USTRUCT()
struct FFreightAcceptanceRecord
{
    GENERATED_BODY()

    // The existing contract instance owns the accepted terms and cargo custody.
    UPROPERTY() FString Key;
    UPROPERTY() FString ContractId;
    UPROPERTY() FString CarrierId;
    UPROPERTY() FString VehicleId;
    UPROPERTY() FString RequestId;
    UPROPERTY() FString AssignmentId;
    UPROPERTY() FString InsurancePlan;
    UPROPERTY() int32 ContractVersion = 0;
    UPROPERTY() int32 QuoteVersion = 0;
    UPROPERTY() double AcceptedAt = 0.;
};
