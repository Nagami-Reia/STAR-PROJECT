#include "AsterDelivery.h"

#include "EconomyModel.h"
#include "../SurveyFreight.h"
#include "../SurveyMode.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
using namespace LogisticsEconomy;

constexpr int32 SchemaVersion = 1;
// Bound editable values before converting to cents or multiplying them.
constexpr double MaximumField = 1.e9;
constexpr double MaximumObservation = 1.e8;
constexpr int64 MaximumMoney = 1000000000000LL;

bool InRange(double Value, double Maximum)
{
    return FMath::IsFinite(Value) && Value >= 0. && Value <= Maximum;
}

struct FConfigReader
{
    bool Valid = true;

    double Number(const FJsonObject& Object, const TCHAR* Key, double Minimum = 0., double Maximum = MaximumField)
    {
        double Value = 0.;
        if (!Object.TryGetNumberField(Key, Value) || !InRange(Value, Maximum) || Value < Minimum)
            Valid = false;
        return InRange(Value, Maximum) ? Value : 0.;
    }

    int32 Integer(const FJsonObject& Object, const TCHAR* Key, int32 Minimum, int32 Maximum)
    {
        const double Value = Number(Object, Key, Minimum, Maximum);
        if (Value != FMath::FloorToDouble(Value))
            Valid = false;
        return static_cast<int32>(Value);
    }

    FString String(const FJsonObject& Object, const TCHAR* Key)
    {
        FString Value;
        if (!Object.TryGetStringField(Key, Value) || Value.IsEmpty())
            Valid = false;
        return Value;
    }

    const FJsonObject& Object(const FJsonObject& Parent, const TCHAR* Key)
    {
        const TSharedPtr<FJsonObject>* Result = nullptr;
        if (Parent.TryGetObjectField(Key, Result) && Result->IsValid())
            return *Result->Get();
        Valid = false;
        static const FJsonObject Empty;
        return Empty;
    }

    const TArray<TSharedPtr<FJsonValue>>& Array(const FJsonObject& Parent, const TCHAR* Key)
    {
        const TArray<TSharedPtr<FJsonValue>>* Result = nullptr;
        if (Parent.TryGetArrayField(Key, Result))
            return *Result;
        Valid = false;
        static const TArray<TSharedPtr<FJsonValue>> Empty;
        return Empty;
    }

    const FJsonObject* Find(const FJsonObject& Config, const TCHAR* List, const FString& Id)
    {
        for (const auto& Value : Array(Config, List))
        {
            const TSharedPtr<FJsonObject>* Record = nullptr;
            FString Key;
            if (Value->TryGetObject(Record) && Record->IsValid()
                && (*Record)->TryGetStringField(TEXT("id"), Key) && Key == Id)
                return Record->Get();
        }
        Valid = false;
        return nullptr;
    }

    TArray<double> Numbers(const FJsonObject& Parent, const TCHAR* Key, int32 Count, double Maximum)
    {
        TArray<double> Result;
        const auto& Values = Array(Parent, Key);
        if (Values.Num() != Count) Valid = false;
        Result.SetNumZeroed(Count);
        for (int32 I = 0; I < Count && Values.IsValidIndex(I); ++I)
            if (!Values[I]->TryGetNumber(Result[I]) || !InRange(Result[I], Maximum)) Valid = false;
        return Result;
    }
};

TSharedPtr<FJsonObject> LoadConfiguration()
{
    FString Text;
    const FString Path = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("LogisticsEconomy.json"));
    TSharedPtr<FJsonObject> Config;
    if (FFileHelper::LoadFileToString(Text, *Path))
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Config);
    return Config;
}

int64 TripCost(const FLogisticsSaveData& Save)
{
    const FDeliveryTerms& T = Save.Terms;
    const Rates RatesForTrip{T.BaseRate, T.TimeRate, T.ManualDistanceRate, T.LocalJumpRate, T.InterplanetaryJumpRate, 0.};
    return Cents(LogisticsEconomy::TripCost(RatesForTrip,
        {Save.FlightSeconds / 60., Save.ManualKm, Save.LocalJumps, Save.InterplanetaryJumps}));
}

int64 ComputeDelay(const FLogisticsSaveData& Save)
{
    const FDeliveryTerms& T = Save.Terms;
    return Delay(T.Reward, Save.ElapsedSeconds - T.AllowedSeconds, T.DelayThresholds.GetData(), T.DelayRates.GetData());
}

