#include "ContractRuntime.h"
#include "ContractGenerator.h"
#include "MarketRegistry.h"
#include "Containers/StringConv.h"

#include "EconomyModel.h"
#include "LogisticsQuotes.h"
#include "../SurveyMode.h"
#include "../SurveyTerrain.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/Crc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Policies/CondensedJsonPrintPolicy.h"

namespace
{
using Stage = EContractStage;
constexpr int64 MoneyLimit = 1000000000000000LL;
constexpr double ClockLimit = 1.e9;

bool Nonnegative(double Value, double Maximum = ClockLimit)
{
    return FMath::IsFinite(Value) && Value >= 0. && Value <= Maximum;
}

bool Transition(Stage From, Stage To)
{
    switch (From)
    {
        case Stage::Generated: return To == Stage::Available;
        case Stage::Available: return To == Stage::Accepted || To == Stage::Expired;
        case Stage::Accepted: return To == Stage::Reserved;
        case Stage::Reserved: return To == Stage::PickedUp || To == Stage::Cancelled;
        case Stage::PickedUp: return To == Stage::InTransit;
        case Stage::InTransit: return To == Stage::Delivered || To == Stage::Returning || To == Stage::Rejected;
        case Stage::Delivered: return To == Stage::Inspected;
        case Stage::Inspected: return To == Stage::Settled || To == Stage::Failed;
        case Stage::Rejected: return To == Stage::Returning;
        case Stage::Returning: return To == Stage::Cancelled;
        default: return false;
    }
}

FString PointId(const FString& Node, const FString& Type) { return Node + TEXT("/") + Type + TEXT("/01"); }
FString StockKey(const FDeliveryTerms& Terms) { return Terms.Origin + TEXT("/") + Terms.CargoId; }

const FJsonObject& Section(const FJsonObject& Obj, const TCHAR* Key)
{
    const TSharedPtr<FJsonObject>* Child = nullptr;
    static const FJsonObject Empty;
    return Obj.TryGetObjectField(Key, Child) && Child->IsValid() ? **Child : Empty;
}

double Number(const FJsonObject& Obj, const TCHAR* Key, double Default, double Max = 1000000.)
{
    double Value = 0.;
    return Obj.TryGetNumberField(Key, Value) && Nonnegative(Value, Max) ? Value : Default;
}

FString String(const FJsonObject& Obj, const TCHAR* Key)
{
    FString Value;
    Obj.TryGetStringField(Key, Value);
    return Value;
}

const TArray<TSharedPtr<FJsonValue>>& Array(const FJsonObject& Obj, const TCHAR* Key)
{
    const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
    static const TArray<TSharedPtr<FJsonValue>> Empty;
    return Obj.TryGetArrayField(Key, Items) ? *Items : Empty;
}

TArray<FString> Strings(const FJsonObject& Obj, const TCHAR* Key)
{
    TArray<FString> Result;
    for (const auto& Value : Array(Obj, Key)) Result.Add(Value->AsString());
    return Result;
}

void Transfer(FContractCargo& Cargo, const FString& NewHolder, double Clock)
{
    auto& Event = Cargo.Custody.AddDefaulted_GetRef();
    Event.PreviousHolder = Cargo.Holder;
    Event.NewHolder = NewHolder;
    Event.ElapsedSeconds = Clock;
    Cargo.Holder = NewHolder;
}

int32 UnitsAt(const FContractInstance& Contract, const FString& Holder)
{
    int32 Count = 0;
    for (const auto& Cargo : Contract.Cargo)
        if (Cargo.Holder == Holder) Count += Cargo.Units;
    return Count;
}

int64 PickupCost(const FDeliveryTerms& Terms) { return Terms.Handling + Terms.InsurancePremium + Terms.MassCost; }

FString PublishedId(int64 Serial)
{
    const auto Id = LogisticsMarket::PublishedOfferId(Serial);
    return FString(UTF8_TO_TCHAR(Id.c_str()));
}

FString LegChargeKey(int32 Id)
{
    return FString::Printf(TEXT("transport/%d/operating"), Id);
}

int64 OperatingCost(const FTransportTrip& Trip)
{
    using namespace LogisticsEconomy;
    return Cents(TripCost({Trip.BaseRate, Trip.TimeRate, Trip.DistanceRate, Trip.LocalRate, Trip.InterplanetaryRate, 0., Trip.VehicleRate},
        {Trip.OperatingSeconds / 60., Trip.ManualKm, Trip.LocalJumps, Trip.InterplanetaryJumps}));
}
}

bool FContractInstance::Active() const
{
    return Stage() == EContractStage::Reserved || Stage() == EContractStage::InTransit || Stage() == EContractStage::Returning;
}

bool FContractInstance::Advance(EContractStage Next)
{
    if (!Transition(Stage(), Next)) return false;
    if (History.IsEmpty()) History.Add(EContractStage::Generated);
    History.Add(Next);
    return true;
}

bool FFreightEconomySave::Valid() const
{
    if (Schema == 0) return Contracts.IsEmpty() && AcceptanceRecords.IsEmpty() && Jobs.Events.IsEmpty() &&
        Jobs.Plan.Actions.IsEmpty() && Jobs.Plan.Revision == 0 && Jobs.NextEventSequence == 1 &&
        Jobs.Priorities.IsEmpty() && Jobs.Archived.IsEmpty() && Ledger.IsEmpty() && ActiveTrip.Id == 0 && Trips.IsEmpty();
    if ((Schema != 2 && Schema != 3) || OpeningBalance < 0 || OpeningBalance > MoneyLimit || Balance < -MoneyLimit || Balance > MoneyLimit ||
        !Nonnegative(WorldSeconds) || !Nonnegative(RealPlaySeconds) || StockEpoch < 0 ||
        Deliveries < 0 || Reputation < 0 || MarketRegistry.NextOfferSerial < 1 ||
        MarketRegistry.Revision < 0 || !Nonnegative(MarketRegistry.NextReviewAt, ClockLimit + 60.)) return false;

    int64 LastEvent = 0;
    if (MarketRegistry.NextEventSequence < 1 || MarketRegistry.Events.Num() > 128) return false;
    for (const auto& Event : MarketRegistry.Events)
    {
        if (Event.Sequence <= LastEvent || Event.Sequence >= MarketRegistry.NextEventSequence ||
            Event.Kind.IsEmpty() || Event.ContractId.IsEmpty() || !Nonnegative(Event.WorldTime, WorldSeconds)) return false;
        LastEvent = Event.Sequence;
    }
    for (const auto& Dirty : MarketRegistry.DirtyOrigins)
        if (!MarketRegistry.VisitedOrigins.Contains(Dirty)) return false;

    TMap<FString, const FContractInstance*> ContractIds;
    TMap<FString, FString> CargoOwners;
    TMap<FString, int64> ExpectedLedger;
    int64 Successes = 0;
    int64 EarnedReputation = 0;
    for (const auto& Job : Contracts)
    {
        const auto& T = Job.Terms;
        if (!T.Valid() || ContractIds.Contains(T.Id) || Job.History.Num() < 2 || Job.History[0] != Stage::Generated ||
            !Nonnegative(Job.OfferedUntil) || !Nonnegative(Job.AcceptedAt, WorldSeconds) || !Nonnegative(Job.ClosedAt, WorldSeconds) ||
            !Nonnegative(Job.AcceptedRealAt, RealPlaySeconds) || !Nonnegative(Job.RealPlaySeconds, RealPlaySeconds) ||
            !Nonnegative(Job.OperatingSeconds) || !Nonnegative(Job.QuantumSeconds, Job.OperatingSeconds) ||
            !Nonnegative(Job.ApproachSeconds, Job.OperatingSeconds) || !Nonnegative(Job.LandingSeconds, Job.OperatingSeconds) ||
            !Nonnegative(Job.ManualKm) || Job.LocalJumps < 0 || Job.InterplanetaryJumps < 0 ||
            Job.AllocatedCost < 0 || Job.AllocatedCost > MoneyLimit ||
            Job.PrepaidTravel < 0 || Job.PrepaidTravel > Job.AllocatedCost ||
            (Schema == 2 && (Job.PrepaidTravel != 0 || Job.PickupOnCredit)) || (Job.PickupOnCredit && !Job.PickupPaid) || Job.LateDeduction < 0 || Job.LateDeduction > T.Reward ||
            Job.DamageDeduction < 0 || Job.DamageDeduction > T.LiabilityCap ||
            Job.InsuranceCompensation < 0 || Job.InsuranceCompensation > T.DeclaredValue)
            return false;
        if (T.PublishedSerial < 0 || T.PublishedSerial >= MarketRegistry.NextOfferSerial ||
            (T.PublishedSerial > 0 && (T.Id != PublishedId(T.PublishedSerial) || T.PlanningId.IsEmpty() ||
                T.DemandWorldVersion > MarketRegistry.Revision))) return false;
        ContractIds.Add(T.Id, &Job);
        for (int32 I = 1; I < Job.History.Num(); ++I)
            if (!Transition(Job.History[I-1], Job.History[I])) return false;
        int64 TotalUnits = 0;
        const FString Pickup = PointId(T.Origin, TEXT("PICKUP"));
        const FString Delivery = PointId(T.Destination, TEXT("DELIVERY"));
        for (const auto& Cargo : Job.Cargo)
        {
            if (Cargo.Id.IsEmpty() || CargoOwners.Contains(Cargo.Id) || Cargo.Units < 1 ||
                !Nonnegative(Cargo.Condition, 1.) || !Nonnegative(Cargo.AccelerationExposureSeconds) || Cargo.Holder.IsEmpty() ||
                Cargo.DamageCauses.Num() != Cargo.DamageAmounts.Num())
                return false;
            for (double Damage : Cargo.DamageAmounts) if (!Nonnegative(Damage, 1.) || Damage == 0.) return false;
            CargoOwners.Add(Cargo.Id, T.Id);
            TotalUnits += Cargo.Units;
            FString Holder = Pickup;
            double Since = 0.;
            for (const auto& Event : Cargo.Custody)
            {
                if (Event.PreviousHolder != Holder || Event.NewHolder.IsEmpty() || Event.NewHolder == Holder ||
                    !Nonnegative(Event.ElapsedSeconds, WorldSeconds) || Event.ElapsedSeconds < Since)
                    return false;
                Holder = Event.NewHolder;
                Since = Event.ElapsedSeconds;
            }
            if (Cargo.Holder != Holder) return false;
            if ((Job.Stage() == Stage::Settled || Job.Stage() == Stage::Failed) && Holder != Delivery) return false;
            if (Job.Stage() == Stage::Reserved && Holder != Pickup) return false;
            if (Job.Stage() == Stage::Cancelled && Holder != Pickup && Holder != Delivery) return false;
        }
        if (TotalUnits != ((Job.Stage() == Stage::Available || Job.Stage() == Stage::Expired) ? 0 : T.Units)) return false;
        if (Job.StockReserved && (!Job.Active() || !Stock.Contains(StockKey(T)))) return false;
        if (Job.PickupPaid) ExpectedLedger.Add(T.Id + TEXT("/pickup"), -PickupCost(T));
        if (Job.Stage() == Stage::Settled || Job.Stage() == Stage::Failed)
        {
            if (!Job.PickupPaid) return false;
            ExpectedLedger.Add(T.Id + TEXT("/settlement"), LogisticsEconomy::SettlementCash(T.Reward, Job.LateDeduction, Job.DamageDeduction, Job.AllocatedCost, Job.PrepaidTravel));
            if (Job.Stage() == Stage::Settled)
            {
                ++Successes;
                EarnedReputation += T.DeliveryReputation;
            }
        }
        if (Job.Stage() == Stage::Cancelled && Job.PickupPaid) ExpectedLedger.Add(T.Id + TEXT("/return"), -Job.AllocatedCost + Job.PrepaidTravel - Job.DamageDeduction);
    }
    TSet<FString> AcceptanceKeys, AcceptedContracts;
    for (const auto& Entry : AcceptanceRecords)
    {
        const auto* Job = ContractIds.FindRef(Entry.ContractId);
        if (!Job || !Job->History.Contains(Stage::Accepted) || Entry.Key.IsEmpty() || Entry.Key.Len() > 160 ||
            Entry.RequestId.IsEmpty() || Entry.RequestId.Len() > 160 ||
            Entry.AssignmentId != Entry.ContractId + TEXT("/ASSIGNMENT") ||
            Entry.CarrierId != TEXT("player") || Entry.VehicleId.IsEmpty() || Entry.VehicleId.Len() > 160 ||
            Entry.ContractVersion != FMath::Max(1, Job->Terms.ContractVersion) ||
            Entry.QuoteVersion != Job->Terms.ConfigurationVersion || Entry.AcceptedAt != Job->AcceptedAt ||
            (!Entry.InsurancePlan.IsEmpty() && Entry.InsurancePlan != Job->Terms.Insurance) ||
            AcceptanceKeys.Contains(Entry.Key) || AcceptedContracts.Contains(Entry.ContractId)) return false;
        AcceptanceKeys.Add(Entry.Key);
        AcceptedContracts.Add(Entry.ContractId);
    }
    const auto IsKnownJob = [&](const FString& Id)
    {
        const auto* Job = ContractIds.FindRef(Id);
        return Job && Job->History.Contains(Stage::Accepted);
    };
    if (Jobs.NextEventSequence < 1 || Jobs.Events.Num() > 128 || Jobs.Plan.Revision < 0 ||
        Jobs.Plan.Actions.Num() > 512 || !Nonnegative(Jobs.Plan.CreatedAt, WorldSeconds) ||
        (Jobs.Plan.Revision == 0 && (!Jobs.Plan.Actions.IsEmpty() || !Jobs.Plan.Id.IsEmpty())) ||
        (Jobs.Plan.Revision > 0 && (Jobs.Plan.Id != TEXT("FreightPlan/") + Jobs.Plan.VehicleId ||
            Jobs.Plan.VehicleId.IsEmpty()))) return false;
    int64 JobSequence = 0;
    double EventTime = 0.;
    for (const auto& Event : Jobs.Events)
    {
        if (Event.Sequence <= JobSequence || Event.Sequence >= Jobs.NextEventSequence ||
            !Nonnegative(Event.WorldTime, WorldSeconds) || Event.WorldTime < EventTime ||
            Event.Kind.IsEmpty() || !IsKnownJob(Event.ContractId)) return false;
        JobSequence = Event.Sequence;
        EventTime = Event.WorldTime;
        TSet<FString> References;
        for (const FString& Id : Event.CargoIds)
        {
            if (References.Contains(Id) || CargoOwners.FindRef(Id) != Event.ContractId) return false;
            References.Add(Id);
        }
    }
    for (const auto& Priority : Jobs.Priorities)
        if (!IsKnownJob(Priority.Key) || Priority.Value < 0 || Priority.Value > 2) return false;
    for (const FString& Id : Jobs.Archived)
    {
        if (!IsKnownJob(Id)) return false;
        const Stage Status = ContractIds.FindRef(Id)->Stage();
        if (Status != Stage::Settled && Status != Stage::Failed && Status != Stage::Cancelled) return false;
    }
    for (const auto& Action : Jobs.Plan.Actions)
    {
        const auto* Job = ContractIds.FindRef(Action.ContractId);
        if (!IsKnownJob(Action.ContractId) || Action.Quantity < 1 || Action.Quantity > Job->Terms.Units ||
            (Action.Kind != TEXT("pickup") && Action.Kind != TEXT("deliver") && Action.Kind != TEXT("return"))) return false;
    }
    for (const auto& Purchase : Purchases)
    {
        if (Purchase.Key.IsEmpty() || Purchase.Value <= 0 || Purchase.Value > MoneyLimit) return false;
        ExpectedLedger.Add(TEXT("upgrade/") + Purchase.Key, -Purchase.Value);
    }
    for (const auto& Entry : Stock) if (Entry.Value < 0) return false;
    if (IndustryTick < 0 || NextNpcShipmentId < 1) return false;
    for (const auto& Entry : IndustryFlows) if (Entry.Value < 0) return false;
    TSet<int64> ShipmentIds;
    for (const auto& Shipment : NpcShipments)
    {
        if (Shipment.Id < 1 || Shipment.Id >= NextNpcShipmentId || ShipmentIds.Contains(Shipment.Id) ||
            Shipment.Origin.IsEmpty() || Shipment.Destination.IsEmpty() || Shipment.Origin == Shipment.Destination ||
            Shipment.Cargo.IsEmpty() || Shipment.Units < 1 || !Nonnegative(Shipment.Departure, WorldSeconds) ||
            !FMath::IsFinite(Shipment.Arrival) || Shipment.Arrival < Shipment.Departure) return false;
        ShipmentIds.Add(Shipment.Id);
    }
    for (const auto& Entry : GeneratedEpochs) if (Entry.Value < 0 || Entry.Value > StockEpoch) return false;

    TSet<int32> TripIds;
    TMap<FString, int64> Allocations;
    TMap<FString, int64> Prepayments;
    auto CheckTrip = [&](const FTransportTrip& Trip, bool Closed)
    {
        if (Trip.Id <= 0 || TripIds.Contains(Trip.Id) || Trip.Vehicle.IsEmpty() ||
            !Nonnegative(Trip.Departure, WorldSeconds) || !Nonnegative(Trip.Arrival, WorldSeconds) ||
            (Closed && Trip.Arrival < Trip.Departure) || !Nonnegative(Trip.OperatingSeconds) ||
            !Nonnegative(Trip.QuantumSeconds, Trip.OperatingSeconds) ||
            !Nonnegative(Trip.ApproachSeconds, Trip.OperatingSeconds) || !Nonnegative(Trip.LandingSeconds, Trip.OperatingSeconds) ||
            !Nonnegative(Trip.ManualKm) ||
            Trip.LocalJumps < 0 || Trip.InterplanetaryJumps < 0 ||
            !Nonnegative(Trip.BaseRate, 100000.) || !Nonnegative(Trip.TimeRate, 100000.) ||
            !Nonnegative(Trip.DistanceRate, 100000.) || !Nonnegative(Trip.LocalRate, 100000.) ||
            !Nonnegative(Trip.InterplanetaryRate, 100000.) || !Nonnegative(Trip.VehicleRate, 100000.) ||
            (Schema == 2 && Trip.DirectDebit) || Trip.UnallocatedCost < 0 ||
            static_cast<uint8>(Trip.Purpose) > static_cast<uint8>(ETransportPurpose::TestOrTutorialTravel)) return false;
        TripIds.Add(Trip.Id);
        if (Closed ? (Trip.Cost < 0 || Trip.Cost > MoneyLimit || Trip.Cost != OperatingCost(Trip)) : Trip.Cost != 0)
            return false;
        int64 Sum = 0;
        TSet<FString> ThisTrip;
        for (const auto& Share : Trip.Shares)
        {
            if (!ContractIds.Contains(Share.ContractId) || ThisTrip.Contains(Share.ContractId) || Share.Weight <= 0. ||
                !Nonnegative(Share.Weight) || Share.CargoIds.IsEmpty() || Share.Cents < 0 || Share.Cents > Trip.Cost)
                return false;
            ThisTrip.Add(Share.ContractId);
            TSet<FString> PackageIds;
            for (const FString& Id : Share.CargoIds)
            {
                if (CargoOwners.FindRef(Id) != Share.ContractId || PackageIds.Contains(Id)) return false;
                PackageIds.Add(Id);
            }
            if (Share.Cents > Trip.Cost - Sum) return false;
            Sum += Share.Cents;
            int64& Allocation = Allocations.FindOrAdd(Share.ContractId);
            if (Share.Cents > MoneyLimit - Allocation) return false;
            Allocation += Share.Cents;
            if (Trip.DirectDebit) Prepayments.FindOrAdd(Share.ContractId) += Share.Cents;
        }
        if (Trip.DirectDebit)
        {
            if (Trip.UnallocatedCost != Trip.Cost - Sum) return false;
            if (Closed) ExpectedLedger.Add(LegChargeKey(Trip.Id), -Trip.Cost);
        }
        return Trip.Shares.IsEmpty() || Sum == Trip.Cost;
    };
    for (const auto& Trip : Trips) if (!CheckTrip(Trip, true)) return false;
    if (ActiveTrip.Id != 0 && !CheckTrip(ActiveTrip, false)) return false;
    for (const auto& Job : Contracts)
        if ((!Job.Legacy && Job.AllocatedCost != Allocations.FindRef(Job.Terms.Id)) ||
            Job.PrepaidTravel != Prepayments.FindRef(Job.Terms.Id)) return false;
    if (Successes != Deliveries || EarnedReputation != Reputation || (!Tracked.IsEmpty() && !ContractIds.Contains(Tracked)) ||
        ExpectedLedger.Num() != Ledger.Num()) return false;
    int64 Running = OpeningBalance;
    for (const auto& Entry : Ledger)
    {
        const int64* Expected = ExpectedLedger.Find(Entry.Key);
        if (!Expected || *Expected != Entry.Amount || Entry.Amount < -MoneyLimit || Entry.Amount > MoneyLimit) return false;
        Running += Entry.Amount;
        if (Running < -MoneyLimit || Running > MoneyLimit || Running != Entry.BalanceAfter) return false;
        ExpectedLedger.Remove(Entry.Key);
    }
    if (Running != Balance) return false;
    return true;
}

