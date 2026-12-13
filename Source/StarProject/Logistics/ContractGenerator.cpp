#include "ContractGenerator.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <set>
#include <tuple>
#include <utility>

namespace LogisticsMarket
{
namespace
{
std::uint64_t Hash(std::uint32_t Seed, const std::string& Value)
{
    std::uint64_t Code = 14695981039346656037ull ^ Seed;
    for (unsigned char Character : Value) Code = (Code ^ Character) * 1099511628211ull;
    return Code;
}

std::uint64_t Draw(std::uint64_t& State, std::uint64_t Limit)
{
    State += 0x9e3779b97f4a7c15ull;
    std::uint64_t Value = State;
    Value = (Value ^ (Value >> 30)) * 0xbf58476d1ce4e5b9ull;
    Value = (Value ^ (Value >> 27)) * 0x94d049bb133111ebull;
    return (Value ^ (Value >> 31)) % Limit;
}

bool PositiveFinite(double Value) { return std::isfinite(Value) && Value > 0; }

int Capacity(double Capacity, double Unit, int Limit)
{
    // Round at the edge of a hold to absorb harmless decimal representation error.
    return static_cast<int>(std::min(static_cast<double>(Limit), std::floor((Capacity + 1.e-9) / Unit)));
}

const ServiceChoice* PickService(const Lane& Candidate, std::uint64_t& Random)
{
    std::vector<const ServiceChoice*> Valid;
    for (const auto& Item : Candidate.Services)
        if (!Item.Id.empty() && Item.Weight > 0) Valid.push_back(&Item);
    std::sort(Valid.begin(), Valid.end(), [](const auto* A, const auto* B) { return A->Id < B->Id; });
    std::uint64_t Total = 0;
    for (const auto* Item : Valid) Total += static_cast<unsigned>(Item->Weight);
    if (!Total) return nullptr;
    auto Ticket = Draw(Random, Total);
    for (const auto* Item : Valid)
    {
        const auto Weight = static_cast<unsigned>(Item->Weight);
        if (Ticket < Weight) return Item;
        Ticket -= Weight;
    }
    return nullptr;
}
}

int TransportDemand::Outstanding() const
{
    if (Requested <= 0 || Reserved < 0 || Offered < 0 || Reserved >= Requested) return 0;
    return std::max(0, Requested - Reserved - Offered);
}

int PackagingLimit(const Lane& Candidate, int Outstanding, int Supply, int MaxShipmentUnits)
{
    if (!Candidate.Feasible || Candidate.PackageUnits <= 0 || Candidate.MaxUnits <= 0 ||
        !PositiveFinite(Candidate.UnitKg) || !PositiveFinite(Candidate.UnitM3) ||
        !PositiveFinite(Candidate.VehicleKg) || !PositiveFinite(Candidate.VehicleM3)) return 0;
    const int Ceiling = std::min({Outstanding, Supply, MaxShipmentUnits, Candidate.MaxUnits});
    if (Ceiling <= 0) return 0;
    const int Fits = std::min(Capacity(Candidate.VehicleKg, Candidate.UnitKg, Ceiling),
        Capacity(Candidate.VehicleM3, Candidate.UnitM3, Ceiling));
    return Fits - (Fits % Candidate.PackageUnits);
}

const char* ReasonName(GenerationReason Reason)
{
    switch (Reason)
    {
        case GenerationReason::Planned: return "planned";
        case GenerationReason::NoDemand: return "noDemand";
        case GenerationReason::InsufficientStock: return "insufficientStock";
        case GenerationReason::NoFeasibleRoute: return "noFeasibleRoute";
        case GenerationReason::NoEligibleService: return "noEligibleService";
        case GenerationReason::CapacityLimited: return "capacityLimited";
        case GenerationReason::InvalidConfiguration: return "invalidConfiguration";
        case GenerationReason::InvalidInput: return "invalidInput";
    }
    return "invalidInput";
}

GenerationResult GenerateDetailed(const Snapshot& Input)
{
    GenerationResult Result;
    auto Stop = [&](GenerationReason Reason) { Result.Reason = Reason; return std::move(Result); };
    if (Input.MarketEpoch < 0 || !std::isfinite(Input.Now) || Input.Now < 0)
        return Stop(GenerationReason::InvalidInput);
    if (Input.OfferLimit < 0 || Input.MaxShipmentUnits <= 0)
        return Stop(GenerationReason::InvalidConfiguration);
    for (int I = 0; I < 5; ++I)
        if (!PositiveFinite(Input.SizeLimitsKg[I]) || (I && Input.SizeLimitsKg[I] <= Input.SizeLimitsKg[I-1]) ||
            Input.TierWeights[I] < 0) return Stop(GenerationReason::InvalidConfiguration);

    std::set<std::string> DemandIds;
    std::set<std::pair<std::string, std::string>> StockKeys;
    std::vector<int> Need, Supply;
    for (const auto& Demand : Input.Demands)
    {
        if (Demand.Id.empty() || Demand.Cargo.empty() || Demand.Destination.empty() || Demand.Requested < 0 ||
            Demand.Reserved < 0 || Demand.Offered < 0 || !std::isfinite(Demand.EarliestPickup) || !std::isfinite(Demand.RequiredDelivery) ||
            Demand.EarliestPickup < 0 || Demand.RequiredDelivery < 0 || !DemandIds.insert(Demand.Id).second)
            return Stop(GenerationReason::InvalidInput);
        Need.push_back(Demand.Outstanding());
        if (Need.back() > 0) ++Result.DemandsWithWork;
    }
    for (const auto& Stock : Input.Stocks)
    {
        if (Stock.Origin.empty() || Stock.Cargo.empty() || Stock.Available < 0 || Stock.Offered < 0 ||
            !StockKeys.emplace(Stock.Origin, Stock.Cargo).second) return Stop(GenerationReason::InvalidInput);
        Supply.push_back(std::max(0, Stock.Available - Stock.Offered));
    }

    std::vector<std::vector<std::size_t>> Options(Need.size());
    std::set<std::pair<std::size_t, std::size_t>> Lanes;
    for (std::size_t I = 0; I < Input.Lanes.size(); ++I)
    {
        const auto& Candidate = Input.Lanes[I];
        if (Candidate.Demand >= Need.size() || Candidate.Stock >= Supply.size() ||
            Candidate.Tier < 1 || Candidate.Tier > 5)
            return Stop(GenerationReason::InvalidInput);
        const auto& Demand = Input.Demands[Candidate.Demand];
        const auto& Stock = Input.Stocks[Candidate.Stock];
        if (Demand.Cargo != Stock.Cargo || Demand.Destination == Stock.Origin ||
            !Lanes.emplace(Candidate.Demand, Candidate.Stock).second) return Stop(GenerationReason::InvalidInput);
        if (!Need[Candidate.Demand] || Input.TierWeights[Candidate.Tier - 1] <= 0) continue;
        if (!Candidate.Feasible || !PositiveFinite(Candidate.DurationSeconds) ||
            (Demand.RequiredDelivery > 0 && std::max(Input.Now, Demand.EarliestPickup) +
                Candidate.DurationSeconds > Demand.RequiredDelivery))
        {
            ++Result.RouteBlocked;
            continue;
        }
        if (Supply[Candidate.Stock] <= 0)
        {
            ++Result.StockBlocked;
            continue;
        }
        if (std::none_of(Candidate.Services.begin(), Candidate.Services.end(),
            [](const auto& Choice) { return !Choice.Id.empty() && Choice.Weight > 0; }))
        {
            ++Result.ServiceBlocked;
            continue;
        }
        if (!PackagingLimit(Candidate, Need[Candidate.Demand], Supply[Candidate.Stock], Input.MaxShipmentUnits))
        {
            ++Result.CapacityBlocked;
            continue;
        }
        Options[Candidate.Demand].push_back(I);
    }

    std::vector<std::size_t> Active;
    for (std::size_t I = 0; I < Options.size(); ++I)
    {
        auto& Choices = Options[I];
        if (Choices.empty()) continue;
        std::sort(Choices.begin(), Choices.end(), [&](std::size_t A, std::size_t B) {
            const auto& X = Input.Lanes[A];
            const auto& Y = Input.Lanes[B];
            return std::tie(X.DurationSeconds, Input.Stocks[X.Stock].Origin) <
                std::tie(Y.DurationSeconds, Input.Stocks[Y.Stock].Origin);
        });
        Active.push_back(I);
    }
    const auto Seed = Input.Seed ^ static_cast<std::uint32_t>(Input.MarketEpoch) * 2654435761u;
    std::sort(Active.begin(), Active.end(), [&](std::size_t A, std::size_t B) {
        const auto& X = Input.Demands[A];
        const auto& Y = Input.Demands[B];
        if (X.Priority != Y.Priority) return X.Priority > Y.Priority;
        const auto XHash = Hash(Seed, X.Id) / static_cast<unsigned>(Input.TierWeights[Input.Lanes[Options[A][0]].Tier - 1]);
        const auto YHash = Hash(Seed, Y.Id) / static_cast<unsigned>(Input.TierWeights[Input.Lanes[Options[B][0]].Tier - 1]);
        return std::tie(XHash, X.Id) < std::tie(YHash, Y.Id);
    });

    std::map<std::string, int> NextOrdinal;
    auto& Out = Result.Plans;
    while (!Active.empty() && Out.size() < static_cast<std::size_t>(Input.OfferLimit))
    {
        std::vector<std::size_t> Next;
        for (const auto Index : Active)
        {
            const auto& Demand = Input.Demands[Index];
            for (const auto LaneIndex : Options[Index])
            {
                const auto& Candidate = Input.Lanes[LaneIndex];
                auto& Free = Supply[Candidate.Stock];
                const int Quantity = PackagingLimit(Candidate, Need[Index], Free, Input.MaxShipmentUnits);
                if (!Quantity) continue;
                const auto& Origin = Input.Stocks[Candidate.Stock].Origin;
                const int Ordinal = NextOrdinal[Origin];
                auto Random = Hash(Seed, Demand.Id + "/" + Origin + "/" + std::to_string(Ordinal));
                const auto* Service = PickService(Candidate, Random);
                if (!Service) continue;
                ++NextOrdinal[Origin];
                const double Mass = Quantity * Candidate.UnitKg;
                const int Size = static_cast<int>(std::lower_bound(std::begin(Input.SizeLimitsKg),
                    std::end(Input.SizeLimitsKg), Mass) - std::begin(Input.SizeLimitsKg));
                const auto Id = "FR/" + Origin + "/" + std::to_string(Input.MarketEpoch) + "/" +
                    (Ordinal < 10 ? "0" : "") + std::to_string(Ordinal);
                Out.push_back({Id, Service->Id, LaneIndex, Quantity, Size, Need[Index], Free});
                Need[Index] -= Quantity;
                Free -= Quantity;
                if (Need[Index] > 0) Next.push_back(Index);
                break;
            }
            if (Out.size() == static_cast<std::size_t>(Input.OfferLimit)) break;
        }
        Active = std::move(Next);
    }
    if (!Out.empty()) Result.Reason = GenerationReason::Planned;
    else if (Result.DemandsWithWork > 0 && Input.OfferLimit > 0)
    {
        if (Result.CapacityBlocked) Result.Reason = GenerationReason::CapacityLimited;
        else if (Result.ServiceBlocked) Result.Reason = GenerationReason::NoEligibleService;
        else if (Result.StockBlocked || Input.Stocks.empty()) Result.Reason = GenerationReason::InsufficientStock;
        else if (Result.RouteBlocked || Input.Lanes.empty()) Result.Reason = GenerationReason::NoFeasibleRoute;
    }
    return Result;
}

std::vector<PlannedOffer> Generate(const Snapshot& Input)
{
    return GenerateDetailed(Input).Plans;
}
}