FString TerminalHolder(const FString& Node, const TCHAR* Action)
{
    return Node + TEXT("/") + Action + TEXT("/01");
}
}

bool FDeliveryTerms::Valid() const
{
    if (Id.IsEmpty() || Title.IsEmpty() || Origin.IsEmpty() || Destination.IsEmpty() || Origin == Destination ||
        CargoId.IsEmpty() || CargoName.IsEmpty() || Service.IsEmpty() || Insurance.IsEmpty() || Units <= 0 ||
        Difficulty < 1 || Difficulty > 5 || ConfigurationVersion <= 0 ||
        MassKg <= 0. || VolumeM3 <= 0. || ChargeableKg < MassKg || PhysicalKm <= 0. ||
        ReferenceMinutes <= 0. || AllowedSeconds <= 0. || Reward <= 0)
        return false;
    for (double Value : {MassKg, VolumeM3, ChargeableKg, PhysicalKm, ReferenceMinutes, AllowedSeconds,
        BaseRate, TimeRate, ManualDistanceRate, LocalJumpRate, InterplanetaryJumpRate, CalibrationSeconds})
        if (!InRange(Value, MaximumObservation)) return false;
    for (int64 Value : {ReferenceCost, Reward, DeclaredValue, Handling, InsurancePremium, MassCost})
        if (Value < 0 || Value > MaximumMoney) return false;
    if (DelayThresholds.Num() != 4 || DelayRates.Num() != 4) return false;
    for (int32 I = 0; I < 4; ++I)
    {
        if (!InRange(DelayThresholds[I], MaximumObservation) || !InRange(DelayRates[I], 1.) ||
            (I > 0 && (DelayThresholds[I] <= DelayThresholds[I-1] || DelayRates[I] < DelayRates[I-1])))
            return false;
    }
    return true;
}

bool FLogisticsSaveData::Valid() const
{
    if (Schema == 0)
        return Stage == EDeliveryStage::Available && Ledger.IsEmpty() && Transfers.IsEmpty() &&
            CargoInstanceId.IsEmpty() && CargoHolder.IsEmpty() && Balance == 0;
    if (Schema != SchemaVersion || !Terms.Valid() || !InRange(ElapsedSeconds, MaximumObservation) ||
        !InRange(FlightSeconds, ElapsedSeconds) || !InRange(ManualKm, MaximumObservation) ||
        LocalJumps < 0 || LocalJumps > MaximumObservation || InterplanetaryJumps < 0 || InterplanetaryJumps > MaximumObservation ||
        OpeningBalance < 0 || OpeningBalance > MaximumMoney)
        return false;
    // The setup quote stays transient until accepted.
    if (Stage == EDeliveryStage::Available || Stage == EDeliveryStage::Accepted)
        return CargoInstanceId.IsEmpty() && CargoHolder.IsEmpty() && Transfers.IsEmpty() && Ledger.IsEmpty() &&
            Balance == OpeningBalance && Deliveries == 0 && Reputation == 0 && ActualTripCost == 0 && DelayDeduction == 0 &&
            (Stage != EDeliveryStage::Available || ElapsedSeconds == 0.) &&
            FlightSeconds == 0. && ManualKm == 0. && LocalJumps == 0 && InterplanetaryJumps == 0;
    if (Stage != EDeliveryStage::InTransit && Stage != EDeliveryStage::Settled) return false;
    const bool Settled = Stage == EDeliveryStage::Settled;
    const int64 Pickup = Terms.Handling + Terms.InsurancePremium + Terms.MassCost;
    if (CargoInstanceId != Terms.Id + TEXT("/CARGO/01") || CargoHolder.IsEmpty() || Ledger.Num() != (Settled ? 2 : 1) ||
        Transfers.Num() != Ledger.Num() || Pickup > OpeningBalance || Ledger[0].Key != Terms.Id + TEXT("/pickup") ||
        Ledger[0].Amount != -Pickup || Ledger[0].BalanceAfter != OpeningBalance - Pickup ||
        Transfers[0].PreviousHolder != TerminalHolder(Terms.Origin, TEXT("PICKUP")) || Transfers[0].NewHolder.IsEmpty() ||
        !InRange(Transfers[0].ElapsedSeconds, ElapsedSeconds))
        return false;
    if (!Settled)
        return Balance == Ledger[0].BalanceAfter && CargoHolder == Transfers[0].NewHolder &&
            Deliveries == 0 && Reputation == 0 && ActualTripCost == 0 && DelayDeduction == 0;
    if (ActualTripCost != TripCost(*this) || DelayDeduction != ComputeDelay(*this) ||
        CargoHolder != TerminalHolder(Terms.Destination, TEXT("DELIVERY")) ||
        Transfers[1].NewHolder != CargoHolder || Transfers[1].PreviousHolder != Transfers[0].NewHolder ||
        Transfers[1].ElapsedSeconds != ElapsedSeconds || Ledger[1].Key != Terms.Id + TEXT("/settlement") ||
        Ledger[1].Amount != Terms.Reward - ActualTripCost - DelayDeduction ||
        Ledger[1].BalanceAfter != Ledger[0].BalanceAfter + Ledger[1].Amount || Balance != Ledger[1].BalanceAfter)
        return false;
    const bool EarnedReward = DelayDeduction < Terms.Reward;
    return Deliveries == (EarnedReward ? 1 : 0) && Reputation == (EarnedReward ? Terms.DeliveryReputation : 0);
}