bool FContractRuntime::Initialize(const TArray<FFreightSite>& Sites)
{
    return Config.IsValid() ? true : Initialize(Sites, LogisticsQuotes::Load());
}

bool FContractRuntime::Initialize(const TArray<FFreightSite>& Sites, TSharedPtr<FJsonObject> Settings)
{
    if (!Settings.IsValid() || Sites.IsEmpty()) return false;
    const auto& Ship = Section(*Settings, TEXT("ship"));
    Vessel = String(Ship, TEXT("id"));
    MaxKg = Number(Ship, TEXT("massKg"), 0., 100000.);
    MaxM3 = Number(Ship, TEXT("volumeM3"), 0., 10000.);
    ServiceRadius = Number(Ship, TEXT("serviceRadiusKm"), 0., 50.);
    if (Vessel.IsEmpty() || MaxKg <= 0. || MaxM3 <= 0. || ServiceRadius <= 0.) return false;
    const bool ReplacingNetwork = Config.IsValid();
    Config = MoveTemp(Settings);
    UpdateShipConfiguration();
    Network.Reset();
    PointsById.Reset();
    for (const auto& Site : Sites)
    {
        if (Site.Code.IsEmpty() || Network.Contains(Site.Code)) continue;
        auto& Node = Network.Add(Site.Code);
        Node.Id = Site.Code;
        Node.Name = Site.Name;
        Node.WorldPosition = Site.Frame.GetLocation();
        Node.ElevationM = (Node.WorldPosition.Size() - SurveyTerrain::MeanRadius) * .01;
        Node.ApproachMargin = Site.ApproachMargin;
        Node.TerrainGrade = Site.MaxGrade;
        Node.Berths = Site.Berths().Num();
        Node.NavigationTargetId = TEXT("Freight/") + Site.Code;
        Node.ReferenceFrameId = Node.NavigationTargetId;
        Node.Type = Site.Scale;
        Node.Region = Site.Region;
        Node.Up = Site.Up;
        const auto& Profiles = Section(*Config, TEXT("nodeProfiles"));
        const auto& Profile = Section(Profiles, Site.Hub() ? TEXT("Hub") :
            Site.Scale == EFreightScale::Medium ? TEXT("Medium") : TEXT("Small"));
        Node.StorageUnitsPerCargo = Number(Profile, TEXT("storagePerCargo"), 32.);
        Node.Production = Strings(Profile, TEXT("production"));
        Node.Consumption = Strings(Profile, TEXT("consumption"));
        Node.Services = Strings(Profile, TEXT("services"));
        for (const TCHAR* Type : {TEXT("DISPATCH"), TEXT("PICKUP"), TEXT("LOADING"), TEXT("DELIVERY"), TEXT("INSPECTION"),
                                 TEXT("STORAGE"), TEXT("SERVICE"), TEXT("TRANSFER"), TEXT("CHECKPOINT")})
        {
            auto& Point = PointsById.Add(PointId(Site.Code, Type));
            Point.Id = PointId(Site.Code, Type);
            Point.NodeId = Site.Code;
            Point.Type = Type;
            Point.ReferenceFrameId = Node.ReferenceFrameId;
            Point.LocalTransform = FTransform(Site.Frame.InverseTransformPosition(Site.Desk()));
            Node.InteractionPointIds.Add(Point.Id);
        }
    }
    if (State.Schema == 0)
    {
        State.Schema = 3;
        State.OpeningBalance = State.Balance = LogisticsEconomy::Cents(Number(*Config, TEXT("startingBalanceCR"), 0.));
        State.MarketSeed = static_cast<int32>(Number(Section(*Config, TEXT("market")), TEXT("seed"), 84127., MAX_int32));
    }
    if (State.MarketSeed == 0)
        State.MarketSeed = static_cast<int32>(Number(Section(*Config, TEXT("market")), TEXT("seed"), 84127., MAX_int32));
    State.MarketRegistry.Revision = FMath::Max(State.MarketRegistry.Revision, State.IndustryTick);
    for (const auto& Entry : State.GeneratedEpochs)
        if (Network.Contains(Entry.Key)) State.MarketRegistry.VisitedOrigins.Add(Entry.Key);
    InitializeIndustry();
    ImportStarter();
    if (ReplacingNetwork)
    {
        if (State.MarketRegistry.Revision < MAX_int32) ++State.MarketRegistry.Revision;
        for (const auto& Origin : State.MarketRegistry.VisitedOrigins)
            State.MarketRegistry.DirtyOrigins.Add(Origin);
    }
    return !Network.IsEmpty();
}

const FContractInstance* FContractRuntime::Find(const FString& Id) const
{
    return State.Contracts.FindByPredicate([&](const auto& Job) { return Job.Terms.Id == Id; });
}

bool FContractRuntime::EstimateRoute(const FString& Origin, const FString& Destination,
    ELogisticsTransportMode Mode, FLogisticsRoute& Out) const
{
    const auto* From = Network.Find(Origin);
    const auto* To = Network.Find(Destination);
    if (!Config.IsValid() || !From || !To || From == To || From->Berths < 1 || To->Berths < 1) return false;
    const double Distance = FreightCatalog::DistanceKm(From->Up, To->Up);
    const bool QuantumEligible = Distance >= ASurveyPawn::QuantumMinRangeKm;
    const bool Quantum = Mode == ELogisticsTransportMode::SurfaceQuantumFlight;
    if (Distance <= 0. || (Quantum && !QuantumEligible) ||
        (!Quantum && Mode != ELogisticsTransportMode::SurfaceManualFlight)) return false;
    const auto& R = Section(*Config, TEXT("route"));
    const auto& C = Section(*Config, TEXT("cost"));
    const auto Flight = LogisticsEconomy::EstimateRoute({Distance, Number(R, TEXT("minimumManualKm"), .25),
        Number(R, TEXT("quantumManualKm"), 14.), FMath::Max(.01, Number(R, TEXT("manualSpeedKmMinute"), 5.)),
        Number(R, TEXT("approachMinutes"), 2.75), Number(R, TEXT("handlingMinutes"), 2.2),
        Number(R, TEXT("localQuantumSeconds"), 15.), ASurveyPawn::CalibrationSeconds, Quantum});
    Out.Origin = Origin;
    Out.Destination = Destination;
    Out.Mode = Mode;
    Out.PhysicalKm = Distance;
    Out.ManualKm = Flight.Flight.ManualKm;
    Out.TravelSeconds = Flight.Flight.Minutes * 60.;
    Out.HandlingSeconds = (Flight.TotalMinutes - Flight.Flight.Minutes) * 60.;
    Out.OperatingCost = LogisticsEconomy::Cents(LogisticsEconomy::TripCost(
        {Number(C, TEXT("base"), 15.), Number(C, TEXT("time"), 4.), Number(C, TEXT("manualDistance"), .8),
         Number(C, TEXT("localJump"), 35.), Number(C, TEXT("interplanetaryJump"), 180.), 0.,
         Number(Section(*Config, TEXT("ship")), TEXT("operatingCostCR"), 0.)}, Flight.Flight));
    Out.QuantumEligible = QuantumEligible;
    return true;
}

TArray<FLogisticsRoute> FContractRuntime::PlanRoute(const FString& Origin, const TArray<FString>& Stops, bool Optimize, bool ReturnToOrigin) const
{
    if (!Network.Contains(Origin) || Stops.Num() > 24) return {};
    TArray<FString> Remaining;
    for (const FString& Stop : Stops)
        if (!Network.Contains(Stop)) return {};
        else if (Stop != Origin) Remaining.AddUnique(Stop);
    auto Leg = [&](const FString& From, const FString& To, FLogisticsRoute& Route)
    {
        return EstimateRoute(From, To, ELogisticsTransportMode::SurfaceQuantumFlight, Route) ||
               EstimateRoute(From, To, ELogisticsTransportMode::SurfaceManualFlight, Route);
    };
    TArray<FLogisticsRoute> Result;
    FString From = Origin;
    while (!Remaining.IsEmpty())
    {
        FLogisticsRoute Best;
        int32 Index = INDEX_NONE;
        for (int32 I = 0; I < (Optimize ? Remaining.Num() : 1); ++I)
        {
            FLogisticsRoute Candidate;
            if (Leg(From, Remaining[I], Candidate) &&
                (Index == INDEX_NONE || Candidate.TravelSeconds < Best.TravelSeconds ||
                (Candidate.TravelSeconds == Best.TravelSeconds && Candidate.OperatingCost < Best.OperatingCost)))
            {
                Best = MoveTemp(Candidate);
                Index = I;
            }
        }
        if (Index == INDEX_NONE) return {};
        From = Remaining[Index];
        Remaining.RemoveAt(Index);
        Result.Add(MoveTemp(Best));
    }
    if (ReturnToOrigin && From != Origin)
    {
        FLogisticsRoute Return;
        if (!Leg(From, Origin, Return)) return {};
        Result.Add(MoveTemp(Return));
    }
    return Result;
}

