#pragma once

#include "CoreMinimal.h"

namespace MeridianLayout
{
    constexpr double AirportStationM=74.;
    constexpr double CityStationM=15000.;
    constexpr double QuarryEastM=CityStationM+6200.;
    constexpr double QuarryNorthM=1350.;

    inline double RailNorthM(double EastM)
    {
        const double Bend=FMath::Clamp((EastM-220.)/9400.,0.,1.);
        return -660.*FMath::Square(FMath::Sin(PI*Bend));
    }
}
