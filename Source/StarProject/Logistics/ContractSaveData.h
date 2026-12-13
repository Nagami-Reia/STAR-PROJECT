#pragma once

#include "LogisticsSaveData.h"
#include "AcceptanceSaveData.h"
#include "ActiveJobSaveData.h"
#include "ContractSaveData.generated.h"

UENUM()
enum class EContractStage : uint8
{
    Generated, Available, Accepted, Reserved, PickedUp, InTransit,
    Delivered, Inspected, Settled, Expired, Cancelled, Failed, Rejected, Returning
};

USTRUCT()
struct FContractCargo
{
    GENERATED_BODY()

    UPROPERTY() FString Id;
    UPROPERTY() FString Holder;
    UPROPERTY() int32 Units = 0;
    UPROPERTY() double Condition = 1.;
    UPROPERTY() double AccelerationExposureSeconds = 0.;
    UPROPERTY() TArray<FDeliveryTransfer> Custody;
    UPROPERTY() TArray<FString> DamageCauses;
    UPROPERTY() TArray<double> DamageAmounts;
};

USTRUCT()
struct FContractInstance
{
    GENERATED_BODY()

    UPROPERTY() FDeliveryTerms Terms;
    UPROPERTY() TArray<EContractStage> History;
    UPROPERTY() TArray<FContractCargo> Cargo;
    UPROPERTY() double OfferedUntil = 0.;
    UPROPERTY() double AcceptedAt = 0.;
    UPROPERTY() double ClosedAt = 0.;
    UPROPERTY() double AcceptedRealAt = 0.;
    UPROPERTY() double RealPlaySeconds = 0.;
    UPROPERTY() double FirstPickupAt = -1.;
    UPROPERTY() double LastPickupAt = -1.;
    UPROPERTY() double LastHandoverAt = -1.;
    UPROPERTY() double OperatingSeconds = 0.;
    UPROPERTY() double QuantumSeconds = 0.;
    UPROPERTY() double ApproachSeconds = 0.;
    UPROPERTY() double LandingSeconds = 0.;
    UPROPERTY() double ManualKm = 0.;
    UPROPERTY() int32 LocalJumps = 0;
    UPROPERTY() int32 InterplanetaryJumps = 0;
    UPROPERTY() int64 AllocatedCost = 0;
    UPROPERTY() int64 PrepaidTravel = 0;
    UPROPERTY() bool PickupOnCredit = false;
    UPROPERTY() bool WalletObserved = false;
    UPROPERTY() int64 OpeningWallet = 0;
    UPROPERTY() int64 ClosingWallet = 0;
    UPROPERTY() int64 LateDeduction = 0;
    UPROPERTY() int64 DamageDeduction = 0;
    UPROPERTY() int64 InsuranceCompensation = 0;
    UPROPERTY() FString RejectionReason;
    UPROPERTY() bool PickupPaid = false;
    UPROPERTY() bool StockReserved = false;
    UPROPERTY() bool PartialDelivery = true;
    UPROPERTY() bool Legacy = false;

    EContractStage Stage() const { return History.IsEmpty() ? EContractStage::Generated : History.Last(); }
    bool Active() const;
    bool Advance(EContractStage Next);
};

USTRUCT()
struct FTransportShare
{
    GENERATED_BODY()

    UPROPERTY() FString ContractId;
    UPROPERTY() TArray<FString> CargoIds;
    UPROPERTY() double Weight = 0.;
    UPROPERTY() int64 Cents = 0;
};

UENUM()
enum class ETransportPurpose : uint8
{
    PersonalTravel, LoadedTransport, EmptyRepositioning, EmptyReturn, MaintenanceTravel, TestOrTutorialTravel
};

USTRUCT()
struct FTransportTrip
{
    GENERATED_BODY()