FString FContractRuntime::ExportNetwork() const
{
    if (!Config.IsValid() || Network.IsEmpty()) return {};
    const auto Root = MakeShared<FJsonObject>();
    Root->SetNumberField(TEXT("schemaVersion"), 1);
    Root->SetNumberField(TEXT("worldSeed"), FFreightSettings::Read().Seed);
    Root->SetNumberField(TEXT("freightLayoutVersion"), 1);
    Root->SetNumberField(TEXT("economyConfigVersion"), Number(*Config, TEXT("version"), 1.));
    Root->SetNumberField(TEXT("worldSeconds"), State.WorldSeconds);
    Root->SetNumberField(TEXT("industryTick"), State.IndustryTick);
    Root->SetNumberField(TEXT("nextNpcShipmentId"), State.NextNpcShipmentId);
    Root->SetStringField(TEXT("generatedAt"), FDateTime::UtcNow().ToIso8601());
    Root->SetStringField(TEXT("coordinateConvention"), TEXT("Meridian globe, longitude east and latitude north in degrees, Unreal Cartesian cm"));
    Root->SetNumberField(TEXT("calibrationSeconds"), ASurveyPawn::CalibrationSeconds);
    FString Atlas;
    if (FFileHelper::LoadFileToString(Atlas, *FPaths::Combine(FPaths::ProjectDir(), TEXT("StarChart/orbit editor/farstar-atlas.json"))))
        Root->SetStringField(TEXT("atlasVersion"), FString::Printf(TEXT("crc32:%08x"), FCrc::StrCrc32(*Atlas)));

    TArray<FString> Ids;
    Network.GetKeys(Ids);
    Ids.Sort();
    TArray<TSharedPtr<FJsonValue>> Nodes, Edges;
    for (const auto& Id : Ids)
    {
        const auto& Node = Network.FindChecked(Id);
        const auto Item = MakeShared<FJsonObject>();
        Item->SetStringField(TEXT("id"), Id);
        Item->SetStringField(TEXT("name"), Node.Name);
        Item->SetNumberField(TEXT("region"), Node.Region);
        Item->SetStringField(TEXT("planet"), TEXT("Meridian"));
        Item->SetStringField(TEXT("referenceFrame"), Node.ReferenceFrameId);
        Item->SetStringField(TEXT("type"), Node.Type == EFreightScale::Hub ? TEXT("Distribution") :
            Node.Type == EFreightScale::Medium ? TEXT("Processing") : TEXT("Extraction"));
        Item->SetNumberField(TEXT("longitude"), FMath::RadiansToDegrees(FMath::Atan2(Node.Up.Y, Node.Up.X)));
        Item->SetNumberField(TEXT("latitude"), FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Node.Up.Z, -1., 1.))));
        Item->SetNumberField(TEXT("elevationM"), Node.ElevationM);
        Item->SetNumberField(TEXT("storagePerCargo"), Node.StorageUnitsPerCargo);
        Item->SetNumberField(TEXT("landingBerths"), Node.Berths);
        Item->SetNumberField(TEXT("approachMarginM"), Node.ApproachMargin);
        Item->SetNumberField(TEXT("terrainGrade"), Node.TerrainGrade);
        const auto Position = MakeShared<FJsonObject>();
        Position->SetNumberField(TEXT("x"), Node.WorldPosition.X);
        Position->SetNumberField(TEXT("y"), Node.WorldPosition.Y);
        Position->SetNumberField(TEXT("z"), Node.WorldPosition.Z);
        Item->SetObjectField(TEXT("worldPositionCm"), Position);
        auto AddList = [&](const TCHAR* Key, const TArray<FString>& Values)
        {
            TArray<TSharedPtr<FJsonValue>> JsonValues;
            for (const FString& Value : Values) JsonValues.Add(MakeShared<FJsonValueString>(Value));
            Item->SetArrayField(Key, MoveTemp(JsonValues));
        };
        AddList(TEXT("services"), Node.Services);
        AddList(TEXT("interactionPoints"), Node.InteractionPointIds);
        AddList(TEXT("productionCategories"), Node.Production);
        AddList(TEXT("consumptionCategories"), Node.Consumption);
        const auto Inventory = MakeShared<FJsonObject>();
        const FString Prefix = Id + TEXT("/");
        for (const auto& Entry : State.Stock)
            if (Entry.Key.StartsWith(Prefix)) Inventory->SetNumberField(Entry.Key.Mid(Prefix.Len()), Entry.Value);
        Item->SetObjectField(TEXT("inventory"), Inventory);
        const auto Flow = MakeShared<FJsonObject>();
        for (const auto& Entry : State.IndustryFlows)
            if (Entry.Key.StartsWith(Prefix)) Flow->SetNumberField(Entry.Key.Mid(Prefix.Len()), Entry.Value);
        Item->SetObjectField(TEXT("flows"), Flow);
        const auto Demand = MakeShared<FJsonObject>();
        for (const auto& Entry : Section(IndustryProfile(Node), TEXT("targets")).Values)
            Demand->SetNumberField(Entry.Key, DemandGap(Id, FString(*Entry.Key), true));
        Item->SetObjectField(TEXT("demand"), Demand);
        int32 Offers = 0;
        for (const auto& Job : State.Contracts)
            if (Job.Terms.Origin == Id && Job.Stage() == Stage::Available &&
                (Job.OfferedUntil == 0. || Job.OfferedUntil > State.WorldSeconds)) ++Offers;
        Item->SetNumberField(TEXT("offers"), Offers);
        Nodes.Add(MakeShared<FJsonValueObject>(Item));
        for (const auto& To : Ids)
        {
            FLogisticsRoute Route;
            if (!EstimateRoute(Id, To, ELogisticsTransportMode::SurfaceQuantumFlight, Route) &&
                !EstimateRoute(Id, To, ELogisticsTransportMode::SurfaceManualFlight, Route)) continue;
            const auto Edge = MakeShared<FJsonObject>();
            Edge->SetStringField(TEXT("id"), Id + TEXT("/") + To);
            Edge->SetStringField(TEXT("origin"), Id);
            Edge->SetStringField(TEXT("destination"), To);
            Edge->SetStringField(TEXT("mode"), Route.QuantumEligible ? TEXT("SurfaceQuantumFlight") : TEXT("SurfaceManualFlight"));
            Edge->SetNumberField(TEXT("physicalKm"), Route.PhysicalKm);
            Edge->SetNumberField(TEXT("manualKm"), Route.ManualKm);
            Edge->SetNumberField(TEXT("travelSeconds"), Route.TravelSeconds);
            Edge->SetNumberField(TEXT("handlingSeconds"), Route.HandlingSeconds);
            Edge->SetNumberField(TEXT("operatingCostCents"), Route.OperatingCost);
            Edge->SetBoolField(TEXT("quantumEligible"), Route.QuantumEligible);
            Edges.Add(MakeShared<FJsonValueObject>(Edge));
        }
    }
    TArray<TSharedPtr<FJsonValue>> Shipments;
    for (const auto& Job : State.NpcShipments)
    {
        const auto Item = MakeShared<FJsonObject>();
        Item->SetNumberField(TEXT("id"), Job.Id);
        Item->SetStringField(TEXT("origin"), Job.Origin);
        Item->SetStringField(TEXT("destination"), Job.Destination);
        Item->SetStringField(TEXT("cargo"), Job.Cargo);
        Item->SetNumberField(TEXT("units"), Job.Units);
        Item->SetNumberField(TEXT("departure"), Job.Departure);
        Item->SetNumberField(TEXT("arrival"), Job.Arrival);
        Shipments.Add(MakeShared<FJsonValueObject>(Item));
    }
    Root->SetArrayField(TEXT("npcShipments"), MoveTemp(Shipments));
    Root->SetArrayField(TEXT("nodes"), MoveTemp(Nodes));
    Root->SetArrayField(TEXT("edges"), MoveTemp(Edges));
    FString Text;
    const auto Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
    if (!FJsonSerializer::Serialize(Root, Writer)) return {};
    const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logistics"));
    IFileManager::Get().MakeDirectory(*Directory, true);
    const FString Path = FPaths::Combine(Directory, TEXT("network.json"));
    return FFileHelper::SaveStringToFile(Text, *Path) ? Path : FString();
}

TSharedPtr<FJsonObject> FContractRuntime::GetMarketSnapshot(const FString& Facility) const
{
    if (!Config.IsValid() || Network.IsEmpty()) return nullptr;
    auto Root = MakeShared<FJsonObject>();
    Root->SetNumberField(TEXT("schemaVersion"), 1);
    Root->SetNumberField(TEXT("worldTime"), State.WorldSeconds);
    Root->SetNumberField(TEXT("revision"), State.MarketRegistry.Revision);
    Root->SetNumberField(TEXT("eventSequence"), State.MarketRegistry.NextEventSequence - 1);
    Root->SetStringField(TEXT("source"), TEXT("snapshot"));
    const FString Location = Network.Contains(Facility) ? Facility : State.LastTerminal;
    Root->SetStringField(TEXT("currentFacility"), Location);
    auto ToArray = [](const TArray<FString>& Values)
    {
        TArray<TSharedPtr<FJsonValue>> Result;
        for (const auto& Value : Values) Result.Add(MakeShared<FJsonValueString>(Value));
        return Result;
    };

    auto Vehicle = MakeShared<FJsonObject>();
    Vehicle->SetStringField(TEXT("name"), Vessel);
    Vehicle->SetNumberField(TEXT("balanceCents"), State.Balance);
    Vehicle->SetNumberField(TEXT("maxMassKg"), MaxKg);
    Vehicle->SetNumberField(TEXT("availableMassKg"), FMath::Max(0., MaxKg - LoadedKg()));
    Vehicle->SetNumberField(TEXT("maxVolumeM3"), MaxM3);
    Vehicle->SetNumberField(TEXT("availableVolumeM3"), FMath::Max(0., MaxM3 - LoadedM3()));
    Vehicle->SetArrayField(TEXT("equipment"), ToArray(Equipment));
    Vehicle->SetArrayField(TEXT("licenses"), ToArray(Licenses));
    Vehicle->SetArrayField(TEXT("modes"), ToArray({TEXT("SurfaceManualFlight"), TEXT("SurfaceQuantumFlight")}));
    Root->SetObjectField(TEXT("vehicle"), Vehicle);

    TArray<FString> FacilityIds;
    Network.GetKeys(FacilityIds);
    FacilityIds.Sort();
    TArray<TSharedPtr<FJsonValue>> Nodes, Offers, Events;
    for (const auto& Id : FacilityIds)
    {
        const auto& Node = Network.FindChecked(Id);
        auto Item = MakeShared<FJsonObject>();
        Item->SetStringField(TEXT("id"), Id);
        Item->SetStringField(TEXT("name"), Node.Name);
        Item->SetStringField(TEXT("type"), Node.Type == EFreightScale::Hub ? TEXT("Distribution") :
            Node.Type == EFreightScale::Medium ? TEXT("Processing") : TEXT("Extraction"));
        Item->SetStringField(TEXT("planet"), TEXT("Meridian"));
        Item->SetNumberField(TEXT("region"), Node.Region);
        Item->SetNumberField(TEXT("longitude"), FMath::RadiansToDegrees(FMath::Atan2(Node.Up.Y, Node.Up.X)));
        Item->SetNumberField(TEXT("latitude"), FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Node.Up.Z, -1., 1.))));
        Nodes.Add(MakeShared<FJsonValueObject>(Item));
    }
    for (const auto& Job : State.Contracts)
    {
        if (Job.Stage() != Stage::Available || (Job.OfferedUntil > 0. && State.WorldSeconds >= Job.OfferedUntil)) continue;
        const auto& T = Job.Terms;
        if (!Network.Contains(T.Origin) || !Network.Contains(T.Destination)) continue;
        auto Item = MakeShared<FJsonObject>();
        auto Num = [&](const TCHAR* Key, double Value) { Item->SetNumberField(Key, Value); };
        auto Str = [&](const TCHAR* Key, const FString& Value) { if (!Value.IsEmpty()) Item->SetStringField(Key, Value); };
        Str(TEXT("id"), T.Id); Str(TEXT("displayCode"), T.Id);
        Str(TEXT("cargoId"), T.CargoId); Str(TEXT("cargoName"), T.CargoName);
        if (const auto* Cargo = Array(*Config, TEXT("cargo")).FindByPredicate([&](const auto& Value) {
            const auto Row = Value->AsObject();
            return Row.IsValid() && String(*Row, TEXT("id")) == T.CargoId;
        }))
        {
            Str(TEXT("category"), String(*(*Cargo)->AsObject(), TEXT("category")));
            Num(TEXT("tier"), Number(*(*Cargo)->AsObject(), TEXT("tier"), 0.));
        }
        Str(TEXT("client"), Network.FindChecked(T.Destination).Name);
        Str(TEXT("origin"), T.Origin); Str(TEXT("destination"), T.Destination);
        Str(TEXT("pickup"), PointId(T.Origin, TEXT("PICKUP")));
        Str(TEXT("delivery"), PointId(T.Destination, TEXT("DELIVERY")));
        Str(TEXT("service"), T.Service); Str(TEXT("size"), T.ShipmentSize);
        Str(TEXT("marketReason"), T.MarketReason); Str(TEXT("status"), TEXT("available"));
        Num(TEXT("quantity"), T.Units); Num(TEXT("massKg"), T.MassKg); Num(TEXT("volumeM3"), T.VolumeM3);
        Num(TEXT("declaredCents"), T.DeclaredValue); Num(TEXT("rewardCents"), T.Reward);
        Num(TEXT("costCents"), T.ReferenceCost); Num(TEXT("netCents"), T.Reward - T.ReferenceCost);
        Num(TEXT("handlingCents"), T.Handling + T.MassCost); Num(TEXT("insuranceCents"), T.InsurancePremium);
        Num(TEXT("transportCents"), T.ReferenceCost - PickupCost(T));
        Num(TEXT("distanceKm"), T.PhysicalKm); Num(TEXT("durationMinutes"), T.ReferenceMinutes);
        Num(TEXT("contractVersion"), FMath::Max(1, T.ContractVersion)); Num(TEXT("quoteVersion"), T.ConfigurationVersion);
        Num(TEXT("difficulty"), T.Difficulty); Num(TEXT("deliveryAllowanceSeconds"), T.AllowedSeconds);
        if (T.EarliestSeconds > 0.) Num(TEXT("deliveryWindowStartsAfterSeconds"), T.EarliestSeconds);
        if (Job.OfferedUntil > 0.) Num(TEXT("expiresAt"), Job.OfferedUntil);
        if (T.CreatedAt > 0.) Num(TEXT("createdAt"), T.CreatedAt);
        if (Location == T.Origin) Num(TEXT("pickupDistanceKm"), 0.);
        else if (const auto* From = Network.Find(Location))
            Num(TEXT("pickupDistanceKm"), FreightCatalog::DistanceKm(From->Up, Network.FindChecked(T.Origin).Up));
        TArray<FString> Modes = T.TransportModes;
        if (Modes.IsEmpty())
        {
            Modes.Add(TEXT("SurfaceManualFlight"));
            if (T.QuantumEligible) Modes.Add(TEXT("SurfaceQuantumFlight"));
        }
        Item->SetArrayField(TEXT("modes"), ToArray(Modes));
        Item->SetArrayField(TEXT("marketCategories"), ToArray(T.MarketCategories));
        Item->SetArrayField(TEXT("tags"), ToArray(T.HandlingTags));
        Item->SetArrayField(TEXT("equipment"), ToArray(T.RequiredEquipment));
        Item->SetArrayField(TEXT("licenses"), ToArray(T.RequiredLicenses));
        TArray<TSharedPtr<FJsonValue>> Factors;
        for (double Factor : T.DifficultyFactors) Factors.Add(MakeShared<FJsonValueNumber>(Factor));
        Item->SetArrayField(TEXT("difficultyFactors"), MoveTemp(Factors));
        const auto Preview = PreviewAcceptance(MakeAcceptanceRequest(T.Id), T.Origin);
        auto ReasonsToArray = [&](const std::vector<FreightAcceptance::Reason>& Reasons)
        {
            TArray<FString> Labels;
            for (const auto Reason : Reasons) Labels.Add(UTF8_TO_TCHAR(FreightAcceptance::ReasonCode(Reason)));
            return ToArray(Labels);
        };
        Item->SetArrayField(TEXT("blocking"), ReasonsToArray(Preview.blocking));
        Item->SetArrayField(TEXT("warnings"), ReasonsToArray(Preview.warnings));
        Item->SetArrayField(TEXT("unknown"), ReasonsToArray(Preview.unknown));
        Item->SetNumberField(TEXT("upfrontCents"), Preview.upfrontCents);
        Item->SetNumberField(TEXT("pickupFeeCents"), PickupCost(T));
        Item->SetStringField(TEXT("insurancePlan"), T.Insurance);
        using FreightAcceptance::Status;
        Str(TEXT("eligibility"), Preview.status == Status::Eligible ? TEXT("compatible") :
            Preview.status == Status::EligibleWithWarnings ? TEXT("warning") :
            Preview.status == Status::Ineligible ? TEXT("incompatible") : TEXT("unknown"));
        Offers.Add(MakeShared<FJsonValueObject>(Item));
    }
    for (const auto& Event : State.MarketRegistry.Events)
    {
        auto Item = MakeShared<FJsonObject>();
        Item->SetNumberField(TEXT("sequence"), Event.Sequence);
        Item->SetNumberField(TEXT("time"), Event.WorldTime);
        Item->SetStringField(TEXT("id"), Event.ContractId);
        Item->SetStringField(TEXT("type"), Event.Kind);
        Item->SetStringField(TEXT("reason"), Event.Reason);
        Events.Add(MakeShared<FJsonValueObject>(Item));
    }
    Root->SetArrayField(TEXT("facilities"), MoveTemp(Nodes));
    Root->SetArrayField(TEXT("offers"), MoveTemp(Offers));
    Root->SetArrayField(TEXT("events"), MoveTemp(Events));
    return Root;
}