bool FAsterDelivery::Initialize(const ASurveyFreight& Freight)
{
    if (VesselCapacityKg > 0.) return true;
    const TSharedPtr<FJsonObject> Config = LoadConfiguration();
    if (!Config.IsValid()) return false;
    FConfigReader Reader;
    const FJsonObject& Starter = Reader.Object(*Config, TEXT("starter"));
    const FString Origin = State.Stage == EDeliveryStage::Available ? Reader.String(Starter, TEXT("origin")) : State.Terms.Origin;
    const FString Destination = State.Stage == EDeliveryStage::Available ? Reader.String(Starter, TEXT("destination")) : State.Terms.Destination;
    const int32 From = Freight.ByCode(Origin);
    const int32 To = Freight.ByCode(Destination);
    if (!Reader.Valid || From == INDEX_NONE || To == INDEX_NONE || From == To) return false;
    const auto& Sites = Freight.Sites();
    const double Distance = FreightCatalog::DistanceKm(Sites[From].Up, Sites[To].Up);
    return Initialize(*Config, Distance, Distance >= ASurveyPawn::QuantumMinRangeKm);
}

bool FAsterDelivery::Initialize(const FJsonObject& Config, double PhysicalKm, bool QuantumReachable)
{
    FConfigReader R;
    const auto& Ship = R.Object(Config, TEXT("ship"));
    const FString Transport = R.String(Ship, TEXT("id"));
    const double MaxKg = R.Number(Ship, TEXT("massKg"), .001, 100000.);
    const double MaxM3 = R.Number(Ship, TEXT("volumeM3"), .001, 10000.);
    const double Radius = R.Number(Ship, TEXT("serviceRadiusKm"), .001, 50.);
    if (!R.Valid) return false;
    if (State.Stage == EDeliveryStage::Available)
    {
        FLogisticsSaveData Initial;
        FDeliveryTerms& T = Initial.Terms;
        const auto& Starter = R.Object(Config, TEXT("starter"));
        T.Id = R.String(Starter, TEXT("id"));
        T.Title = R.String(Starter, TEXT("title"));
        T.Origin = R.String(Starter, TEXT("origin"));
        T.Destination = R.String(Starter, TEXT("destination"));
        T.CargoId = R.String(Starter, TEXT("cargo"));
        T.Service = R.String(Starter, TEXT("service"));
        T.Insurance = R.String(Starter, TEXT("insurance"));
        T.Units = R.Integer(Starter, TEXT("units"), 1, 1000);
        T.Difficulty = R.Integer(Starter, TEXT("difficulty"), 1, 5);
        T.ConfigurationVersion = R.Integer(Config, TEXT("version"), 1, MAX_int32);
        T.DeliveryReputation = R.Integer(R.Object(Config, TEXT("progression")), TEXT("deliveryReputation"), 0, MAX_int32);
        const auto* Cargo = R.Find(Config, TEXT("cargo"), T.CargoId);
        const auto* Service = R.Find(Config, TEXT("services"), T.Service);
        const auto* Policy = R.Find(Config, TEXT("insurance"), T.Insurance);
        if (!R.Valid || !Cargo || !Service || !Policy) return false;
        // The slice supports ordinary cargo in the existing ship.
        if (!R.Array(*Cargo, TEXT("requiredEquipment")).IsEmpty() || !R.Array(*Cargo, TEXT("requiredLicenses")).IsEmpty())
            return false;
        T.CargoName = R.String(*Cargo, TEXT("name"));
        T.MassKg = T.Units * R.Number(*Cargo, TEXT("massKg"), .001, 100000.);
        T.VolumeM3 = T.Units * R.Number(*Cargo, TEXT("volumeM3"), .001, 10000.);
        T.DeclaredValue = Cents(T.Units * R.Number(*Cargo, TEXT("declaredValueCR")));
        if (T.MassKg > MaxKg || T.VolumeM3 > MaxM3) return false;
        const int Tier = R.Integer(*Cargo, TEXT("tier"), 1, 5);
        if (!R.Valid) return false;
        const auto Tiers = R.Numbers(Config, TEXT("tierMultiplier"), 5, 100.);
        const auto& Cost = R.Object(Config, TEXT("cost"));
        const auto& Pricing = R.Object(Config, TEXT("pricing"));
        const auto& Route = R.Object(Config, TEXT("route"));
        const auto& Late = R.Object(Config, TEXT("delay"));
        T.DelayThresholds = R.Numbers(Late, TEXT("seconds"), 4, MaximumObservation);
        T.DelayRates = R.Numbers(Late, TEXT("rates"), 4, 1.);
        T.PhysicalKm = PhysicalKm;
        T.ChargeableKg = ChargeableKg(T.MassKg, T.VolumeM3, R.Number(Pricing, TEXT("volumeDensity"), 0., 10000.));
        T.Handling = Cents(R.Number(Cost, TEXT("handling")) + T.Units * R.Number(Cost, TEXT("package"))
            + R.Number(Cost, TEXT("hub")) + R.Number(Cost, TEXT("ordinary")));
        T.InsurancePremium = Cents(T.DeclaredValue / 100. * R.Number(*Policy, TEXT("rate"), 0., 1.));
        T.MassCost = Cents(T.ChargeableKg * R.Number(Cost, TEXT("mass"), 0., 10000.));
        T.BaseRate = R.Number(Cost, TEXT("base"), 0., 100000.);
        T.TimeRate = R.Number(Cost, TEXT("time"), 0., 100000.);
        T.ManualDistanceRate = R.Number(Cost, TEXT("manualDistance"), 0., 100000.);
        T.LocalJumpRate = R.Number(Cost, TEXT("localJump"), 0., 100000.);
        T.InterplanetaryJumpRate = R.Number(Cost, TEXT("interplanetaryJump"), 0., 100000.);
        T.QuantumEligible = QuantumReachable;
        T.CalibrationSeconds = ASurveyPawn::CalibrationSeconds;
        const RouteInputs RouteInput{PhysicalKm, R.Number(Route, TEXT("minimumManualKm")), R.Number(Route, TEXT("quantumManualKm")),
            R.Number(Route, TEXT("manualSpeedKmMinute"), .01), R.Number(Route, TEXT("approachMinutes")),
            R.Number(Route, TEXT("handlingMinutes")), R.Number(Route, TEXT("localQuantumSeconds")),
            T.CalibrationSeconds, QuantumReachable};
        if (!R.Valid || !InRange(PhysicalKm, MaximumObservation)) return false;
        const RouteEstimate Estimate = EstimateRoute(RouteInput);
        T.ReferenceMinutes = Estimate.TotalMinutes;
        T.AllowedSeconds = T.ReferenceMinutes * 60. * R.Number(*Service, TEXT("deadline"), .01, 100.);
        if (!R.Valid || !InRange(T.ReferenceMinutes, MaximumObservation) || !InRange(Estimate.Flight.ManualKm, MaximumObservation))
            return false;
        const Rates ReferenceRates{T.BaseRate, T.TimeRate, T.ManualDistanceRate, T.LocalJumpRate, T.InterplanetaryJumpRate, 0.};
        T.ReferenceCost = Cents(LogisticsEconomy::TripCost(ReferenceRates, Estimate.Flight)) + T.Handling + T.InsurancePremium + T.MassCost;
        double Premium = 0.;
        const auto& Handling = R.Object(Config, TEXT("handlingPremium"));
        for (const auto& Tag : R.Array(*Cargo, TEXT("tags")))
            Premium += R.Number(Handling, *Tag->AsString());
        const double Labor = R.Number(Pricing, TEXT("labor"), 0., 10000.);
        const double DifficultyStep = R.Number(Pricing, TEXT("difficultyStep"), 0., 10.);
        const double Multiplier = R.Number(*Service, TEXT("multiplier"), .01, 10.);
        if (!R.Valid || !InRange(T.ReferenceMinutes, MaximumObservation)) return false;
        T.Reward = Quote(T.ReferenceCost / 100., T.ReferenceMinutes, T.Difficulty,
            Labor, DifficultyStep, Tiers[Tier-1], Multiplier, 1., Premium);
        Initial.Schema = SchemaVersion;
        Initial.OpeningBalance = Initial.Balance = Cents(R.Number(Config, TEXT("startingBalanceCR")));
        if (!R.Valid || !Initial.Valid()) return false;
        State = MoveTemp(Initial);
    }
    VesselId = Transport;
    VesselCapacityKg = MaxKg;
    VesselCapacityM3 = MaxM3;
    ServiceRadius = Radius;
    return true;
}

