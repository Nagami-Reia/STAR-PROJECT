#include "../../Source/StarProject/Logistics/EconomyModel.h"

#include <iomanip>
#include <iostream>

int main()
{
    using namespace LogisticsEconomy;
    Rates RatesForTrip{};
    RouteInputs Route{};
    Travel Observed{};
    double Mass, Volume, Density, Handling, Insurance, Value, Tier, Service, Labor, Step, Premium;
    double Deadline, Elapsed, AlternateBase, AlternateWeight;
    double Thresholds[4], Fractions[4];
    int Difficulty;

    std::cout << std::setprecision(17);
    while (std::cin >> RatesForTrip.Base >> RatesForTrip.Time >> RatesForTrip.ManualDistance
        >> RatesForTrip.LocalJump >> RatesForTrip.InterplanetaryJump >> RatesForTrip.Mass
        >> Route.PhysicalKm >> Route.MinimumManualKm >> Route.QuantumManualKm >> Route.ManualKmPerMinute
        >> Route.ApproachMinutes >> Route.HandlingMinutes >> Route.QuantumSeconds >> Route.CalibrationSeconds >> Route.QuantumReachable
        >> Mass >> Volume >> Density >> Handling >> Insurance >> Value >> Tier >> Service >> Labor >> Step >> Premium
        >> Deadline >> Elapsed >> AlternateBase >> AlternateWeight >> Difficulty
        >> Observed.Minutes >> Observed.ManualKm >> Observed.LocalJumps >> Observed.InterplanetaryJumps
        >> Thresholds[0] >> Thresholds[1] >> Thresholds[2] >> Thresholds[3]
        >> Fractions[0] >> Fractions[1] >> Fractions[2] >> Fractions[3])
    {
        const auto Estimate = EstimateRoute(Route);
        const double Billable = ChargeableKg(Mass, Volume, Density);
        const Money Pickup = Cents(Handling) + Cents(Cents(Value) / 100. * Insurance) + Cents(Billable * RatesForTrip.Mass);
        const Money Cost = Cents(TripCost(RatesForTrip, Estimate.Flight)) + Pickup;
        const double Allowed = Estimate.TotalMinutes * 60. * Deadline;
        const Money Reward = Quote(Cost / 100., Estimate.TotalMinutes, Difficulty, Labor, Step, Tier, Service, 1., Premium);
        const Money Alternate = AlternateQuote(Cost / 100., Billable, AlternateBase, AlternateWeight, Tier, Service, 1., Premium);
        const Money ActualTrip = Cents(TripCost(RatesForTrip, Observed));
        const Money Late = Delay(Reward, Elapsed - Allowed, Thresholds, Fractions);
        std::cout << Estimate.TotalMinutes << ' ' << Cost << ' ' << Allowed << ' ' << Pickup << ' ' << Reward << ' '
            << Alternate << ' ' << Late << ' ' << ActualTrip << ' ' << Reward - Pickup - ActualTrip - Late << '\n';
    }
}
