#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace LogisticsEconomy
{
using Money = std::int64_t;

inline Money Cents(double Credits)
{
    return static_cast<Money>(std::llround(Credits * 100.0));
}

struct Rates
{
    double Base, Time, ManualDistance, LocalJump, InterplanetaryJump, Mass;
    double Vehicle = 0.0;
};

struct Travel
{
    double Minutes, ManualKm;
    int LocalJumps, InterplanetaryJumps;
};

inline double TripCost(const Rates& R, const Travel& T)
{
    return R.Base + R.Time * T.Minutes + R.ManualDistance * T.ManualKm
        + R.LocalJump * T.LocalJumps + R.InterplanetaryJump * T.InterplanetaryJumps + R.Vehicle;
}

struct RouteInputs
{
    double PhysicalKm, MinimumManualKm, QuantumManualKm, ManualKmPerMinute;
    double ApproachMinutes, HandlingMinutes, QuantumSeconds, CalibrationSeconds;
    bool QuantumReachable;
};

struct RouteEstimate
{
    Travel Flight;
    double TotalMinutes;
};

inline RouteEstimate EstimateRoute(const RouteInputs& R)
{
    const double ManualKm = R.QuantumReachable ? R.QuantumManualKm : std::max(R.MinimumManualKm, R.PhysicalKm);
    const double QuantumMinutes = R.QuantumReachable ? (R.QuantumSeconds + R.CalibrationSeconds) / 60.0 : 0.0;
    const double FlightMinutes = R.ApproachMinutes + ManualKm / R.ManualKmPerMinute + QuantumMinutes;
    return {{FlightMinutes, ManualKm, R.QuantumReachable ? 1 : 0, 0}, FlightMinutes + R.HandlingMinutes};
}

inline double ChargeableKg(double Mass, double Volume, double VolumeDensity)
{
    return std::max(Mass, Volume * VolumeDensity);
}

inline double DifficultyScore(const double* Dimensions, const double* Weights)
{
    double Score = 0.0;
    double Total = 0.0;
    for (int I = 0; I < 5; ++I)
    {
        const double Weight = std::max(0.0, Weights[I]);
        Score += Weight * std::clamp(Dimensions[I], 0.0, 1.0);
        Total += Weight;
    }
    return Total > 0.0 ? 100.0 * Score / Total : 0.0;
}

inline int DifficultyTier(double Score, const double* Thresholds)
{
    int Tier = 1;
    while (Tier < 5 && Score > Thresholds[Tier - 1]) ++Tier;
    return Tier;
}

inline int InventoryNeed(int Target, int Current, int Incoming, int Space)
{
    return std::max(0, std::min(Space, Target - Current) - Incoming);
}

inline Money Quote(double ReferenceCost, double Minutes, int Difficulty, double Labor, double DifficultyStep,
    double Tier, double Service, double Market, double Premium)
{
    const double Margin = Minutes * Labor * (1.0 + DifficultyStep * (Difficulty - 1));
    return Cents(ReferenceCost + Margin * Tier * Service * Market + Premium);
}

inline Money AlternateQuote(double ReferenceCost, double ChargeableMass, double BaseMargin,
    double WeightRate, double Tier, double Service, double Market, double Premium)
{
    return Cents(ReferenceCost + (BaseMargin + WeightRate * ChargeableMass) * Tier * Service * Market + Premium);
}

inline Money SettlementCash(Money Reward, Money DelayCharge, Money LiabilityCharge, Money Allocated, Money Prepaid)
{
    return Reward - DelayCharge - LiabilityCharge - (Allocated - Prepaid);
}

inline Money ThroughShare(Money Total, double CumulativeWeight, double TotalWeight)
{
    if (TotalWeight <= 0.0) return 0;
    return static_cast<Money>(std::llround(Total * std::clamp(CumulativeWeight / TotalWeight, 0.0, 1.0)));
}

inline Money Liability(Money Value, double Condition, double Rate, Money Cap)
{
    return std::min(Cap, static_cast<Money>(std::llround(Value * (1.0 - std::clamp(Condition, 0.0, 1.0)) * Rate)));
}

inline Money Delay(Money Reward, double LateSeconds, const double* Thresholds, const double* Fractions)
{
    for (int I = 3; I >= 0; --I)
        if (LateSeconds > Thresholds[I])
            return static_cast<Money>(std::llround(Reward * Fractions[I]));
    return 0;
}
}