bool FAsterDelivery::Accept(const FString& Node, FString& Message)
{
    if (State.Schema != SchemaVersion || State.Stage != EDeliveryStage::Available || Node != State.Terms.Origin)
    {
        Message = TEXT("This offer can only be accepted at its dispatch terminal.");
        return false;
    }
    State.Stage = EDeliveryStage::Accepted;
    Message = TEXT("Contract accepted. Park the vessel nearby and confirm collection.");
    return true;
}

bool FAsterDelivery::Collect(const FString& Node, bool ParkedNearby, FString& Message)
{
    const auto& T = State.Terms;
    if (State.Stage != EDeliveryStage::Accepted || Node != T.Origin)
        Message = TEXT("No reserved shipment at this terminal.");
    else if (!ParkedNearby)
        Message = TEXT("Land the vessel within loading range of this terminal.");
    else if (T.MassKg > VesselCapacityKg || T.VolumeM3 > VesselCapacityM3)
        Message = TEXT("The vessel has insufficient cargo capacity.");
    else if (State.Balance < T.Handling + T.InsurancePremium + T.MassCost)
        Message = TEXT("Insufficient credits for pickup fees.");
    else
    {
        State.CargoInstanceId = T.Id + TEXT("/CARGO/01");
        State.CargoHolder = TerminalHolder(T.Origin, TEXT("PICKUP"));
        Transfer(VesselId);
        Post(T.Id + TEXT("/pickup"), -(T.Handling + T.InsurancePremium + T.MassCost));
        State.Stage = EDeliveryStage::InTransit;
        Message = TEXT("Cargo loaded. Proceed to the destination terminal.");
        return true;
    }
    return false;
}

