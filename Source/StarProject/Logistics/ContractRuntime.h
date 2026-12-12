#pragma once

#include "AcceptanceEligibility.h"
#include "AcceptanceTransaction.h"
#include "ContractSaveData.h"
#include "../FreightCatalog.h"

class FJsonObject;
namespace ActiveJobs { struct JobView; struct PlanInput; struct PlanResult; struct InsertionResult; }

enum class EFreightAction { Accept, Collect, Deliver, Cancel, Return, Track };

struct FLogisticsPoint
{
    FString Id;
    FString NodeId;
    FString Type;
    FString ReferenceFrameId;
    FTransform LocalTransform;
    double ActivationRadiusCm = 350.;
    FTransform Resolve(const FTransform& ReferenceFrame) const { return LocalTransform * ReferenceFrame; }
};

struct FLogisticsNode
{
    FString Id;
    FString Name;
    FString NavigationTargetId;
    FString ReferenceFrameId;
    EFreightScale Type = EFreightScale::Small;
    int32 Region = 0;
    FVector Up = FVector::UpVector;
    FVector WorldPosition = FVector::ZeroVector;
    double ElevationM = 0.;
    double StorageUnitsPerCargo = 0.;
    double ApproachMargin = 0.;
    double TerrainGrade = 0.;
    int32 Berths = 0;
    TArray<FString> InteractionPointIds;
    TArray<FString> Production;
    TArray<FString> Consumption;
    TArray<FString> Services;
};

enum class ELogisticsTransportMode { SurfaceManualFlight, SurfaceQuantumFlight, GroundTransport, OrbitalTransfer };

struct FLogisticsRoute
{
    FString Origin;
    FString Destination;
    ELogisticsTransportMode Mode = ELogisticsTransportMode::SurfaceManualFlight;
    double PhysicalKm = 0.;
    double ManualKm = 0.;
    double TravelSeconds = 0.;
    double HandlingSeconds = 0.;
    int64 OperatingCost = 0;
    bool QuantumEligible = false;
};

struct FQuotedMarketCandidate
{
    FDeliveryTerms Terms;
    double OfferExpiresAt = 0.;
    bool PartialDelivery = true;
};

struct FMarketGenerationReport
{
    FString Reason;
    int32 DemandsWithWork = 0;
    int32 StockBlocked = 0;
    int32 RouteBlocked = 0;
    int32 ServiceBlocked = 0;
    int32 CapacityBlocked = 0;
    int32 QuoteRejected = 0;
    int32 Published = 0;
};

struct FFreightAcceptanceRequest
{
    FString RequestId;
    FString IdempotencyKey;
    FString ContractId;
    FString CarrierId = TEXT("player");
    FString VehicleId;
    FString InsurancePlan;
    int32 ExpectedContractVersion = 0;
    int32 ExpectedQuoteVersion = 0;
};

enum class EFreightAcceptanceOutcome { Accepted, Replayed, InvalidRequest, Ineligible, VersionConflict,
    IdempotencyConflict, AlreadyAssigned, Aborted, ResponseLost };

struct FFreightAcceptanceResult
{
    EFreightAcceptanceOutcome Outcome = EFreightAcceptanceOutcome::InvalidRequest;
    FreightAcceptance::EligibilityResult Eligibility;
    FString AcceptedContractId;
    FString AssignmentId;
    FString Message;

    bool Success() const { return Outcome == EFreightAcceptanceOutcome::Accepted || Outcome == EFreightAcceptanceOutcome::Replayed; }
};