    UPROPERTY() int32 Id = 0;
    UPROPERTY() FString Vehicle;
    UPROPERTY() FString Origin;
    UPROPERTY() FString Destination;
    UPROPERTY() double Departure = 0.;
    UPROPERTY() double Arrival = 0.;
    UPROPERTY() double OperatingSeconds = 0.;
    UPROPERTY() double QuantumSeconds = 0.;
    UPROPERTY() double ApproachSeconds = 0.;
    UPROPERTY() double LandingSeconds = 0.;
    UPROPERTY() double ManualKm = 0.;
    UPROPERTY() int32 LocalJumps = 0;
    UPROPERTY() int32 InterplanetaryJumps = 0;
    UPROPERTY() double BaseRate = 0.;
    UPROPERTY() double TimeRate = 0.;
    UPROPERTY() double DistanceRate = 0.;
    UPROPERTY() double LocalRate = 0.;
    UPROPERTY() double InterplanetaryRate = 0.;
    UPROPERTY() int64 Cost = 0;
    UPROPERTY() int64 UnallocatedCost = 0;
    UPROPERTY() bool DirectDebit = false;
    UPROPERTY() ETransportPurpose Purpose = ETransportPurpose::PersonalTravel;
    UPROPERTY() double VehicleRate = 0.;
    UPROPERTY() TArray<FTransportShare> Shares;
};

USTRUCT()
struct FNpcFreight
{
    GENERATED_BODY()

    UPROPERTY() int64 Id = 0;
    UPROPERTY() FString Origin;
    UPROPERTY() FString Destination;
    UPROPERTY() FString Cargo;
    UPROPERTY() int32 Units = 0;
    UPROPERTY() double Departure = 0.;
    UPROPERTY() double Arrival = 0.;
};

USTRUCT()
struct FMarketFeedEvent
{
    GENERATED_BODY()

    UPROPERTY() int64 Sequence = 0;
    UPROPERTY() FString ContractId;
    UPROPERTY() FString Kind;
    UPROPERTY() FString Reason;
    UPROPERTY() double WorldTime = 0.;
};

USTRUCT()
struct FMarketRegistrySave
{
    GENERATED_BODY()

    UPROPERTY() int64 NextOfferSerial = 1;
    UPROPERTY() int64 NextEventSequence = 1;
    UPROPERTY() TArray<FMarketFeedEvent> Events;
    UPROPERTY() int32 Revision = 0;
    UPROPERTY() double NextReviewAt = 0.;
    UPROPERTY() TSet<FString> VisitedOrigins;
    UPROPERTY() TSet<FString> DirtyOrigins;
};

USTRUCT()
struct FFreightEconomySave
{
    GENERATED_BODY()

    UPROPERTY() int32 Schema = 0;
    UPROPERTY() int64 OpeningBalance = 0;
    UPROPERTY() int64 Balance = 0;
    UPROPERTY() int32 Deliveries = 0;
    UPROPERTY() int32 Reputation = 0;
    UPROPERTY() double WorldSeconds = 0.;
    UPROPERTY() double RealPlaySeconds = 0.;
    UPROPERTY() int32 MarketSeed = 0;
    UPROPERTY() int32 StockEpoch = 0;
    UPROPERTY() FString Tracked;
    UPROPERTY() FString LastTerminal;
    UPROPERTY() TMap<FString, int64> Purchases;
    UPROPERTY() TArray<FDeliveryLedgerEntry> Ledger;
    UPROPERTY() TArray<FContractInstance> Contracts;
    UPROPERTY() TMap<FString, int32> Stock;
    UPROPERTY() TMap<FString, int32> GeneratedEpochs;
    UPROPERTY() FMarketRegistrySave MarketRegistry;
    UPROPERTY() TArray<FFreightAcceptanceRecord> AcceptanceRecords;
    UPROPERTY() FActiveJobMetadataSave Jobs;
    UPROPERTY() bool IndustryInitialized = false;
    UPROPERTY() int32 IndustryTick = 0;
    UPROPERTY() int64 NextNpcShipmentId = 1;
    UPROPERTY() TMap<FString, int64> IndustryFlows;
    UPROPERTY() TArray<FNpcFreight> NpcShipments;
    UPROPERTY() FTransportTrip ActiveTrip;
    UPROPERTY() TArray<FTransportTrip> Trips;

    bool Valid() const;
};