bool FAsterDelivery::Deliver(const FString& Node, bool ParkedNearby, FString& Message)
{
    const auto& T = State.Terms;
    if (State.Stage != EDeliveryStage::InTransit || Node != T.Destination || State.CargoHolder.IsEmpty())
        Message = TEXT("No shipment can be delivered at this terminal.");
    else if (!ParkedNearby)
        Message = TEXT("Land the cargo vessel within unloading range of this terminal.");
    else
    {
        State.ActualTripCost = TripCost(State);
        State.DelayDeduction = ComputeDelay(State);
        Transfer(TerminalHolder(T.Destination, TEXT("DELIVERY")));
        Post(T.Id + TEXT("/settlement"), T.Reward - State.DelayDeduction - State.ActualTripCost);
        State.Stage = EDeliveryStage::Settled;
        const bool EarnedReward = State.DelayDeduction < T.Reward;
        State.Deliveries = EarnedReward ? 1 : 0;
        State.Reputation = EarnedReward ? T.DeliveryReputation : 0;
        Message = EarnedReward ? TEXT("Cargo accepted. Settlement has been posted.")
                               : TEXT("Cargo accepted after the failure threshold. The reward was forfeited.");
        return true;
    }
    return false;
}

void FAsterDelivery::Observe(double ElapsedSeconds, double FlightSeconds, double ManualKm,
    int32 LocalJumps, int32 InterplanetaryJumps)
{
    if (State.Stage != EDeliveryStage::Accepted && State.Stage != EDeliveryStage::InTransit) return;
    if (!InRange(ElapsedSeconds, MaximumObservation)) return;
    State.ElapsedSeconds = FMath::Min(MaximumObservation, State.ElapsedSeconds + ElapsedSeconds);
    if (State.Stage != EDeliveryStage::InTransit) return;
    if (InRange(FlightSeconds, ElapsedSeconds))
        State.FlightSeconds = FMath::Min(State.ElapsedSeconds, State.FlightSeconds + FlightSeconds);
    if (InRange(ManualKm, MaximumObservation))
        State.ManualKm = FMath::Min(MaximumObservation, State.ManualKm + ManualKm);
    if (LocalJumps > 0 && State.LocalJumps < MaximumObservation) ++State.LocalJumps;
    if (InterplanetaryJumps > 0 && State.InterplanetaryJumps < MaximumObservation) ++State.InterplanetaryJumps;
}