class FContractRuntime
{
public:
    bool Initialize(const TArray<FFreightSite>& Sites);
    bool Initialize(const TArray<FFreightSite>& Sites, TSharedPtr<FJsonObject> Config);
    void Restore(const FFreightEconomySave& Saved, const FLogisticsSaveData& Legacy);
    const FFreightEconomySave& Get() const { return State; }
    const FString& VesselId() const { return Vessel; }
    const FContractInstance* Find(const FString& Id) const;
    const TMap<FString, FLogisticsNode>& Nodes() const { return Network; }
    const TMap<FString, FLogisticsPoint>& Points() const { return PointsById; }
    void OpenMarket(const FString& Node, bool Parked = true);
    void NotifyMarketChange(const FString& Node);
    const FMarketGenerationReport* MarketReport(const FString& Node) const { return MarketReports.Find(Node); }
    bool Act(EFreightAction Action, const FString& Id, const FString& Node, bool Parked, const TArray<FString>& CargoIds, FString& Message);
    FFreightAcceptanceRequest MakeAcceptanceRequest(const FString& ContractId) const;
    FreightAcceptance::EligibilityResult PreviewAcceptance(const FFreightAcceptanceRequest& Request, const FString& Node) const;
    FFreightAcceptanceResult SubmitAcceptanceRequest(const FFreightAcceptanceRequest& Request, const FString& Node,
        FreightAcceptance::Checkpoint Failure = FreightAcceptance::Checkpoint::None);
    const FFreightAcceptanceRecord* GetAssignmentResult(const FString& IdempotencyKey) const;
    void Observe(double SimulationSeconds, double RealSeconds, bool Operating, double ManualKm,
        bool Quantum, bool Jump, bool Interplanetary, bool Landed = false, bool Approach = false, bool Landing = false);
    void ObserveCargoAcceleration(double Seconds, double MetresPerSecondSquared);
    bool RecordDamage(const FString& ContractId, const FString& CargoId, double Severity, const FString& Cause);
    FString Objective() const;
    FString ExportTelemetry(const FString& Id) const;
    FString ExportNetwork() const;
    FString ExportMarketSnapshot(const FString& Facility) const;
    TSharedPtr<FJsonObject> GetMarketSnapshot(const FString& Facility) const;
    TSharedPtr<FJsonObject> GetActiveJobsSnapshot(const FString& AtNode) const;
    TSharedPtr<FJsonObject> GetJob(const FString& ContractId, const FString& AtNode) const;
    TSharedPtr<FJsonObject> GetJobsPage(const FString& AtNode, const FString& Facility, const FString& Status,
        const FString& Vehicle, int32 Offset, int32 Limit, bool IncludeClosed = false) const;
    ActiveJobs::JobView GetJobObjectives(const FContractInstance& Job, const FString& AtNode) const;
    ActiveJobs::PlanResult EvaluateActiveJobPlan(const FString& Start, const FActiveJobPlanSave& Plan) const;
    FActiveJobPlanSave SuggestActiveJobPlan(const FString& Start) const;
    ActiveJobs::InsertionResult EvaluateJobInsertion(const FString& Start, const FString& CandidateContract) const;
    bool UpdateActiveJobPlan(const FString& Start, const FActiveJobPlanSave& Plan, int32 ExpectedRevision, FString& Message);
    bool SetActiveJobPriority(const FString& ContractId, int32 Priority);
    bool ArchiveActiveJob(const FString& ContractId);
    FString CheckActiveJobReassignment(const FString& ContractId, const FString& VehicleId) const;
    FString ExportActiveJobs(const FString& AtNode) const;
    bool EstimateRoute(const FString& Origin, const FString& Destination,
        ELogisticsTransportMode Mode, FLogisticsRoute& Route) const;
    TArray<FLogisticsRoute> PlanRoute(const FString& Origin, const TArray<FString>& Stops, bool Optimize, bool ReturnToOrigin) const;
    FString ProgressTitle() const;
    TArray<FString> OfferedUpgrades() const;
    int64 UpgradePrice(const FString& Id) const;
    bool BuyUpgrade(const FString& Node, const FString& Id, FString& Message);
    double Radius() const { return ServiceRadius; }
    double LoadedKg() const;
    double LoadedM3() const;
    double CapacityKg() const { return MaxKg; }
    double CapacityM3() const { return MaxM3; }

private:
    FFreightEconomySave State;
    TSharedPtr<FJsonObject> Config;
    TMap<FString, FLogisticsNode> Network;
    TMap<FString, FLogisticsPoint> PointsById;
    FString Vessel;
    TArray<FString> Equipment;
    TArray<FString> Licenses;
    double ServiceRadius = 0.;
    double MaxKg = 0.;
    double MaxM3 = 0.;

    ActiveJobs::PlanInput BuildActiveJobPlanInput(const FString& Start, const FActiveJobPlanSave& Plan,
        const FContractInstance* Candidate = nullptr) const;
    static void RecordJobEvent(FFreightEconomySave& Target, const FString& ContractId, const TCHAR* Kind,
        const TCHAR* Reason = TEXT(""), const TArray<FString>& CargoIds = {});
    void AdvancePlannedAction(const FString& ContractId, const TCHAR* Kind, int32 Units);
    void RunMarket(const FString& Node, int32 Epoch);
    void ReviewMarket(const FString& Node, bool ListingsReconciled = false);
    void ReviewVisitedMarkets();
    void ReconcileListings();
    void NotifyMarketChange(FFreightEconomySave& Target, const FString& Node) const;
    void RecordMarketEvent(const FString& ContractId, const TCHAR* Kind, const TCHAR* Reason);
    static void RecordMarketEvent(FFreightEconomySave& Target, const FString& ContractId, const TCHAR* Kind, const TCHAR* Reason);
    bool PublishMarketOffer(FQuotedMarketCandidate Candidate);
    TMap<FString, FMarketGenerationReport> MarketReports;
    void CloseTrip(const FString& Destination);
    void Post(const FString& Key, int64 Amount);
    void Finish(FContractInstance& Job, bool Returning);
    bool ImportStarter();
    bool Eligible(const FDeliveryTerms& Terms) const;
    void UpdateShipConfiguration();
    void InitializeIndustry();
    void AdvanceIndustry();
    const FJsonObject& IndustryProfile(const FLogisticsNode& Node) const;
    int32 DemandGap(const FString& Node, const FString& Cargo, bool CountOffers) const;
    int32 DemandRequested(const FString& Node, const FString& Cargo) const;
    int32 CommittedDemand(const FString& Node, const FString& Cargo, bool OffersOnly) const;
    int32 FreeStorage(const FString& Node, const FString& Cargo) const;
    void PostGoods(const FString& Node, const FString& Cargo, const TCHAR* Flow, int32 Delta);
    TArray<FString> IndustryNodes;
    double NextIndustryTime = 0.;
};