FString FContractRuntime::ExportMarketSnapshot(const FString& Facility) const
{
    const auto Snapshot = GetMarketSnapshot(Facility);
    if (!Snapshot.IsValid()) return {};
    FString Text;
    const auto Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
    if (!FJsonSerializer::Serialize(Snapshot, Writer)) return {};
    const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logistics"));
    IFileManager::Get().MakeDirectory(*Directory, true);
    const FString Path = FPaths::Combine(Directory, TEXT("market.json"));
    return FFileHelper::SaveStringToFile(Text, *Path) ? Path : FString();
}

bool FContractRuntime::ImportStarter()
{
    const auto& D = Section(*Config, TEXT("starter"));
    const FString Id = String(D, TEXT("id"));
    if (Find(Id)) return true;
    const auto* From = Network.Find(String(D, TEXT("origin")));
    const auto* To = Network.Find(String(D, TEXT("destination")));
    if (!From || !To) return false;
    FContractInstance Job;
    const double Km = FreightCatalog::DistanceKm(From->Up, To->Up);
    if (!LogisticsQuotes::Build(*Config, D, Km, Km >= ASurveyPawn::QuantumMinRangeKm, 1., Job.Terms)) return false;
    Job.Advance(Stage::Available);
    State.Contracts.Add(MoveTemp(Job));
    return true;
}

bool FContractRuntime::Eligible(const FDeliveryTerms& Terms) const
{
    for (const FString& Requirement : Terms.RequiredEquipment) if (!Equipment.Contains(Requirement)) return false;
    for (const FString& Requirement : Terms.RequiredLicenses) if (!Licenses.Contains(Requirement)) return false;
    return true;
}

void FContractRuntime::Restore(const FFreightEconomySave& Saved, const FLogisticsSaveData& Legacy)
{
    State = Saved;
    MarketReports.Reset();
    if (State.Schema == 2) State.Schema = 3;
    // Completed Phase II trips retain their original settlement treatment.
    // The legacy active leg closes under the rules it started with.

    if (State.Schema == 0 && Legacy.Schema == 1 && Legacy.Stage != EDeliveryStage::Available)
    {
        State.Schema = 3;
        State.OpeningBalance = Legacy.OpeningBalance;
        State.Balance = Legacy.Balance;
        State.Deliveries = Legacy.Deliveries;
        State.Reputation = Legacy.Reputation;
        State.WorldSeconds = Legacy.ElapsedSeconds;
        State.Ledger = Legacy.Ledger;
        auto& Job = State.Contracts.AddDefaulted_GetRef();
        Job.Terms = Legacy.Terms;
        Job.Legacy = true;
        Job.PartialDelivery = false;
        for (Stage Next : {Stage::Available, Stage::Accepted, Stage::Reserved}) Job.Advance(Next);
        auto& Package = Job.Cargo.AddDefaulted_GetRef();
        Package.Id = Job.Terms.Id + TEXT("/CARGO/01");
        Package.Holder = PointId(Job.Terms.Origin, TEXT("PICKUP"));
        Package.Units = Job.Terms.Units;
        if (Legacy.Stage != EDeliveryStage::Accepted)
        {
            Package.Holder = Legacy.CargoHolder;
            Package.Custody = Legacy.Transfers;
            Job.FirstPickupAt = Job.LastPickupAt = Legacy.Transfers[0].ElapsedSeconds;
            Job.PickupPaid = true;
            Job.Advance(Stage::PickedUp);
            Job.Advance(Stage::InTransit);
            Job.OperatingSeconds = Legacy.FlightSeconds;
            Job.ManualKm = Legacy.ManualKm;
            Job.LocalJumps = Legacy.LocalJumps;
            Job.InterplanetaryJumps = Legacy.InterplanetaryJumps;
            if (Legacy.Stage == EDeliveryStage::Settled)
            {
                Job.LastHandoverAt = Job.ClosedAt = Legacy.ElapsedSeconds;
                Job.AllocatedCost = Legacy.ActualTripCost;
                Job.LateDeduction = Legacy.DelayDeduction;
                Job.Advance(Stage::Delivered);
                Job.Advance(Stage::Inspected);
                Job.Advance(Legacy.Deliveries > 0 ? Stage::Settled : Stage::Failed);
            }
            else
            {
                // Attribute the already flown leg once when the restored vessel next lands.
                auto& Trip = State.ActiveTrip;
                Trip.Id = 1;
                Trip.Vehicle = Package.Holder;
                Trip.Origin = Job.Terms.Origin;
                Trip.Departure = Job.FirstPickupAt;
                Trip.OperatingSeconds = Legacy.FlightSeconds;
                Trip.ManualKm = Legacy.ManualKm;
                Trip.LocalJumps = Legacy.LocalJumps;
                Trip.InterplanetaryJumps = Legacy.InterplanetaryJumps;
                Trip.BaseRate = Job.Terms.BaseRate; Trip.TimeRate = Job.Terms.TimeRate;
                Trip.DistanceRate = Job.Terms.ManualDistanceRate; Trip.LocalRate = Job.Terms.LocalJumpRate;
                Trip.InterplanetaryRate = Job.Terms.InterplanetaryJumpRate;
                Trip.VehicleRate = Job.Terms.VehicleRate;
                auto& Share = Trip.Shares.AddDefaulted_GetRef();
                Share.ContractId = Job.Terms.Id;
                Share.CargoIds.Add(Package.Id);
                Share.Weight = Job.Terms.ChargeableKg;
            }
        }
        if (Job.Active()) State.Tracked = Job.Terms.Id;
    }
    // Read the catalog and ship configuration again after restoring another checkpoint.
    Config.Reset();
}

void FContractRuntime::OpenMarket(const FString& Node, bool Parked)
{
    if (!Config.IsValid() || !Network.Contains(Node)) return;
    if (Parked)
    {
        if (State.ActiveTrip.Id != 0) CloseTrip(Node);
        if (!State.Trips.IsEmpty() && State.Trips.Last().Destination.IsEmpty())
        {
            auto& Latest = State.Trips.Last();
            Latest.Destination = Node;
            const auto* Previous = State.Trips.Num() > 1 ? &State.Trips[State.Trips.Num() - 2] : nullptr;
            if (Previous && Latest.Shares.IsEmpty() && Previous->Shares.Num() > 0 && !Latest.Origin.IsEmpty() &&
                Previous->Destination == Latest.Origin && Previous->Origin == Node &&
                (Latest.Purpose == ETransportPurpose::PersonalTravel || Latest.Purpose == ETransportPurpose::EmptyRepositioning))
                Latest.Purpose = ETransportPurpose::EmptyReturn;
        }
        State.LastTerminal = Node;
    }
    State.MarketRegistry.VisitedOrigins.Add(Node);
    ReviewMarket(Node);
}

void FContractRuntime::NotifyMarketChange(const FString& Node)
{
    NotifyMarketChange(State, Node);
}

void FContractRuntime::NotifyMarketChange(FFreightEconomySave& Target, const FString& Node) const
{
    const auto* Changed = Network.Find(Node);
    if (!Changed) return;
    auto& Registry = Target.MarketRegistry;
    if (Registry.Revision < MAX_int32) ++Registry.Revision;
    for (const auto& Origin : Registry.VisitedOrigins)
        if (const auto* Site = Network.Find(Origin); Site && Site->Region == Changed->Region)
            Registry.DirtyOrigins.Add(Origin);
}

void FContractRuntime::RecordMarketEvent(const FString& ContractId, const TCHAR* Kind, const TCHAR* Reason)
{
    RecordMarketEvent(State, ContractId, Kind, Reason);
}

void FContractRuntime::RecordMarketEvent(FFreightEconomySave& Target, const FString& ContractId, const TCHAR* Kind, const TCHAR* Reason)
{
    auto& Registry = Target.MarketRegistry;
    if (Registry.NextEventSequence == MAX_int64) return;
    if (Registry.Events.Num() == 128) Registry.Events.RemoveAt(0);
    auto& Event = Registry.Events.AddDefaulted_GetRef();
    Event.Sequence = Registry.NextEventSequence++;
    Event.ContractId = ContractId;
    Event.Kind = Kind;
    Event.Reason = Reason;
    Event.WorldTime = Target.WorldSeconds;
}

void FContractRuntime::ReconcileListings()
{
    // Published offers hold listing budgets only. Earlier listings keep
    // priority when stock or unmet demand shrinks. Accepted jobs keep terms.
    TMap<FString, int32> ListedStock;
    TMap<FString, int32> ListedDemand;
    TSet<FString> ChangedRegions;
    for (auto& Job : State.Contracts)
    {
        if (Job.Stage() != Stage::Available) continue;
        const auto& Terms = Job.Terms;
        const FString StockId = StockKey(Terms);
        const FString DemandId = Terms.Destination + TEXT("/") + Terms.CargoId;
        if (Job.OfferedUntil == 0.)
        {
            ListedStock.FindOrAdd(StockId) += Terms.Units;
            ListedDemand.FindOrAdd(DemandId) += Terms.Units;
            continue;
        }
        FLogisticsRoute Route;
        const bool FitsStock = State.Stock.FindRef(StockId) - ListedStock.FindRef(StockId) >= Terms.Units;
        const bool FitsDemand = DemandGap(Terms.Destination, Terms.CargoId, false) - ListedDemand.FindRef(DemandId) >= Terms.Units;
        if (Job.OfferedUntil <= State.WorldSeconds || !FitsStock || !FitsDemand ||
            (!EstimateRoute(Terms.Origin, Terms.Destination, ELogisticsTransportMode::SurfaceQuantumFlight, Route) &&
             !EstimateRoute(Terms.Origin, Terms.Destination, ELogisticsTransportMode::SurfaceManualFlight, Route)))
        {
            Job.Advance(Stage::Expired);
            const bool TimedOut = Job.OfferedUntil <= State.WorldSeconds;
            RecordMarketEvent(Terms.Id, TimedOut ? TEXT("expired") : TEXT("withdrawn"),
                TimedOut ? TEXT("offerWindowClosed") : TEXT("worldConditionsChanged"));
            ChangedRegions.Add(Terms.Origin);
            continue;
        }
        ListedStock.FindOrAdd(StockId) += Terms.Units;
        ListedDemand.FindOrAdd(DemandId) += Terms.Units;
    }
    State.Contracts.RemoveAll([](const auto& Job) { return Job.Stage() == Stage::Expired; });
    auto Changed = ChangedRegions.Array();
    Changed.Sort();
    for (const auto& Origin : Changed) NotifyMarketChange(Origin);
}

void FContractRuntime::ReviewMarket(const FString& Node, bool ListingsReconciled)
{
    const double Refresh = FMath::Max(1., Number(Section(*Config, TEXT("market")), TEXT("refreshSeconds"), 600.));
    const int32 Epoch = FMath::FloorToInt(State.WorldSeconds / Refresh);
    State.StockEpoch = FMath::Max(Epoch, State.StockEpoch);
    auto& Registry = State.MarketRegistry;
    const auto* Seen = State.GeneratedEpochs.Find(Node);
    const bool Dirty = Registry.DirtyOrigins.Contains(Node);
    if (!LogisticsMarket::NeedsMarketReview(Seen ? *Seen : -1, Epoch, Dirty)) return;
    if (!ListingsReconciled) ReconcileListings();
    Registry.DirtyOrigins.Remove(Node);
    State.GeneratedEpochs.Add(Node, Epoch);
    RunMarket(Node, Epoch);
}

void FContractRuntime::ReviewVisitedMarkets()
{
    auto& Registry = State.MarketRegistry;
    if (State.WorldSeconds < Registry.NextReviewAt) return;
    const double Interval = FMath::Clamp(Number(Section(*Config, TEXT("market")), TEXT("eventReviewSeconds"), 2.), .1, 60.);
    Registry.NextReviewAt = State.WorldSeconds + Interval;
    auto Origins = Registry.VisitedOrigins.Array();
    Origins.Sort();
    const double Refresh = FMath::Max(1., Number(Section(*Config, TEXT("market")), TEXT("refreshSeconds"), 600.));
    const int32 Epoch = FMath::FloorToInt(State.WorldSeconds / Refresh);
    const bool Work = Origins.ContainsByPredicate([&](const auto& Origin) {
        const auto* Seen = State.GeneratedEpochs.Find(Origin);
        return Network.Contains(Origin) &&
            LogisticsMarket::NeedsMarketReview(Seen ? *Seen : -1, Epoch, Registry.DirtyOrigins.Contains(Origin));
    });
    const bool Expiring = State.Contracts.ContainsByPredicate([&](const auto& Job) {
        return Job.Stage() == Stage::Available && Job.OfferedUntil > 0. && Job.OfferedUntil <= State.WorldSeconds;
    });
    if (!Work && !Expiring) return;
    ReconcileListings();
    for (const auto& Origin : Origins)
        if (Network.Contains(Origin)) ReviewMarket(Origin, true);
}

bool FContractRuntime::PublishMarketOffer(FQuotedMarketCandidate Candidate)
{
    auto& Terms = Candidate.Terms;
    if (!Terms.Valid() || Candidate.OfferExpiresAt <= State.WorldSeconds ||
        !Network.Contains(Terms.Origin) || !Network.Contains(Terms.Destination))
        return false;
    Terms.PlanningId = Terms.Id;
    do
    {
        if (!LogisticsMarket::AllocatePublishedSerial(State.MarketRegistry.NextOfferSerial, Terms.PublishedSerial))
            return false;
        Terms.Id = PublishedId(Terms.PublishedSerial);
    } while (Find(Terms.Id));

    FContractInstance Offer;
    Offer.Terms = MoveTemp(Terms);
    Offer.OfferedUntil = Candidate.OfferExpiresAt;
    Offer.PartialDelivery = Candidate.PartialDelivery;
    if (!Offer.Advance(Stage::Available)) return false;
    RecordMarketEvent(Offer.Terms.Id, TEXT("published"), TEXT("newOffer"));
    State.Contracts.Add(MoveTemp(Offer));
    return true;
}

