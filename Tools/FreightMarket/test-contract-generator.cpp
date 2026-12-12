#include "../../Source/StarProject/Logistics/ContractGenerator.h"
#include "../../Source/StarProject/Logistics/MarketRegistry.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace LogisticsMarket;

namespace
{
Snapshot Example()
{
    Snapshot Data;
    Data.Seed = 907;
    Data.MarketEpoch = 12;
    Data.Now = 100;
    Data.OfferLimit = 12;
    Data.MaxShipmentUnits = 5;
    Data.Stocks = {{"hub-a", "MEC02", 11, 3}, {"hub-b", "MEC02", 9, 1}};
    Data.Demands = {
        {"stock/mine-a/MEC02", "MEC02", "mine-a", DemandSource::InventoryResupply, 15, 2, 1, 100, 100, 1400, 7},
        {"stock/mine-b/MEC02", "MEC02", "mine-b", DemandSource::InventoryResupply, 14, 3, 1, 85, 100, 1400, 7},
        {"stock/mine-c/MEC02", "MEC02", "mine-c", DemandSource::InventoryResupply, 10, 0, 0, 50, 100, 120, 7}};
    const std::vector<ServiceChoice> Services = {{"Economy", 25}, {"Standard", 40}, {"Critical", 0}};
    for (std::size_t Demand = 0; Demand < Data.Demands.size(); ++Demand)
        for (std::size_t Stock = 0; Stock < Data.Stocks.size(); ++Stock)
            Data.Lanes.push_back({Demand, Stock, 30, .12, 750, .49, Stock ? 530. : 460., 2, 2, 5, true, Services});
    return Data;
}

std::vector<std::string> Fingerprint(const Snapshot& Data)
{
    std::vector<std::string> Fingerprints;
    for (const auto& Offer : Generate(Data))
    {
        const auto& Lane = Data.Lanes[Offer.LaneIndex];
        Fingerprints.push_back(Offer.Id + '/' + Offer.Service + '/' + Data.Demands[Lane.Demand].Id + '/' +
            std::to_string(Offer.Quantity));
    }
    return Fingerprints;
}

void CheckBudget(const Snapshot& Data, const std::vector<PlannedOffer>& Offers)
{
    std::set<std::string> Seen;
    std::map<std::size_t, int> ListedDemand;
    std::map<std::size_t, int> ListedStock;
    for (const auto& Offer : Offers)
    {
        const auto& Lane = Data.Lanes[Offer.LaneIndex];
        const auto& Need = Data.Demands[Lane.Demand];
        const auto& Stock = Data.Stocks[Lane.Stock];
        assert(Seen.insert(Offer.Id).second);
        assert(Offer.OutstandingBefore == Need.Outstanding() - ListedDemand[Lane.Demand]);
        assert(Offer.OriginBefore == Stock.Available - Stock.Offered - ListedStock[Lane.Stock]);
        assert(Offer.Quantity > 0 && Offer.Quantity % Lane.PackageUnits == 0);
        assert(Offer.Quantity <= PackagingLimit(Lane, Offer.OutstandingBefore, Offer.OriginBefore, Data.MaxShipmentUnits));
        assert((ListedDemand[Lane.Demand] += Offer.Quantity) <= Need.Outstanding());
        assert((ListedStock[Lane.Stock] += Offer.Quantity) <= Stock.Available - Stock.Offered);
    }
}

void Stress(int Count)
{
    Snapshot Data;
    Data.Seed = 42;
    Data.OfferLimit = Count;
    Data.MaxShipmentUnits = 4;
    Data.Stocks.push_back({"hub", "MEC02", Count * 4, 0});
    for (int I = 0; I < Count; ++I)
    {
        const auto Node = "mine-" + std::to_string(I);
        Data.Demands.push_back({"stock/" + Node + "/MEC02", "MEC02", Node, DemandSource::InventoryResupply, 4, 0, 0, 55});
        Data.Lanes.push_back({Data.Demands.size() - 1, 0, 30, .12, 750, 4, 460, 2, 1, 4, true, {{"Standard", 40}}});
    }
    const auto Start = std::chrono::steady_clock::now();
    const auto Offers = Generate(Data);
    const auto Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count();
    assert(Offers.size() == static_cast<std::size_t>(Count));
    CheckBudget(Data, Offers);
    std::cout << Count << " simultaneous fixture offers: " << Ms << " ms\n";
}
}