void FAsterDelivery::Transfer(const FString& Holder)
{
    auto& Event = State.Transfers.AddDefaulted_GetRef();
    Event.PreviousHolder = State.CargoHolder;
    Event.NewHolder = Holder;
    Event.ElapsedSeconds = State.ElapsedSeconds;
    State.CargoHolder = Holder;
}

void FAsterDelivery::Post(const FString& Key, int64 Amount)
{
    State.Balance += Amount;
    auto& Entry = State.Ledger.AddDefaulted_GetRef();
    Entry.Key = Key;
    Entry.Amount = Amount;
    Entry.BalanceAfter = State.Balance;
}

FString FAsterDelivery::Objective() const
{
    if (State.Stage == EDeliveryStage::Available || State.Stage == EDeliveryStage::Settled) return {};
    const bool InTransit = State.Stage == EDeliveryStage::InTransit;
    const double Remaining = State.Terms.AllowedSeconds - State.ElapsedSeconds;
    return FString::Printf(TEXT("%s  |  %s at %s  |  %.0f s %s"), *State.Terms.Id, InTransit ? TEXT("Deliver") : TEXT("Collect"),
        *(InTransit ? State.Terms.Destination : State.Terms.Origin), FMath::Abs(Remaining),
        Remaining >= 0. ? TEXT("remaining") : TEXT("late"));
}

FString FAsterDelivery::ExportTelemetry() const
{
    if (State.Stage != EDeliveryStage::Settled) return {};
    const auto Data = MakeShared<FJsonObject>();
    const auto& T = State.Terms;
    Data->SetStringField(TEXT("contract"), T.Id);
    Data->SetStringField(TEXT("origin"), T.Origin);
    Data->SetStringField(TEXT("destination"), T.Destination);
    Data->SetStringField(TEXT("cargo"), T.CargoId);
    Data->SetNumberField(TEXT("units"), T.Units);
    Data->SetNumberField(TEXT("difficulty"), T.Difficulty);
    Data->SetStringField(TEXT("service"), T.Service);
    Data->SetStringField(TEXT("insurance"), T.Insurance);
    Data->SetNumberField(TEXT("configVersion"), T.ConfigurationVersion);
    Data->SetNumberField(TEXT("physicalKm"), T.PhysicalKm);
    Data->SetBoolField(TEXT("quantumEligible"), T.QuantumEligible);
    Data->SetNumberField(TEXT("calibrationSeconds"), T.CalibrationSeconds);
    Data->SetNumberField(TEXT("referenceMinutes"), T.ReferenceMinutes);
    Data->SetNumberField(TEXT("referenceCostCents"), static_cast<double>(T.ReferenceCost));
    Data->SetNumberField(TEXT("allowedSeconds"), T.AllowedSeconds);
    Data->SetNumberField(TEXT("rewardCents"), static_cast<double>(T.Reward));
    Data->SetNumberField(TEXT("elapsedSeconds"), State.ElapsedSeconds);
    Data->SetNumberField(TEXT("flightSeconds"), State.FlightSeconds);
    Data->SetNumberField(TEXT("manualKm"), State.ManualKm);
    Data->SetNumberField(TEXT("localJumps"), State.LocalJumps);
    Data->SetNumberField(TEXT("interplanetaryJumps"), State.InterplanetaryJumps);
    Data->SetNumberField(TEXT("tripCostCents"), static_cast<double>(State.ActualTripCost));
    Data->SetNumberField(TEXT("pickupFeesCents"), static_cast<double>(-State.Ledger[0].Amount));
    Data->SetNumberField(TEXT("delayCents"), static_cast<double>(State.DelayDeduction));
    Data->SetNumberField(TEXT("profitCents"), static_cast<double>(State.Balance - State.OpeningBalance));
    FString Text;
    const auto Writer = TJsonWriterFactory<>::Create(&Text);
    if (!FJsonSerializer::Serialize(Data, Writer)) return {};
    const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Logistics"));
    IFileManager::Get().MakeDirectory(*Directory, true);
    const FString Path = FPaths::Combine(Directory,
        FPaths::MakeValidFileName(T.Id) + TEXT("-") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".json"));
    return FFileHelper::SaveStringToFile(Text, *Path) ? Path : FString();
}