void FContractRuntime::RunMarket(const FString& Node, int32 Epoch)
{
    const auto& Market = Section(*Config, TEXT("market"));
    auto& Report = MarketReports.Add(Node);
    Report.Reason = TEXT("noFeasibleRoute");
    const auto& From = Network.FindChecked(Node);
    TArray<FString> Destinations;
    for (const auto& Entry : Network)
        if (Entry.Key != Node && Entry.Value.Region == From.Region) Destinations.Add(Entry.Key);
    Destinations.Sort();
    if (Destinations.IsEmpty()) return;
    LogisticsMarket::Snapshot Snapshot;
    Snapshot.Seed = static_cast<uint32>(State.MarketSeed);
    Snapshot.MarketEpoch = Epoch;
    Snapshot.Now = State.WorldSeconds;
    Snapshot.OfferLimit = static_cast<int32>(Number(Market, TEXT("offersPerNode"), 8., 50.));
    for (const auto& Job : State.Contracts)
        if (Job.Stage() == Stage::Available && Job.Terms.Origin == Node && Job.OfferedUntil > State.WorldSeconds)
            --Snapshot.OfferLimit;
    if (Snapshot.OfferLimit <= 0)
    {
        Report.Reason = TEXT("boardFull");
        return;
    }
    const auto& Fleet = Section(Market, TEXT("referenceFleet"));
    const auto& BaseShip = Section(*Config, TEXT("ship"));
    const double ReferenceKg = Number(Fleet, TEXT("massKg"), Number(BaseShip, TEXT("massKg"), 0.));
    const double ReferenceM3 = Number(Fleet, TEXT("volumeM3"), Number(BaseShip, TEXT("volumeM3"), 0.));
    if (ReferenceKg <= 0. || ReferenceM3 <= 0.)
    {
        Report.Reason = TEXT("invalidConfiguration");
        return;
    }
    const auto ReferenceEquipment = Strings(Fleet, TEXT("equipment"));
    const auto ReferenceLicenses = Strings(Fleet, TEXT("licenses"));
    Snapshot.MaxShipmentUnits = static_cast<int32>(Number(Market, TEXT("maxUnits"), 4., 50.));
    const auto& TierWeights = Array(*Config, TEXT("tierWeight"));
    if (TierWeights.Num() == 5)
        for (int32 I = 0; I < 5; ++I)
            Snapshot.TierWeights[I] = FMath::FloorToInt(FMath::Clamp(TierWeights[I]->AsNumber(), 0., 10000.));
    const auto& SizeLimits = Array(Market, TEXT("shipmentSizeLimitsKg"));
    if (SizeLimits.Num() == 5)
        for (int32 I = 0; I < 5; ++I) Snapshot.SizeLimitsKg[I] = SizeLimits[I]->AsNumber();

    struct FMarketCargo
    {
        TSharedPtr<FJsonObject> Definition;
        FString Id;
        int32 Tier = 0;
        std::size_t Stock = 0;
    };
    TArray<FMarketCargo> AvailableCargo;
    TMap<FString, int32> ListedByCargo;
    for (const auto& Job : State.Contracts)
        if (Job.Stage() == Stage::Available && Job.Terms.Origin == Node &&
            (Job.OfferedUntil == 0. || Job.OfferedUntil > State.WorldSeconds))
            ListedByCargo.FindOrAdd(Job.Terms.CargoId) += Job.Terms.Units;
    TSet<FString> IncludedCargo;
    for (const auto& Value : Array(*Config, TEXT("cargo")))
    {
        const auto Cargo = Value->AsObject();
        if (!Cargo.IsValid()) continue;
        const auto Id = String(*Cargo, TEXT("id"));
        const int32 Tier = static_cast<int32>(Number(*Cargo, TEXT("tier"), 0., 5.));
        const int32 Stock = State.Stock.FindRef(Node + TEXT("/") + Id);
        const int32 Listed = ListedByCargo.FindRef(Id);
        if (Id.IsEmpty() || Tier < 1 || IncludedCargo.Contains(Id)) continue;
        AvailableCargo.Add({Cargo, Id, Tier, Snapshot.Stocks.size()});
        IncludedCargo.Add(Id);
        Snapshot.Stocks.push_back({TCHAR_TO_UTF8(*Node), TCHAR_TO_UTF8(*Id), Stock, Listed});
    }

    struct FMarketLane
    {
        FLogisticsRoute Route;
        const FMarketCargo* Cargo = nullptr;
    };
    TArray<FMarketLane> Lanes;
    for (const auto& Destination : Destinations)
    {
        const auto& To = Network.FindChecked(Destination);
        FLogisticsRoute Route;
        const bool Reachable = EstimateRoute(Node, Destination, ELogisticsTransportMode::SurfaceQuantumFlight, Route) ||
            EstimateRoute(Node, Destination, ELogisticsTransportMode::SurfaceManualFlight, Route);
        std::vector<LogisticsMarket::ServiceChoice> Services;
        for (const auto& ServiceValue : Array(*Config, TEXT("services")))
        {
            const auto Service = ServiceValue->AsObject();
            if (!Service.IsValid()) continue;
            const auto Id = String(*Service, TEXT("id"));
            const int32 Weight = static_cast<int32>(Number(*Service, TEXT("weight"), 0., 10000.));
            if (Weight > 0 && From.Services.Contains(Id) && To.Services.Contains(Id))
                Services.push_back({TCHAR_TO_UTF8(*Id), Weight});
        }
        for (const auto& Candidate : AvailableCargo)
        {
            const auto& Cargo = *Candidate.Definition;
            const auto& Id = Candidate.Id;
            const int32 Requested = DemandRequested(Destination, Id);
            if (Requested <= 0) continue;
            const int32 Reserved = CommittedDemand(Destination, Id, false);
            const int32 Offered = CommittedDemand(Destination, Id, true);
            if (Requested - Reserved - Offered <= 0) continue;
            const auto& Profile = IndustryProfile(To);
            const double Target = Number(Section(Profile, TEXT("targets")), *Id, 1.);
            LogisticsMarket::TransportDemand Demand;
            const FString DemandId = TEXT("stock/") + Destination + TEXT("/") + Id;
            Demand.Id = TCHAR_TO_UTF8(*DemandId);
            Demand.Cargo = TCHAR_TO_UTF8(*Id);
            Demand.Destination = TCHAR_TO_UTF8(*Destination);
            Demand.Requested = Requested;
            Demand.Reserved = Reserved;
            Demand.Offered = Offered;
            Demand.Priority = FMath::RoundToInt(FMath::Clamp(Requested / FMath::Max(1., Target), 0., 1.) * 100.);
            Demand.WorldStateVersion = static_cast<uint32>(State.MarketRegistry.Revision);
            LogisticsMarket::Lane Lane;
            Lane.Demand = Snapshot.Demands.size();
            Lane.Stock = Candidate.Stock;
            Lane.UnitKg = Number(Cargo, TEXT("massKg"), 0.);
            Lane.UnitM3 = Number(Cargo, TEXT("volumeM3"), 0.);
            Lane.VehicleKg = ReferenceKg;
            Lane.VehicleM3 = ReferenceM3;
            Lane.DurationSeconds = Route.TravelSeconds + Route.HandlingSeconds;
            Lane.Tier = Candidate.Tier;
            Lane.PackageUnits = static_cast<int32>(Number(Cargo, TEXT("packageMultiple"), 1., 1000.));
            Lane.MaxUnits = static_cast<int32>(Number(Cargo, TEXT("maxShipmentUnits"), Snapshot.MaxShipmentUnits, 1000.));
            Lane.Feasible = Reachable;
            Lane.Services = Services;
            for (const auto& Requirement : Strings(Cargo, TEXT("requiredEquipment")))
                if (!ReferenceEquipment.Contains(Requirement)) Lane.Services.clear();
            for (const auto& Requirement : Strings(Cargo, TEXT("requiredLicenses")))
                if (!ReferenceLicenses.Contains(Requirement)) Lane.Services.clear();
            Lanes.Add({Route, &Candidate});
            Snapshot.Demands.push_back(MoveTemp(Demand));
            Snapshot.Lanes.push_back(MoveTemp(Lane));
        }
    }
    const auto Generation = LogisticsMarket::GenerateDetailed(Snapshot);
    Report.Reason = UTF8_TO_TCHAR(LogisticsMarket::ReasonName(Generation.Reason));
    Report.DemandsWithWork = Generation.DemandsWithWork;
    Report.StockBlocked = Generation.StockBlocked;
    Report.RouteBlocked = Generation.RouteBlocked;
    Report.ServiceBlocked = Generation.ServiceBlocked;
    Report.CapacityBlocked = Generation.CapacityBlocked;
    const auto& Plans = Generation.Plans;
    if (Plans.empty()) return;
    FJsonObject QuoteConfig(*Config);
    auto ShipProfile = MakeShared<FJsonObject>(Section(*Config, TEXT("ship")));
    const auto Encode = [](const TArray<FString>& Items)
    {
        TArray<TSharedPtr<FJsonValue>> Values;
        for (const auto& Item : Items) Values.Add(MakeShared<FJsonValueString>(Item));
        return Values;
    };
    ShipProfile->SetArrayField(TEXT("equipment"), Encode(ReferenceEquipment));
    ShipProfile->SetArrayField(TEXT("licenses"), Encode(ReferenceLicenses));
    ShipProfile->SetNumberField(TEXT("massKg"), ReferenceKg);
    ShipProfile->SetNumberField(TEXT("volumeM3"), ReferenceM3);
    QuoteConfig.SetObjectField(TEXT("ship"), ShipProfile);
    const auto& Pricing = Section(*Config, TEXT("pricing"));
    const auto& Cost = Section(*Config, TEXT("cost"));
    auto NodeFee = [&](EFreightScale Scale)
    {
        return Scale == EFreightScale::Hub ? Number(Cost, TEXT("hub"), 15.) : Number(Cost, TEXT("ordinary"), 5.);
    };
    static const TCHAR* Sizes[] = {TEXT("XS"), TEXT("S"), TEXT("M"), TEXT("L"), TEXT("XL"), TEXT("XXL")};
    for (const auto& Plan : Plans)
    {
        const auto& Pick = Lanes[static_cast<int32>(Plan.LaneIndex)];
        const auto& Route = Pick.Route;
        const FString& Destination = Route.Destination;
        const auto& To = Network.FindChecked(Destination);
        const auto& Cargo = *Pick.Cargo->Definition;
        const FString& CargoId = Pick.Cargo->Id;
        const auto& Demand = Snapshot.Demands[Snapshot.Lanes[Plan.LaneIndex].Demand];
        const int32 Supply = Plan.OriginBefore;
        const int32 Units = Plan.Quantity;
        const double Km = Route.PhysicalKm;
        FJsonObject Definition;
        Definition.SetStringField(TEXT("id"), FString(UTF8_TO_TCHAR(Plan.Id.c_str())));
        Definition.SetStringField(TEXT("title"), String(Cargo, TEXT("name")) + TEXT(" freight"));
        Definition.SetStringField(TEXT("origin"), Node);
        Definition.SetStringField(TEXT("destination"), Destination);
        Definition.SetStringField(TEXT("cargo"), CargoId);
        Definition.SetStringField(TEXT("service"), FString(UTF8_TO_TCHAR(Plan.Service.c_str())));
        Definition.SetStringField(TEXT("insurance"), TEXT("Standard"));
        Definition.SetNumberField(TEXT("units"), Units);
        Definition.SetNumberField(TEXT("difficulty"), 1);
        const double MarketMin = Number(Pricing, TEXT("marketMin"), .85, 10.);
        const double MarketMax = Number(Pricing, TEXT("marketMax"), 1.5, 10.);
        const auto& Rules = Section(*Config, TEXT("industry"));
        const double Target = Number(Section(IndustryProfile(To), TEXT("targets")), *CargoId, 1.);
        const double Need = Plan.OutstandingBefore;
        const double Shortage = Need / FMath::Max(1., Target);
        const double Backlog = 1. - FMath::Clamp(Units / FMath::Max(1., Need), 0., 1.);
        const double CapacityPressure = 1. - FMath::Clamp(Supply / FMath::Max(1., Need), 0., 1.);
        const double Multiplier = FMath::Clamp(1. + Number(Rules, TEXT("shortageWeight"), .35) * Shortage +
            Number(Rules, TEXT("backlogWeight"), .12) * Backlog + Number(Rules, TEXT("capacityWeight"), .12) * CapacityPressure,
            MarketMin, FMath::Max(MarketMin, MarketMax));
        FQuotedMarketCandidate Job;
        if (!LogisticsQuotes::Build(QuoteConfig, Definition, Km, Route.QuantumEligible,
            Multiplier, Job.Terms, NodeFee(From.Type) + NodeFee(To.Type)))
        {
            ++Report.QuoteRejected;
            continue;
        }
        const auto& Difficulty = Section(*Config, TEXT("difficulty"));
        const double ExposureScale = Number(Section(*Config, TEXT("route")), TEXT("exposureScaleCR"), 5000.);
        const auto& T = Job.Terms;
        const double Limits[5] = {
            .45 * FMath::Clamp(FMath::Max(From.TerrainGrade, To.TerrainGrade) / 5., 0., 1.) +
                .30 * FMath::Clamp(1. - FMath::Min(From.ApproachMargin, To.ApproachMargin) / 5., 0., 1.) +
                .25 * FMath::Clamp(Route.ManualKm / 35., 0., 1.),
            FMath::Clamp(T.ReferenceMinutes * 60. / T.AllowedSeconds, 0., 1.),
            FMath::Clamp((T.Handling + T.InsurancePremium + T.MassCost + T.LiabilityCap) /
                FMath::Max(100., ExposureScale * 100.), 0., 1.),
            FMath::Clamp(.2 + .12 * (T.RequiredEquipment.Num() + T.RequiredLicenses.Num()) +
                (T.Service == TEXT("Scheduled") ? .25 : 0.), 0., 1.),
            .5 * FMath::Clamp(FMath::Max(T.MassKg / ReferenceKg, T.VolumeM3 / ReferenceM3), 0., 1.) +
                .5 * Number(Cargo, TEXT("fragility"), .1, 1.)
        };
        double Weights[5] = {.30, .25, .20, .15, .10};
        double Thresholds[4] = {20., 40., 60., 80.};
        const auto& ConfigWeights = Array(Difficulty, TEXT("weights"));
        const auto& ConfigThresholds = Array(Difficulty, TEXT("thresholds"));
        if (ConfigWeights.Num() == 5)
            for (int32 I = 0; I < 5; ++I) Weights[I] = FMath::Clamp(ConfigWeights[I]->AsNumber(), 0., 1.);
        if (ConfigThresholds.Num() == 4)
            for (int32 I = 0; I < 4; ++I) Thresholds[I] = FMath::Clamp(ConfigThresholds[I]->AsNumber(), I ? Thresholds[I-1] : 0., 100.);
        const double Score = LogisticsEconomy::DifficultyScore(Limits, Weights);
        Definition.SetNumberField(TEXT("difficulty"), LogisticsEconomy::DifficultyTier(Score, Thresholds));
        if (!LogisticsQuotes::Build(QuoteConfig, Definition, Km, Route.QuantumEligible,
            Multiplier, Job.Terms, NodeFee(From.Type) + NodeFee(To.Type)))
        {
            ++Report.QuoteRejected;
            continue;
        }
        Job.Terms.DifficultyScore = Score;
        Job.Terms.DifficultyFactors.Append(Limits, UE_ARRAY_COUNT(Limits));
        Job.Terms.MarketReason = FString::Printf(TEXT("%s needs %d more units of %s."), *To.Name,
            static_cast<int32>(Need), *Job.Terms.CargoName);
        Job.Terms.ContractSchemaVersion = 1;
        Job.Terms.ContractVersion = 1;
        Job.Terms.DemandId = UTF8_TO_TCHAR(Demand.Id.c_str());
        Job.Terms.DemandSource = TEXT("InventoryResupply");
        Job.Terms.ClientId = Destination;
        Job.Terms.PickupPointId = PointId(Node, TEXT("PICKUP"));
        Job.Terms.DeliveryPointId = PointId(Destination, TEXT("DELIVERY"));
        Job.Terms.ShipmentSize = Sizes[Plan.SizeIndex];
        Job.Terms.CreatedAt = State.WorldSeconds;
        Job.Terms.DemandWorldVersion = static_cast<int32>(Demand.WorldStateVersion);
        Job.Terms.HandlingTags = Strings(Cargo, TEXT("tags"));
        Job.Terms.TransportModes.Add(TEXT("SurfaceManualFlight"));
        if (Route.QuantumEligible) Job.Terms.TransportModes.Add(TEXT("SurfaceQuantumFlight"));
        Job.Terms.MarketCategories.Add(Km <= Number(Market, TEXT("localDeliveryKm"), 50.) ?
            TEXT("LocalDelivery") : TEXT("RegionalFreight"));
        const FString Category = String(Cargo, TEXT("category"));
        if (Category == TEXT("Postal")) Job.Terms.MarketCategories.Add(TEXT("CourierServices"));
        if (Category == TEXT("Industrial materials") || Category == TEXT("Mechanical") || Category == TEXT("Infrastructure"))
            Job.Terms.MarketCategories.Add(TEXT("IndustrialFreight"));
        if (!Job.Terms.HandlingTags.IsEmpty() || !Job.Terms.RequiredEquipment.IsEmpty() || !Job.Terms.RequiredLicenses.IsEmpty())
            Job.Terms.MarketCategories.Add(TEXT("SpecializedFreight"));
        if (Job.Terms.Service == TEXT("Dedicated") || Job.Terms.Service == TEXT("Scheduled"))
            Job.Terms.MarketCategories.Add(TEXT("ContractedServices"));
        Job.OfferExpiresAt = State.WorldSeconds + FMath::Max(1., Number(Market, TEXT("offerLifetimeSeconds"), 720.));
        Job.PartialDelivery = Job.Terms.Service != TEXT("Dedicated") && Job.Terms.Service != TEXT("Critical");
        if (PublishMarketOffer(MoveTemp(Job))) ++Report.Published;
        else ++Report.QuoteRejected;
    }
    if (!Report.Published && Report.QuoteRejected) Report.Reason = TEXT("quoteRejected");
}

