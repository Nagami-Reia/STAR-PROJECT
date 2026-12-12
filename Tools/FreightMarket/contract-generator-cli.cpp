#include "../../Source/StarProject/Logistics/ContractGenerator.h"

#include <iostream>

int main()
{
    using namespace LogisticsMarket;
    Snapshot Input;
    std::cin >> Input.Seed >> Input.MarketEpoch >> Input.OfferLimit >> Input.MaxShipmentUnits >> Input.Now;
    for (auto& Weight : Input.TierWeights) std::cin >> Weight;
    for (auto& Limit : Input.SizeLimitsKg) std::cin >> Limit;
    std::size_t Demands = 0, Stocks = 0, Lanes = 0;
    std::cin >> Demands >> Stocks >> Lanes;
    if (!std::cin || Demands > 10000 || Stocks > 10000 || Lanes > 50000) return 2;
    Input.Demands.resize(Demands);
    Input.Stocks.resize(Stocks);
    Input.Lanes.resize(Lanes);
    for (auto& Record : Input.Demands)
    {
        int Source = 0;
        std::cin >> Record.Id >> Record.Cargo >> Record.Destination >> Source >> Record.Requested >>
            Record.Reserved >> Record.Offered >> Record.Priority >> Record.EarliestPickup >>
            Record.RequiredDelivery >> Record.WorldStateVersion;
        if (!std::cin || Source < 0 || Source > static_cast<int>(DemandSource::ReturnLogistics)) return 2;
        Record.Source = static_cast<DemandSource>(Source);
    }
    for (auto& Record : Input.Stocks)
        std::cin >> Record.Origin >> Record.Cargo >> Record.Available >> Record.Offered;
    for (auto& Candidate : Input.Lanes)
    {
        std::size_t Services = 0;
        std::cin >> Candidate.Demand >> Candidate.Stock >> Candidate.UnitKg >> Candidate.UnitM3 >>
            Candidate.VehicleKg >> Candidate.VehicleM3 >> Candidate.DurationSeconds >> Candidate.Tier >>
            Candidate.PackageUnits >> Candidate.MaxUnits >> Candidate.Feasible >> Services;
        if (!std::cin || Services > 7) return 2;
        Candidate.Services.resize(Services);
        for (auto& Service : Candidate.Services) std::cin >> Service.Id >> Service.Weight;
    }
    if (!std::cin) return 2;
    const auto Result = GenerateDetailed(Input);
    std::cout << ReasonName(Result.Reason) << ' ' << Result.DemandsWithWork << ' ' << Result.StockBlocked <<
        ' ' << Result.RouteBlocked << ' ' << Result.ServiceBlocked << ' ' << Result.CapacityBlocked << '\n';
    for (const auto& Offer : Result.Plans)
        std::cout << Offer.Id << ' ' << Offer.Service << ' ' << Offer.LaneIndex << ' ' << Offer.Quantity <<
            ' ' << Offer.SizeIndex << ' ' << Offer.OutstandingBefore << ' ' << Offer.OriginBefore << '\n';
}