int main()
{
    auto Data = Example();
    const auto Offers = Generate(Data);
    CheckBudget(Data, Offers);
    assert(Offers.size() == 4);
    for (const auto& Offer : Offers)
    {
        assert(Offer.Quantity == 4 && Offer.SizeIndex == 3 && Offer.Service != "Critical");
        assert(Data.Lanes[Offer.LaneIndex].Demand != 2);
    }
    const auto Baseline = Fingerprint(Data);
    std::reverse(Data.Lanes.begin(), Data.Lanes.end());
    for (auto& Lane : Data.Lanes) std::reverse(Lane.Services.begin(), Lane.Services.end());
    assert(Fingerprint(Data) == Baseline);
    std::swap(Data.Demands[0], Data.Demands[1]);
    for (auto& Lane : Data.Lanes)
        if (Lane.Demand < 2) Lane.Demand = 1 - Lane.Demand;
    assert(Fingerprint(Data) == Baseline);
    ++Data.MarketEpoch;
    assert(Fingerprint(Data) != Baseline);
    Data.Demands.push_back(Data.Demands.front());
    assert(Generate(Data).empty());
    Data = Example();
    Data.Stocks.push_back(Data.Stocks.front());
    assert(Generate(Data).empty());
    Data = Example();
    Data.Lanes.push_back(Data.Lanes.front());
    assert(Generate(Data).empty());
    Data = Example();
    Data.SizeLimitsKg[2] = 15;
    assert(Generate(Data).empty());

    Lane Unit = Example().Lanes.front();
    Unit.UnitKg = .1;
    Unit.UnitM3 = .1;
    Unit.VehicleKg = .3;
    Unit.VehicleM3 = .3;
    Unit.PackageUnits = 1;
    assert(PackagingLimit(Unit, 5, 5, 5) == 3);
    Unit.VehicleKg = .21;
    assert(PackagingLimit(Unit, 5, 5, 5) == 2);
    Unit.VehicleKg = .3;
    Unit.VehicleM3 = .21;
    assert(PackagingLimit(Unit, 5, 5, 5) == 2);
    Unit.VehicleM3 = std::numeric_limits<double>::quiet_NaN();
    assert(PackagingLimit(Unit, 5, 5, 5) == 0);
    Unit = Example().Lanes.front();
    Unit.Feasible = false;
    assert(PackagingLimit(Unit, 5, 5, 5) == 0);
    Data = Example();
    for (auto& Lane : Data.Lanes) Lane.Services = {{"Standard", 0}};
    assert(Generate(Data).empty());
    Data = Example();
    Data.Demands[0].EarliestPickup = 1000;
    for (const auto& Offer : Generate(Data)) assert(Data.Lanes[Offer.LaneIndex].Demand != 0);
    {
        auto Diagnostic = Example();
        for (auto& Demand : Diagnostic.Demands) Demand.Requested = Demand.Reserved;
        assert(GenerateDetailed(Diagnostic).Reason == GenerationReason::NoDemand);
        Diagnostic = Example();
        for (auto& Stock : Diagnostic.Stocks) Stock.Available = Stock.Offered;
        assert(GenerateDetailed(Diagnostic).Reason == GenerationReason::InsufficientStock);
        Diagnostic = Example();
        for (auto& Candidate : Diagnostic.Lanes) Candidate.Feasible = false;
        assert(GenerateDetailed(Diagnostic).Reason == GenerationReason::NoFeasibleRoute);
        Diagnostic = Example();
        for (auto& Candidate : Diagnostic.Lanes) Candidate.Services.clear();
        assert(GenerateDetailed(Diagnostic).Reason == GenerationReason::NoEligibleService);
        Diagnostic = Example();
        for (auto& Candidate : Diagnostic.Lanes) Candidate.VehicleM3 = .01;
        assert(GenerateDetailed(Diagnostic).Reason == GenerationReason::CapacityLimited);
        Diagnostic = Example();
        Diagnostic.SizeLimitsKg[0] = 60;
        assert(GenerateDetailed(Diagnostic).Reason == GenerationReason::InvalidConfiguration);
        Diagnostic = Example();
        Diagnostic.Demands.push_back(Diagnostic.Demands[0]);
        assert(GenerateDetailed(Diagnostic).Reason == GenerationReason::InvalidInput);
    }

    auto RegistryReplay = [](long long NextSerial) {
        std::vector<std::string> Ids;
        int LastEpoch = -1;
        const auto Snapshot = Example();
        for (bool Dirty : {true, false, true, true}) {
            if (!NeedsMarketReview(LastEpoch, Snapshot.MarketEpoch, Dirty)) continue;
            LastEpoch = Snapshot.MarketEpoch;
            const auto Plans = Generate(Snapshot);
            assert(!Plans.empty());
            long long Serial = 0;
            assert(AllocatePublishedSerial(NextSerial, Serial));
            assert(Plans[0].Id != PublishedOfferId(Serial));
            Ids.push_back(PublishedOfferId(Serial));
        }
        return Ids;
    };
    assert((RegistryReplay(16) == std::vector<std::string>{"FMR/16", "FMR/17", "FMR/18"}));
    assert(RegistryReplay(16) == RegistryReplay(16));
    assert(RegistryReplay(19).front() == "FMR/19");
    long long NextSerial = std::numeric_limits<long long>::max(), Serial = 0;
    assert(!AllocatePublishedSerial(NextSerial, Serial));
    std::cout << "Structured diagnostics and portable market scheduling / identity replay passed.\n";
    std::cout << "Contract generator replay, demand, stock, packaging, timing and route gates passed.\n";
    for (const int Count : {100, 1000, 10000}) Stress(Count);
}