FFreightAcceptanceRequest FContractRuntime::MakeAcceptanceRequest(const FString& ContractId) const
{
    FFreightAcceptanceRequest Request;
    Request.IdempotencyKey = Request.RequestId = TEXT("Terminal/") + ContractId;
    Request.ContractId = ContractId;
    Request.VehicleId = Vessel;
    if (const auto* Job = Find(ContractId))
    {
        Request.ExpectedContractVersion = FMath::Max(1, Job->Terms.ContractVersion);
        Request.ExpectedQuoteVersion = Job->Terms.ConfigurationVersion;
    }
    return Request;
}

FreightAcceptance::EligibilityResult FContractRuntime::PreviewAcceptance(
    const FFreightAcceptanceRequest& Request, const FString& Node) const
{
    using namespace FreightAcceptance;
    EligibilityInput Input;
    Input.now = State.WorldSeconds;
    const auto* Job = Find(Request.ContractId);
    const FMarketFeedEvent* LastEvent = nullptr;
    for (int32 I = State.MarketRegistry.Events.Num() - 1; I >= 0; --I)
        if (State.MarketRegistry.Events[I].ContractId == Request.ContractId)
        {
            LastEvent = &State.MarketRegistry.Events[I];
            break;
        }
    if (!Job)
    {
        if (LastEvent && LastEvent->Kind == TEXT("withdrawn")) Input.offer = OfferState::Withdrawn;
        else if (LastEvent && LastEvent->Kind == TEXT("expired")) Input.offer = OfferState::Expired;
        return EvaluateEligibility(Input);
    }

    const auto& T = Job->Terms;
    Input.offer = Job->Stage() == Stage::Available ? OfferState::Available :
        Job->Stage() == Stage::Expired ? OfferState::Expired : OfferState::Assigned;
    if (Input.offer == OfferState::Expired && LastEvent && LastEvent->Kind == TEXT("withdrawn"))
        Input.offer = OfferState::Withdrawn;
    Input.offerExpiresAt = Job->OfferedUntil;
    Input.contractVersion = FMath::Max(1, T.ContractVersion);
    Input.quoteVersion = T.ConfigurationVersion;
    Input.expectedContractVersion = Request.ExpectedContractVersion;
    Input.expectedQuoteVersion = Request.ExpectedQuoteVersion;
    Input.carrierProfileVersion = State.Reputation;
    Input.vehicleProfileVersion = State.Purchases.Num();
    Input.validCarrier = Request.CarrierId == TEXT("player");
    Input.validVehicle = !Vessel.IsEmpty() && Request.VehicleId == Vessel;
    Input.equipment = !T.RequiredEquipment.ContainsByPredicate([&](const FString& Id) { return !Equipment.Contains(Id); });
    Input.licenses = !T.RequiredLicenses.ContainsByPredicate([&](const FString& Id) { return !Licenses.Contains(Id); });
    Input.insurance = Request.InsurancePlan.IsEmpty() || Request.InsurancePlan == T.Insurance;
    Input.career = Job->OfferedUntil <= 0. || (Config.IsValid() &&
        State.Reputation >= Number(Section(*Config, TEXT("market")), TEXT("minimumReputation"), 0.));
    Input.facilities = Node == T.Origin && PointsById.Contains(PointId(T.Origin, TEXT("PICKUP"))) &&
        PointsById.Contains(PointId(T.Destination, TEXT("DELIVERY")));
    Input.inventory = State.Stock.FindRef(StockKey(T));
    Input.demand = Job->OfferedUntil > 0. && Config.IsValid() ? DemandGap(T.Destination, T.CargoId, false) : T.Units;
    Input.units = T.Units;
    Input.partial = Job->PartialDelivery;
    Input.massKg = T.MassKg;
    Input.volumeM3 = T.VolumeM3;
    Input.maxKg = MaxKg;
    Input.maxM3 = MaxM3;
    Input.walletCents = State.Balance;
    Input.estimatedCostCents = T.ReferenceCost;
    Input.rewardCents = T.Reward;
    Input.futurePaymentCents = PickupCost(T);

    const bool Manual = T.TransportModes.IsEmpty() || T.TransportModes.Contains(TEXT("SurfaceManualFlight"));
    const bool Quantum = (T.TransportModes.IsEmpty() && T.QuantumEligible) ||
        T.TransportModes.Contains(TEXT("SurfaceQuantumFlight"));
    Input.transportMode = Manual || Quantum;
    FLogisticsRoute Route;
    const bool Reachable = (Quantum && EstimateRoute(T.Origin, T.Destination, ELogisticsTransportMode::SurfaceQuantumFlight, Route)) ||
        (Manual && EstimateRoute(T.Origin, T.Destination, ELogisticsTransportMode::SurfaceManualFlight, Route));
    Input.route = Reachable ? Check::Pass : Check::Fail;
    if (Reachable)
    {
        Input.secondsToDeliver = Route.TravelSeconds + Route.HandlingSeconds;
        Input.deliveryDeadline = T.AllowedSeconds > 0. ? State.WorldSeconds + T.AllowedSeconds : 0.;
        Input.scheduledDeliveryStart = T.EarliestSeconds > 0. ? State.WorldSeconds + T.EarliestSeconds : 0.;
    }
    auto Result = EvaluateEligibility(Input);
    // Reservations do not reserve a flight leg or share payload with another job.
    // The carrier can clear the hold before collecting. Actual custody enforces
    // the loaded mass and volume at the existing Collect entry point.
    if (Result.CanAccept() && ((T.MassKg > FMath::Max(0., MaxKg - LoadedKg())) ||
        (T.VolumeM3 > FMath::Max(0., MaxM3 - LoadedM3()))))
    {
        if (std::find(Result.warnings.begin(), Result.warnings.end(), Reason::EstimatedCapacityNearLimit) == Result.warnings.end())
            Result.warnings.push_back(Reason::EstimatedCapacityNearLimit);
        Result.status = Status::EligibleWithWarnings;
    }
    return Result;
}

const FFreightAcceptanceRecord* FContractRuntime::GetAssignmentResult(const FString& IdempotencyKey) const
{
    return State.AcceptanceRecords.FindByPredicate([&](const auto& Entry) { return Entry.Key == IdempotencyKey; });
}

FFreightAcceptanceResult FContractRuntime::SubmitAcceptanceRequest(const FFreightAcceptanceRequest& Request,
    const FString& Node, FreightAcceptance::Checkpoint Failure)
{
    using namespace FreightAcceptance;
    check(IsInGameThread());
    FFreightAcceptanceResult Result;
    if (Request.RequestId.IsEmpty() || Request.RequestId.Len() > 160 || Request.IdempotencyKey.IsEmpty() ||
        Request.IdempotencyKey.Len() > 160 || Request.ContractId.IsEmpty() || !Config.IsValid())
    {
        Result.Message = TEXT("Invalid acceptance request.");
        return Result;
    }
    const auto ReportReceipt = [&](const FFreightAcceptanceRecord& Entry, EFreightAcceptanceOutcome Outcome)
    {
        Result.Outcome = Outcome;
        Result.AcceptedContractId = Entry.ContractId;
        Result.AssignmentId = Entry.AssignmentId;
        Result.Message = Outcome == EFreightAcceptanceOutcome::Replayed ?
            TEXT("Acceptance already recorded: ") + Entry.ContractId :
            TEXT("Accepted: ") + Entry.ContractId + TEXT(". Next action: collect the reserved cargo.");
    };
    if (const auto* Entry = GetAssignmentResult(Request.IdempotencyKey))
    {
        if (Entry->RequestId == Request.RequestId && Entry->ContractId == Request.ContractId &&
            Entry->CarrierId == Request.CarrierId && Entry->VehicleId == Request.VehicleId &&
            Entry->ContractVersion == Request.ExpectedContractVersion && Entry->QuoteVersion == Request.ExpectedQuoteVersion &&
            Entry->InsurancePlan == Request.InsurancePlan)
            ReportReceipt(*Entry, EFreightAcceptanceOutcome::Replayed);
        else
        {
            Result.Outcome = EFreightAcceptanceOutcome::IdempotencyConflict;
            Result.Message = TEXT("This request key belongs to a different acceptance.");
        }
        return Result;
    }

    Result.Eligibility = PreviewAcceptance(Request, Node);
    if (!Result.Eligibility.CanAccept())
    {
        const auto& Reasons = Result.Eligibility.blocking;
        const auto Has = [&](Reason Value) { return std::find(Reasons.begin(), Reasons.end(), Value) != Reasons.end(); };
        if (Has(Reason::ContractVersionMismatch) || Has(Reason::QuoteVersionMismatch))
        {
            Result.Outcome = EFreightAcceptanceOutcome::VersionConflict;
            Result.Message = TEXT("The quote changed. Refresh the offer and review its terms.");
        }
        else
        {
            Result.Outcome = Has(Reason::AlreadyAssigned) ? EFreightAcceptanceOutcome::AlreadyAssigned : EFreightAcceptanceOutcome::Ineligible;
            const auto& Details = Reasons.empty() ? Result.Eligibility.unknown : Reasons;
            Result.Message = TEXT("Acceptance unavailable");
            if (!Details.empty()) Result.Message += FString(TEXT(": ")) + UTF8_TO_TCHAR(ReasonCode(Details.front()));
        }
        return Result;
    }

    const int32 Index = State.Contracts.IndexOfByPredicate([&](const auto& Job) { return Job.Terms.Id == Request.ContractId; });
    const auto& Terms = State.Contracts[Index].Terms;
    const FString Origin = Terms.Origin;
    const FString Key = StockKey(Terms);
    const FString Pickup = PointId(Origin, TEXT("PICKUP"));
    FFreightAcceptanceRecord Receipt;
    Receipt.Key = Request.IdempotencyKey;
    Receipt.ContractId = Request.ContractId;
    Receipt.CarrierId = Request.CarrierId;
    Receipt.VehicleId = Request.VehicleId;
    Receipt.RequestId = Request.RequestId;
    Receipt.AssignmentId = Request.ContractId + TEXT("/ASSIGNMENT");
    Receipt.InsurancePlan = Request.InsurancePlan;
    Receipt.ContractVersion = Request.ExpectedContractVersion;
    Receipt.QuoteVersion = Request.ExpectedQuoteVersion;
    Receipt.AcceptedAt = State.WorldSeconds;

    const auto Prepare = [&](FFreightEconomySave& Candidate, Checkpoint Phase)
    {
        auto& Job = Candidate.Contracts[Index];
        switch (Phase)
        {
            case Checkpoint::Validated:
                return Job.Stage() == Stage::Available;
            case Checkpoint::Inventory:
                Candidate.Stock.FindChecked(Key) -= Job.Terms.Units;
                Job.StockReserved = true;
                return true;
            case Checkpoint::Demand:
                // CommittedDemand derives its commitment from this transition.
                return Job.Advance(Stage::Accepted) && Job.Advance(Stage::Reserved);
            case Checkpoint::Finance:
                // This model charges the agreed pickup fee at physical collection.
                Job.WalletObserved = true;
                Job.OpeningWallet = Candidate.Balance;
                return true;
            case Checkpoint::Snapshot:
                // Terms already belong to this instance. Market reviews can no longer replace them.
                Job.AcceptedAt = Candidate.WorldSeconds;
                Job.AcceptedRealAt = Candidate.RealPlaySeconds;
                for (int32 I = 0; I < Job.Terms.Units; ++I)
                {
                    auto& Cargo = Job.Cargo.AddDefaulted_GetRef();
                    Cargo.Id = Job.Terms.Id + FString::Printf(TEXT("/CARGO/%02d"), I + 1);
                    Cargo.Holder = Pickup;
                    Cargo.Units = 1;
                }
                return true;
            case Checkpoint::Registration:
                Candidate.Tracked = Job.Terms.Id;
                Candidate.AcceptanceRecords.Add(Receipt);
                RecordJobEvent(Candidate, Job.Terms.Id, TEXT("jobCreated"), TEXT("accepted"));
                RecordMarketEvent(Candidate, Job.Terms.Id, TEXT("assigned"), TEXT("playerAssigned"));
                NotifyMarketChange(Candidate, Origin);
                NotifyMarketChange(Candidate, Job.Terms.Destination);
                return true;
            case Checkpoint::BeforeCommit:
                return Candidate.Valid();
            default:
                return false;
        }
    };
    const auto Outcome = CommitAcceptance(State, Prepare,
        [](FFreightEconomySave& Current, FFreightEconomySave&& Candidate) { Current = MoveTemp(Candidate); }, Failure);
    if (Outcome == CommitOutcome::Committed) ReportReceipt(Receipt, EFreightAcceptanceOutcome::Accepted);
    else if (Outcome == CommitOutcome::ResponseLost)
    {
        Result.Outcome = EFreightAcceptanceOutcome::ResponseLost;
        Result.Message = TEXT("Acceptance response interrupted. Retry with the same request key.");
    }
    else
    {
        Result.Outcome = EFreightAcceptanceOutcome::Aborted;
        Result.Message = TEXT("Acceptance stopped before commit. No stock or funds were changed.");
    }
    return Result;
}

