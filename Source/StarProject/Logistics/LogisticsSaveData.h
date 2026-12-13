#pragma once

#include "CoreMinimal.h"
#include "LogisticsSaveData.generated.h"

UENUM()
enum class EDeliveryStage : uint8
{
    Available, Accepted, InTransit, Settled
};

USTRUCT()
struct FDeliveryTerms
{
    GENERATED_BODY()

    UPROPERTY() FString Id;
    UPROPERTY() FString Title;
    UPROPERTY() int32 ContractSchemaVersion = 0;
    UPROPERTY() int32 ContractVersion = 0;
    UPROPERTY() int64 PublishedSerial = 0;
    UPROPERTY() FString PlanningId;
    UPROPERTY() FString DemandId;
    UPROPERTY() FString DemandSource;
    UPROPERTY() FString ClientId;
    UPROPERTY() FString PickupPointId;
    UPROPERTY() FString DeliveryPointId;
    UPROPERTY() FString ShipmentSize;
    UPROPERTY() TArray<FString> MarketCategories;
    UPROPERTY() TArray<FString> TransportModes;
    UPROPERTY() TArray<FString> HandlingTags;
    UPROPERTY() double CreatedAt = 0.;
    UPROPERTY() int32 DemandWorldVersion = 0;
    UPROPERTY() FString Origin;
    UPROPERTY() FString Destination;
    UPROPERTY() FString CargoId;
    UPROPERTY() FString CargoName;
    UPROPERTY() FString Service;
    UPROPERTY() FString Insurance;
    UPROPERTY() int32 Units = 0;
    UPROPERTY() int32 Difficulty = 0;
    UPROPERTY() double DifficultyScore = 0.;
    UPROPERTY() TArray<double> DifficultyFactors;
    UPROPERTY() FString MarketReason;
    UPROPERTY() double Fragility = 0.;
    UPROPERTY() int32 ConfigurationVersion = 0;
    UPROPERTY() double MassKg = 0.;
    UPROPERTY() double VolumeM3 = 0.;
    UPROPERTY() double ChargeableKg = 0.;
    UPROPERTY() double PhysicalKm = 0.;
    UPROPERTY() double ReferenceMinutes = 0.;
    UPROPERTY() bool QuantumEligible = false;
    UPROPERTY() double CalibrationSeconds = 0.;
    UPROPERTY() double AllowedSeconds = 0.;
    UPROPERTY() double EarliestSeconds = 0.;
    UPROPERTY() double LiabilityRate = 0.;
    UPROPERTY() double MarketMultiplier = 1.;
    UPROPERTY() double TerminalFeesCR = -1.;
    UPROPERTY() int64 LiabilityCap = 0;
    UPROPERTY() TArray<FString> RequiredEquipment;
    UPROPERTY() TArray<FString> RequiredLicenses;
    UPROPERTY() int64 ReferenceCost = 0;
    UPROPERTY() int64 Reward = 0;
    UPROPERTY() int64 DeclaredValue = 0;
    UPROPERTY() int64 Handling = 0;
    UPROPERTY() int64 InsurancePremium = 0;
    UPROPERTY() int64 MassCost = 0;
    UPROPERTY() double BaseRate = 0.;
    UPROPERTY() double TimeRate = 0.;
    UPROPERTY() double ManualDistanceRate = 0.;
    UPROPERTY() double LocalJumpRate = 0.;
    UPROPERTY() double InterplanetaryJumpRate = 0.;
    UPROPERTY() double VehicleRate = 0.;
    UPROPERTY() TArray<double> DelayThresholds;
    UPROPERTY() TArray<double> DelayRates;
    UPROPERTY() int32 DeliveryReputation = 0;

    bool Valid() const;
};

USTRUCT()
struct FDeliveryTransfer
{
    GENERATED_BODY()

    UPROPERTY() FString PreviousHolder;
    UPROPERTY() FString NewHolder;
    UPROPERTY() double ElapsedSeconds = 0.;
};

USTRUCT()
struct FDeliveryLedgerEntry
{
    GENERATED_BODY()

    UPROPERTY() FString Key;
    UPROPERTY() int64 Amount = 0;
    UPROPERTY() int64 BalanceAfter = 0;
};

USTRUCT()
struct FLogisticsSaveData
{
    GENERATED_BODY()

    UPROPERTY() int32 Schema = 0;
    UPROPERTY() EDeliveryStage Stage = EDeliveryStage::Available;
    UPROPERTY() FDeliveryTerms Terms;
    UPROPERTY() int64 OpeningBalance = 0;
    UPROPERTY() int64 Balance = 0;
    UPROPERTY() FString CargoInstanceId;
    UPROPERTY() FString CargoHolder;
    UPROPERTY() TArray<FDeliveryTransfer> Transfers;
    UPROPERTY() TArray<FDeliveryLedgerEntry> Ledger;
    UPROPERTY() int32 Deliveries = 0;
    UPROPERTY() int32 Reputation = 0;
    UPROPERTY() double ElapsedSeconds = 0.;
    UPROPERTY() double FlightSeconds = 0.;
    UPROPERTY() double ManualKm = 0.;
    UPROPERTY() int32 LocalJumps = 0;
    UPROPERTY() int32 InterplanetaryJumps = 0;
    UPROPERTY() int64 ActualTripCost = 0;
    UPROPERTY() int64 DelayDeduction = 0;

    bool Valid() const;
};
