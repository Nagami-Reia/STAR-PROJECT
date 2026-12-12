#pragma once

// Portable offer planning. Adapters supply positive stock, demand, feasible
// route and vehicle data. Publishing and accepting offers remain runtime jobs.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace LogisticsMarket
{
enum class DemandSource
{
    InventoryResupply, ProductionOutput, ConsumerOrder, ScheduledShipment,
    EquipmentReplacement, EmergencyRequest, Redistribution, ReturnLogistics
};

struct TransportDemand
{
    std::string Id, Cargo, Destination;
    DemandSource Source = DemandSource::InventoryResupply;
    int Requested = 0, Reserved = 0, Offered = 0;
    int Priority = 0;
    double EarliestPickup = 0, RequiredDelivery = 0;
    std::uint32_t WorldStateVersion = 0;

    int Outstanding() const;
};

struct OriginStock
{
    std::string Origin, Cargo;
    int Available = 0, Offered = 0;
};

struct ServiceChoice
{
    std::string Id;
    int Weight = 0;
};

struct Lane
{
    std::size_t Demand = 0, Stock = 0;
    double UnitKg = 0, UnitM3 = 0;
    double VehicleKg = 0, VehicleM3 = 0;
    double DurationSeconds = 0;
    int Tier = 0, PackageUnits = 1, MaxUnits = 0;
    bool Feasible = false;
    std::vector<ServiceChoice> Services;
};

struct Snapshot
{
    std::uint32_t Seed = 0;
    int MarketEpoch = 0, OfferLimit = 0, MaxShipmentUnits = 0;
    double Now = 0;
    int TierWeights[5] = {45, 30, 15, 8, 2};
    double SizeLimitsKg[5] = {5, 25, 100, 500, 2000};
    std::vector<TransportDemand> Demands;
    std::vector<OriginStock> Stocks;
    std::vector<Lane> Lanes;
};

struct PlannedOffer
{
    std::string Id, Service;
    std::size_t LaneIndex = 0;
    int Quantity = 0, SizeIndex = 0, OutstandingBefore = 0, OriginBefore = 0;
};

enum class GenerationReason
{
    Planned, NoDemand, InsufficientStock, NoFeasibleRoute, NoEligibleService, CapacityLimited,
    InvalidConfiguration, InvalidInput
};

struct GenerationResult
{
    std::vector<PlannedOffer> Plans;
    GenerationReason Reason = GenerationReason::NoDemand;
    int DemandsWithWork = 0;
    int StockBlocked = 0;
    int RouteBlocked = 0;
    int ServiceBlocked = 0;
    int CapacityBlocked = 0;
};

const char* ReasonName(GenerationReason Reason);
GenerationResult GenerateDetailed(const Snapshot& Input);
int PackagingLimit(const Lane& Candidate, int Outstanding, int Supply, int MaxShipmentUnits);
std::vector<PlannedOffer> Generate(const Snapshot& Input);
}