bool FContractRuntime::Act(EFreightAction Action, const FString& Id, const FString& Node, bool Parked,
    const TArray<FString>& CargoIds, FString& Message)
{
    if (!Config.IsValid() || !Network.Contains(Node))
    {
        Message = TEXT("Logistics terminal unavailable.");
        return false;
    }
    if (Action == EFreightAction::Accept)
    {
        const auto Result = SubmitAcceptanceRequest(MakeAcceptanceRequest(Id), Node);
        Message = Result.Message;
        return Result.Outcome == EFreightAcceptanceOutcome::Accepted;
    }
    auto* Job = State.Contracts.FindByPredicate([&](const auto& Item) { return Item.Terms.Id == Id; });
    if (!Job)
    {
        Message = TEXT("Contract unavailable.");
        return false;
    }
    const auto& T = Job->Terms;
    const FString Origin = PointId(T.Origin, TEXT("PICKUP"));
    const FString Destination = PointId(T.Destination, TEXT("DELIVERY"));

    if (Action == EFreightAction::Track && Job->Active())
    {
        State.Tracked = T.Id;
        Message = TEXT("Contract tracked.");
        return true;
    }
    if (Action == EFreightAction::Cancel && Job->Active() && Job->Stage() != Stage::Returning && Node == T.Origin)
    {
        const bool BeforePickup = Job->Stage() == Stage::Reserved;
        if (Job->StockReserved) State.Stock.FindChecked(StockKey(T)) += UnitsAt(*Job, Origin);
        Job->StockReserved = false;
        NotifyMarketChange(T.Origin);
        if (UnitsAt(*Job, Vessel) > 0)
        {
            Job->Advance(Stage::Returning);
            State.Tracked = T.Id;
            Message = TEXT("Cancellation requested. Return the loaded cargo before closing the contract.");
        }
        else
        {
            if (Job->Stage() == Stage::InTransit) Job->Advance(Stage::Returning);
            Finish(*Job, true);
            if (BeforePickup) RecordMarketEvent(T.Id, TEXT("cancelled"), TEXT("cancelledBeforePickup"));
            Message = TEXT("Contract cancelled.");
        }
        if (State.Jobs.Plan.Actions.RemoveAll([&](const auto& Item) { return Item.ContractId == T.Id; }) &&
            State.Jobs.Plan.Revision < MAX_int32) ++State.Jobs.Plan.Revision;
        RecordJobEvent(State, T.Id, Job->Stage() == Stage::Returning ? TEXT("recoveryRequired") : TEXT("jobCancelled"),
            BeforePickup ? TEXT("beforePickup") : TEXT("carrierCancellation"));
        return true;
    }

    const bool Pickup = Action == EFreightAction::Collect && (Job->Stage() == Stage::Reserved || Job->Stage() == Stage::InTransit) && Node == T.Origin;
    const bool Drop = Action == EFreightAction::Deliver && Job->Stage() == Stage::InTransit && Node == T.Destination;
    const bool Return = Action == EFreightAction::Return && Job->Stage() == Stage::Returning && Node == T.Origin;
    if (!Parked || (!Pickup && !Drop && !Return) || (!Return && !Eligible(T)) || CargoIds.IsEmpty())
    {
        Message = TEXT("The requested cargo, vessel, terminal or action is unavailable.");
        return false;
    }
    if (Drop && State.WorldSeconds < Job->AcceptedAt + T.EarliestSeconds)
    {
        Message = TEXT("The scheduled delivery window has not opened.");
        return false;
    }

    TArray<FContractCargo*> Batch;
    const FString& Source = Pickup ? Origin : Vessel;
    int32 Units = 0;
    for (const FString& CargoId : CargoIds)
    {
        auto* Piece = Job->Cargo.FindByPredicate([&](const auto& Item) { return Item.Id == CargoId; });
        if (!Piece || Piece->Holder != Source || Batch.Contains(Piece))
        {
            Message = TEXT("Cargo request is stale or duplicates a package.");
            return false;
        }
        Batch.Add(Piece);
        Units += Piece->Units;
    }
    if (Drop && !Job->PartialDelivery && Units + UnitsAt(*Job, Destination) != T.Units)
    {
        Message = TEXT("This service requires all packages at the same handover.");
        return false;
    }
    if (Pickup && (LoadedKg() + T.MassKg * Units / T.Units > MaxKg + 1.e-6 ||
        LoadedM3() + T.VolumeM3 * Units / T.Units > MaxM3 + 1.e-6))
    {
        Message = TEXT("The vessel has insufficient mass or volume capacity.");
        return false;
    }
    const bool NeedsCredit = Pickup && !Job->PickupPaid && State.Balance < PickupCost(T);
    if (NeedsCredit)
    {
        bool CreditEnabled = true;
        Section(*Config, TEXT("accounting")).TryGetBoolField(TEXT("recoveryCredit"), CreditEnabled);
        const bool CreditInUse = State.Contracts.ContainsByPredicate([](const auto& Item) { return Item.Active() && Item.PickupOnCredit; });
        if (!CreditEnabled || CreditInUse)
        {
            Message = TEXT("Pickup needs funds. Finish the current recovery contract before using more credit.");
            return false;
        }
    }

    if (Drop)
    {
        const double MinimumCondition = Number(Section(*Config, TEXT("cargoInspection")), TEXT("minimumCondition"), .2, 1.);
        if (Batch.ContainsByPredicate([&](const auto* Piece) { return Piece->Condition < MinimumCondition; }))
        {
            if (Job->StockReserved) State.Stock.FindChecked(StockKey(T)) += UnitsAt(*Job, Origin);
            Job->StockReserved = false;
            NotifyMarketChange(T.Origin);
            Job->RejectionReason = TEXT("Cargo failed condition inspection.");
            Job->Advance(Stage::Rejected);
            Job->Advance(Stage::Returning);
            State.Tracked = T.Id;
            Message = TEXT("Cargo failed inspection. Return the shipment to its origin.");
            if (State.Jobs.Plan.Actions.RemoveAll([&](const auto& Item) { return Item.ContractId == T.Id; }) &&
                State.Jobs.Plan.Revision < MAX_int32) ++State.Jobs.Plan.Revision;
            RecordJobEvent(State, T.Id, TEXT("cargoRejected"), TEXT("inspection"), CargoIds);
            return true;
        }
    }

    if (Drop && Units > FreeStorage(Node, T.CargoId))
    {
        Message = TEXT("There is insufficient storage. Deliver fewer packages or wait for storage to clear.");
        return false;
    }
    CloseTrip(Node);
    // All validation precedes mutation. Cargo IDs are compared to their source
    // holder, so replays cannot move another package or create a second debit.
    for (auto* Piece : Batch) Transfer(*Piece, Pickup ? Vessel : Return ? Origin : Destination, State.WorldSeconds);
    if (Pickup)
    {
        Job->LastPickupAt = State.WorldSeconds;
        if (!Job->PickupPaid)
        {
            Post(T.Id + TEXT("/pickup"), -PickupCost(T));
            Job->PickupPaid = true;
            Job->PickupOnCredit = NeedsCredit;
            Job->FirstPickupAt = State.WorldSeconds;
            Job->Advance(Stage::PickedUp);
            Job->Advance(Stage::InTransit);
        }
        State.Tracked = T.Id;
        Message = NeedsCredit ? TEXT("Cargo loaded on operator credit. The pickup charge is included in your balance.")
                              : TEXT("Cargo loaded.");
    }
    else if (Drop)
    {
        Job->LastHandoverAt = State.WorldSeconds;
        PostGoods(T.Destination, T.CargoId, TEXT("playerArrivals"), Units);
        if (UnitsAt(*Job, Destination) == T.Units)
        {
            Finish(*Job, false);
            Message = Job->Stage() == Stage::Settled ? TEXT("Cargo inspected. Settlement posted.")
                                                    : TEXT("Cargo inspected. The late delivery forfeited its reward.");
        }
        else Message = TEXT("Partial delivery recorded. Remaining packages are still due.");
    }
    else
    {
        PostGoods(T.Origin, T.CargoId, TEXT("playerReturns"), Units);
        if (UnitsAt(*Job, Vessel) == 0) Finish(*Job, true);
        Message = TEXT("Cargo returned to its origin.");
    }
    const TCHAR* Kind = Pickup ? TEXT("pickup") : Drop ? TEXT("deliver") : TEXT("return");
    AdvancePlannedAction(T.Id, Kind, Units);
    RecordJobEvent(State, T.Id, Pickup ? TEXT("cargoPickedUp") : Drop ? TEXT("cargoDelivered") : TEXT("cargoReturned"),
        Drop && Job->Stage() == Stage::InTransit ? TEXT("partial") : TEXT(""), CargoIds);
    if (!Job->Active())
    {
        if (State.Jobs.Plan.Actions.RemoveAll([&](const auto& Item) { return Item.ContractId == T.Id; }) &&
            State.Jobs.Plan.Revision < MAX_int32) ++State.Jobs.Plan.Revision;
        const TCHAR* End = Job->Stage() == Stage::Settled ? TEXT("jobCompleted") :
            Job->Stage() == Stage::Failed ? TEXT("jobFailed") : TEXT("jobCancelled");
        RecordJobEvent(State, T.Id, End);
    }
    return true;
}

void FContractRuntime::Post(const FString& Key, int64 Amount)
{
    State.Balance += Amount;
    auto& Entry = State.Ledger.AddDefaulted_GetRef();
    Entry.Key = Key;
    Entry.Amount = Amount;
    Entry.BalanceAfter = State.Balance;
}

void FContractRuntime::Finish(FContractInstance& Job, bool Returning)
{
    const auto& T = Job.Terms;
    Job.ClosedAt = State.WorldSeconds;
    Job.RealPlaySeconds = State.RealPlaySeconds - Job.AcceptedRealAt;
    Job.StockReserved = false;
    double Condition = 0.;
    for (const auto& Piece : Job.Cargo) Condition += Piece.Condition * Piece.Units / T.Units;
    const int64 GrossDamage = LogisticsEconomy::Liability(T.DeclaredValue, Condition, 1., T.DeclaredValue);
    Job.DamageDeduction = LogisticsEconomy::Liability(T.DeclaredValue, Condition, T.LiabilityRate, T.LiabilityCap);
    Job.InsuranceCompensation = GrossDamage - Job.DamageDeduction;
    if (Returning)
    {
        Job.Advance(Stage::Cancelled);
        if (Job.PickupPaid) Post(T.Id + TEXT("/return"), -Job.AllocatedCost + Job.PrepaidTravel - Job.DamageDeduction);
    }
    else
    {
        Job.Advance(Stage::Delivered);
        Job.Advance(Stage::Inspected);
        Job.LateDeduction = LogisticsEconomy::Delay(T.Reward, State.WorldSeconds - Job.AcceptedAt - T.AllowedSeconds,
            T.DelayThresholds.GetData(), T.DelayRates.GetData());
        const bool Success = Job.LateDeduction < T.Reward;
        Job.Advance(Success ? Stage::Settled : Stage::Failed);
        if (Success)
        {
            ++State.Deliveries;
            State.Reputation += T.DeliveryReputation;
        }
        Post(T.Id + TEXT("/settlement"), LogisticsEconomy::SettlementCash(T.Reward, Job.LateDeduction, Job.DamageDeduction, Job.AllocatedCost, Job.PrepaidTravel));
    }
    Job.ClosingWallet = State.Balance;
    if (State.Tracked == T.Id) State.Tracked.Reset();
}

double FContractRuntime::LoadedKg() const
{
    double Total = 0.;
    for (const auto& Job : State.Contracts)
        if (Job.Active()) Total += Job.Terms.MassKg * UnitsAt(Job, Vessel) / Job.Terms.Units;
    return Total;
}

double FContractRuntime::LoadedM3() const
{
    double Total = 0.;
    for (const auto& Job : State.Contracts)
        if (Job.Active()) Total += Job.Terms.VolumeM3 * UnitsAt(Job, Vessel) / Job.Terms.Units;
    return Total;
}

void FContractRuntime::Observe(double SimulationSeconds, double RealSeconds, bool Operating, double ManualKm,
    bool Quantum, bool Jump, bool Interplanetary, bool Landed, bool Approach, bool Landing)
{
    if (State.Schema != 3 || !Nonnegative(SimulationSeconds, 60.) || !Nonnegative(RealSeconds, 60.) ||
        !Nonnegative(ManualKm)) return;
    State.WorldSeconds = FMath::Min(ClockLimit, State.WorldSeconds + SimulationSeconds);
    State.RealPlaySeconds = FMath::Min(ClockLimit, State.RealPlaySeconds + RealSeconds);
    if (Config.IsValid())
    {
        if (State.WorldSeconds >= NextIndustryTime) AdvanceIndustry();
        ReviewVisitedMarkets();
    }
    if (!Operating)
    {
        if (Landed && State.ActiveTrip.Id != 0) CloseTrip(FString());
        return;
    }
    if (!Config.IsValid() || SimulationSeconds == 0.) return;
    auto& Trip = State.ActiveTrip;
    if (Trip.Id == 0)
    {
        Trip.Id = State.Trips.Num() + 1;
        Trip.Vehicle = Vessel;
        Trip.Origin = State.LastTerminal;
        State.LastTerminal.Reset();
        Trip.Departure = FMath::Max(0., State.WorldSeconds - SimulationSeconds);
        const auto& Cost = Section(*Config, TEXT("cost"));
        Trip.BaseRate = Number(Cost, TEXT("base"), 15., 100000.);
        Trip.TimeRate = Number(Cost, TEXT("time"), 4., 100000.);
        Trip.DistanceRate = Number(Cost, TEXT("manualDistance"), .8, 100000.);
        Trip.LocalRate = Number(Cost, TEXT("localJump"), 35., 100000.);
        Trip.InterplanetaryRate = Number(Cost, TEXT("interplanetaryJump"), 180., 100000.);
        Trip.VehicleRate = Number(Section(*Config, TEXT("ship")), TEXT("operatingCostCR"), 0., 100000.);
        Trip.DirectDebit = true;
        const auto* Tracked = Find(State.Tracked);
        if (Tracked && Tracked->Active()) Trip.Purpose = ETransportPurpose::EmptyRepositioning;
        if (FParse::Param(FCommandLine::Get(), TEXT("LogisticsMaintenanceTravel")))
            Trip.Purpose = ETransportPurpose::MaintenanceTravel;
        for (const auto& Job : State.Contracts)
        {
            if (!Job.Active()) continue;
            const int32 Units = UnitsAt(Job, Vessel);
            if (Units == 0) continue;
            auto& Share = Trip.Shares.AddDefaulted_GetRef();
            Share.ContractId = Job.Terms.Id;
            Share.Weight = Job.Terms.ChargeableKg * Units / Job.Terms.Units;
            for (const auto& Cargo : Job.Cargo)
                if (Cargo.Holder == Vessel) Share.CargoIds.Add(Cargo.Id);
        }
        if (!Trip.Shares.IsEmpty()) Trip.Purpose = ETransportPurpose::LoadedTransport;
        if (FParse::Param(FCommandLine::Get(), TEXT("LogisticsTutorialTravel")))
            Trip.Purpose = ETransportPurpose::TestOrTutorialTravel;
        bool Exempt = false;
        Section(*Config, TEXT("accounting")).TryGetBoolField(TEXT("exemptExplicitTestOrTutorial"), Exempt);
        if (Exempt && Trip.Purpose == ETransportPurpose::TestOrTutorialTravel)
        {
            Trip.BaseRate = Trip.TimeRate = Trip.DistanceRate = Trip.LocalRate = Trip.InterplanetaryRate = Trip.VehicleRate = 0.;
        }
    }
    Trip.OperatingSeconds += SimulationSeconds;
    if (Quantum) Trip.QuantumSeconds += SimulationSeconds;
    else
    {
        Trip.ManualKm += ManualKm;
        if (Landing) Trip.LandingSeconds += SimulationSeconds;
        else if (Approach) Trip.ApproachSeconds += SimulationSeconds;
    }
    if (Jump) ++(Interplanetary ? Trip.InterplanetaryJumps : Trip.LocalJumps);
}

void FContractRuntime::CloseTrip(const FString& Destination)
{
    auto& Trip = State.ActiveTrip;
    if (Trip.Id == 0) return;
    Trip.Arrival = State.WorldSeconds;
    Trip.Destination = Destination;
    Trip.Cost = OperatingCost(Trip);
    double TotalWeight = 0.;
    for (const auto& Share : Trip.Shares) TotalWeight += Share.Weight;
    double Cumulative = 0.;
    int64 Assigned = 0;
    for (int32 I = 0; I < Trip.Shares.Num(); ++I)
    {
        auto& Share = Trip.Shares[I];
        Cumulative += Share.Weight;
        const int64 Through = I == Trip.Shares.Num() - 1 ? Trip.Cost :
            LogisticsEconomy::ThroughShare(Trip.Cost, Cumulative, TotalWeight);
        Share.Cents = Through - Assigned;
        Assigned = Through;
        auto* Job = State.Contracts.FindByPredicate([&](const auto& Item) { return Item.Terms.Id == Share.ContractId; });
        if (!Job) continue;
        Job->AllocatedCost += Share.Cents;
        if (Trip.DirectDebit) Job->PrepaidTravel += Share.Cents;
        Job->OperatingSeconds += Trip.OperatingSeconds;
        Job->QuantumSeconds += Trip.QuantumSeconds;
        Job->ApproachSeconds += Trip.ApproachSeconds;
        Job->LandingSeconds += Trip.LandingSeconds;
        Job->ManualKm += Trip.ManualKm;
        Job->LocalJumps += Trip.LocalJumps;
        Job->InterplanetaryJumps += Trip.InterplanetaryJumps;
    }
    Trip.UnallocatedCost = Trip.Cost - Assigned;
    if (Trip.DirectDebit) Post(LegChargeKey(Trip.Id), -Trip.Cost);
    State.Trips.Add(MoveTemp(Trip));
    Trip = FTransportTrip();
}

void FContractRuntime::ObserveCargoAcceleration(double Seconds, double Acceleration)
{
    if (!Config.IsValid() || !Nonnegative(Seconds, .25) || !Nonnegative(Acceleration, 100000.) ||
        State.ActiveTrip.Shares.IsEmpty()) return;
    const auto& Risk = Section(*Config, TEXT("cargoRisk"));
    const double Threshold = Number(Risk, TEXT("accelerationThresholdMps2"), 120.);
    if (Seconds <= 0. || Acceleration <= Threshold || Threshold <= 0.) return;
    const double Interval = FMath::Max(.25, Number(Risk, TEXT("doseSeconds"), 1.));
    const double Damage = Number(Risk, TEXT("damagePerDose"), .02, 1.);
    for (const auto& Share : State.ActiveTrip.Shares)
    {
        auto* Job = State.Contracts.FindByPredicate([&](const auto& Item) { return Item.Terms.Id == Share.ContractId; });
        if (!Job || !Job->Active() || Job->Terms.Fragility <= 0.) continue;
        for (auto& Cargo : Job->Cargo)
        {
            if (Cargo.Holder != Vessel || Cargo.Condition <= 0. || !Share.CargoIds.Contains(Cargo.Id)) continue;
            Cargo.AccelerationExposureSeconds += Seconds * FMath::Min(4., Acceleration / Threshold - 1.);
            if (Cargo.AccelerationExposureSeconds < Interval) continue;
            const double Applied = FMath::Min(Cargo.Condition, Damage * Job->Terms.Fragility);
            Cargo.AccelerationExposureSeconds -= Interval;
            if (Applied <= 0.) continue;
            Cargo.Condition -= Applied;
            const FString Cause = TEXT("Sustained acceleration");
            if (!Cargo.DamageCauses.IsEmpty() && Cargo.DamageCauses.Last() == Cause)
                Cargo.DamageAmounts.Last() = FMath::Min(1., Cargo.DamageAmounts.Last() + Applied);
            else { Cargo.DamageCauses.Add(Cause); Cargo.DamageAmounts.Add(Applied); }
        }
    }
}

bool FContractRuntime::RecordDamage(const FString& ContractId, const FString& CargoId, double Severity, const FString& Cause)
{
    if (!Nonnegative(Severity, 1.) || Severity == 0. || Cause.IsEmpty()) return false;
    for (auto& Job : State.Contracts)
    {
        if (Job.Terms.Id != ContractId || Job.Stage() != Stage::InTransit) continue;
        for (auto& Piece : Job.Cargo)
        {
            if (Piece.Id != CargoId || Piece.Holder != Vessel || Piece.Condition <= 0.) continue;
            const double Applied = FMath::Min(Severity, Piece.Condition);
            Piece.Condition -= Applied;
            Piece.DamageCauses.Add(Cause);
            Piece.DamageAmounts.Add(Applied);
            RecordJobEvent(State, ContractId, TEXT("cargoDamaged"), TEXT("damageReport"), {CargoId});
            return true;
        }
    }
    return false;
}

FString FContractRuntime::Objective() const
{
    const auto* Job = Find(State.Tracked);
    if (!Job || !Job->Active()) return {};
    const auto& T = Job->Terms;
    const bool Returning = Job->Stage() == Stage::Returning;
    const bool Loaded = UnitsAt(*Job, Vessel) > 0;
    const double Remaining = T.AllowedSeconds - (State.WorldSeconds - Job->AcceptedAt);
    return FString::Printf(TEXT("%s | %s %s | %.0f s %s"), *T.Id,
        Returning ? TEXT("Return to") : Loaded ? TEXT("Deliver to") : TEXT("Collect at"),
        *(Loaded && !Returning ? T.Destination : T.Origin), FMath::Abs(Remaining), Remaining >= 0. ? TEXT("remaining") : TEXT("late"));
}

void FContractRuntime::UpdateShipConfiguration()
{
    const auto& Ship = Section(*Config, TEXT("ship"));
    MaxKg = Number(Ship, TEXT("massKg"), 0., 100000.);
    MaxM3 = Number(Ship, TEXT("volumeM3"), 0., 10000.);
    Equipment = Strings(Ship, TEXT("equipment"));
    Licenses = Strings(Ship, TEXT("licenses"));
    const auto& Upgrades = Section(*Config, TEXT("upgrades"));
    for (const auto& Purchase : State.Purchases)
    {
        const auto& Upgrade = Section(Upgrades, *Purchase.Key);
        const FString EquipmentId = String(Upgrade, TEXT("equipment"));
        const FString LicenseId = String(Upgrade, TEXT("license"));
        if (!EquipmentId.IsEmpty()) Equipment.AddUnique(EquipmentId);
        if (!LicenseId.IsEmpty()) Licenses.AddUnique(LicenseId);
        MaxKg *= FMath::Max(1., Number(Upgrade, TEXT("massScale"), 1., 10.));
        MaxM3 *= FMath::Max(1., Number(Upgrade, TEXT("volumeScale"), 1., 10.));
    }
}

TArray<FString> FContractRuntime::OfferedUpgrades() const
{
    TArray<FString> Items;
    if (!Config.IsValid()) return Items;
    for (const auto& Entry : Section(*Config, TEXT("upgrades")).Values)
    {
        if (State.Purchases.Contains(FString(*Entry.Key))) continue;
        const auto Upgrade = Entry.Value->AsObject();
        const double Price = Number(Section(*Config, TEXT("pricesCR")), *Entry.Key, 0.);
        if (Upgrade.IsValid() && Price > 0. && State.Deliveries >= Number(*Upgrade, TEXT("deliveries"), 0.) &&
            State.Reputation >= Number(*Upgrade, TEXT("reputation"), 0.))
            Items.Emplace(*Entry.Key);
    }
    Items.Sort();
    return Items;
}

int64 FContractRuntime::UpgradePrice(const FString& Id) const
{
    return Config.IsValid() ? LogisticsEconomy::Cents(Number(Section(*Config, TEXT("pricesCR")), *Id, 0.)) : 0;
}

bool FContractRuntime::BuyUpgrade(const FString& Node, const FString& Id, FString& Message)
{
    const auto* Site = Network.Find(Node);
    if (!Site || Site->Type != EFreightScale::Hub || !OfferedUpgrades().Contains(Id))
    {
        Message = TEXT("This upgrade is unavailable at the terminal or at the current career rank.");
        return false;
    }
    const int64 Price = UpgradePrice(Id);
    if (Price <= 0 || State.Balance < Price)
    {
        Message = TEXT("Insufficient credits for the upgrade.");
        return false;
    }
    State.Purchases.Add(Id, Price);
    Post(TEXT("upgrade/") + Id, -Price);
    UpdateShipConfiguration();
    Message = TEXT("Upgrade installed.");
    return true;
}

FString FContractRuntime::ProgressTitle() const
{
    FString Title;
    if (Config.IsValid())
        for (const auto& Record : Array(*Config, TEXT("levels")))
        {
            const auto Level = Record->AsObject();
            if (Level.IsValid() && State.Deliveries >= Number(*Level, TEXT("deliveries"), 0.) &&
                State.Reputation >= Number(*Level, TEXT("reputation"), 0.))
            {
                bool Qualified = true;
                for (const FString& Item : Strings(*Level, TEXT("equipment"))) Qualified &= Equipment.Contains(Item);
                for (const FString& Item : Strings(*Level, TEXT("licenses"))) Qualified &= Licenses.Contains(Item);
                if (Qualified) Title = String(*Level, TEXT("title"));
            }
        }
    return Title;
}

FString FContractRuntime::ExportTelemetry(const FString& Id) const
{
    const auto* Job = Find(Id);
    if (!Job || (Job->Stage() != Stage::Settled && Job->Stage() != Stage::Failed)) return {};
    const auto& T = Job->Terms;
    const auto Data = MakeShared<FJsonObject>();
    Data->SetStringField(TEXT("contract"), T.Id);
    Data->SetStringField(TEXT("origin"), T.Origin);
    Data->SetStringField(TEXT("destination"), T.Destination);
    Data->SetStringField(TEXT("cargo"), T.CargoId);
    Data->SetStringField(TEXT("service"), T.Service);
    Data->SetStringField(TEXT("insurance"), T.Insurance);
    Data->SetBoolField(TEXT("quantumEligible"), T.QuantumEligible);
    auto Put = [&](const TCHAR* Key, double Value) { Data->SetNumberField(Key, Value); };
    Put(TEXT("units"), T.Units); Put(TEXT("difficulty"), T.Difficulty); Put(TEXT("configVersion"), T.ConfigurationVersion);
    Put(TEXT("physicalKm"), T.PhysicalKm); Put(TEXT("calibrationSeconds"), T.CalibrationSeconds);
    Put(TEXT("referenceMinutes"), T.ReferenceMinutes); Put(TEXT("referenceCostCents"), T.ReferenceCost);
    Put(TEXT("marketMultiplier"), T.MarketMultiplier);
    if (T.TerminalFeesCR >= 0.) Put(TEXT("terminalFeesCR"), T.TerminalFeesCR);
    Put(TEXT("allowedSeconds"), T.AllowedSeconds); Put(TEXT("rewardCents"), T.Reward);
    Put(TEXT("elapsedSeconds"), Job->ClosedAt - Job->AcceptedAt);
    Put(TEXT("realPlaySeconds"), Job->RealPlaySeconds);
    Put(TEXT("pickupSeconds"), FMath::Max(0., Job->FirstPickupAt - Job->AcceptedAt));
    Put(TEXT("loadingSpanSeconds"), FMath::Max(0., Job->LastPickupAt - Job->FirstPickupAt));
    Put(TEXT("pickupAt"), Job->FirstPickupAt);
    Put(TEXT("deliveryAt"), Job->LastHandoverAt);
    Put(TEXT("approachSeconds"), Job->ApproachSeconds);
    Put(TEXT("landingSeconds"), Job->LandingSeconds);
    Put(TEXT("flightSeconds"), Job->OperatingSeconds);
    Put(TEXT("quantumSeconds"), Job->QuantumSeconds);
    Put(TEXT("manualFlightSeconds"), Job->OperatingSeconds - Job->QuantumSeconds);
    Put(TEXT("manualKm"), Job->ManualKm);
    Put(TEXT("localJumps"), Job->LocalJumps); Put(TEXT("interplanetaryJumps"), Job->InterplanetaryJumps);
    Put(TEXT("tripCostCents"), Job->AllocatedCost); Put(TEXT("pickupFeesCents"), PickupCost(T));
    Put(TEXT("delayCents"), Job->LateDeduction); Put(TEXT("damageCents"), Job->DamageDeduction);
    Put(TEXT("insuranceCompensationCents"), Job->InsuranceCompensation);
    if (Job->WalletObserved) Put(TEXT("walletChangeCents"), Job->ClosingWallet - Job->OpeningWallet);
    Put(TEXT("profitCents"), T.Reward - Job->AllocatedCost - PickupCost(T) - Job->LateDeduction - Job->DamageDeduction);
    TArray<TSharedPtr<FJsonValue>> Legs;
    double EmptyReturnSeconds = 0.;
    for (const auto& Trip : State.Trips)
    {
        if (EmptyReturnSeconds == 0. && Trip.Shares.IsEmpty() && Trip.Departure >= Job->ClosedAt &&
            Trip.Origin == T.Destination && Trip.Destination == T.Origin)
            EmptyReturnSeconds = Trip.OperatingSeconds;
        double TotalWeight = 0.;
        for (const auto& Share : Trip.Shares) TotalWeight += Share.Weight;
        double WeightThrough = 0.;
        for (const auto& Share : Trip.Shares)
        {
            const double Before = WeightThrough / TotalWeight;
            WeightThrough += Share.Weight;
            const double Through = WeightThrough / TotalWeight;
            if (Share.ContractId == T.Id)
            {
                const auto Leg = MakeShared<FJsonObject>();
                Leg->SetNumberField(TEXT("departure"), Trip.Departure);
                Leg->SetNumberField(TEXT("arrival"), Trip.Arrival);
                Leg->SetNumberField(TEXT("flightSeconds"), Trip.OperatingSeconds);
                Leg->SetNumberField(TEXT("manualKm"), Trip.ManualKm);
                Leg->SetNumberField(TEXT("localJumps"), Trip.LocalJumps);
                Leg->SetNumberField(TEXT("interplanetaryJumps"), Trip.InterplanetaryJumps);
                Leg->SetNumberField(TEXT("totalCents"), Trip.Cost);
                Leg->SetNumberField(TEXT("allocatedCents"), Share.Cents);
                Leg->SetNumberField(TEXT("shareBefore"), Before);
                Leg->SetNumberField(TEXT("shareThrough"), &Share == &Trip.Shares.Last() ? 1. : Through);
                Leg->SetNumberField(TEXT("participants"), Trip.Shares.Num());
                Legs.Add(MakeShared<FJsonValueObject>(Leg));
            }
        }
    }
    Put(TEXT("emptyReturnSeconds"), EmptyReturnSeconds);
    Put(TEXT("nonOperatingSeconds"), FMath::Max(0., Job->ClosedAt - Job->AcceptedAt - Job->OperatingSeconds));
    Data->SetArrayField(TEXT("legs"), MoveTemp(Legs));
    FString Text;
    const auto Writer = TJsonWriterFactory<>::Create(&Text);
    if (!FJsonSerializer::Serialize(Data, Writer)) return {};
    const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logistics"));
    IFileManager::Get().MakeDirectory(*Directory, true);
    const FString Name = FPaths::MakeValidFileName(T.Id.Replace(TEXT("/"), TEXT("-"))) + TEXT("-") +
        FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".json");
    const FString Path = FPaths::Combine(Directory, Name);
    return FFileHelper::SaveStringToFile(Text, *Path) ? Path : FString();
}

#include "RegionalIndustry.inl"
