#pragma once

#include "CoreMinimal.h"
#include "SurveySystemCoordinates.h"
#include "SurveyWeather.h"

class APlayerController;
struct FSurveyPilotLog;

namespace SurveyFlight
{
    constexpr double MassKg=3200.;
    constexpr double OrbitalEntryM=250000.;
    constexpr double OrbitalReturnM=180000.;

    struct FControls
    {
        double Throttle=0.;
        bool Boost=false, Precision=false, Brake=false, SpeedBrake=false, DampRates=true;
        FVector Stick=FVector::ZeroVector;       // right roll, nose up, right yaw
        FVector Translation=FVector::ZeroVector; // forward, right, up
    };

    struct FLoads
    {
        FVector Acceleration=FVector::ZeroVector; // world m/s²
        FVector AerodynamicAngularAcceleration=FVector::ZeroVector;
        double Main=0., Lift=0.;
    };

    void MoveThrottle(double& Throttle,bool& Boost,bool Increase,bool Decrease,double Dt);
    FControls Read(APlayerController& PC,FSurveyPilotLog& Pilot,FVector2D Look,double Dt,bool Input=true);
    SurveyWeather::FReading StandardAir(ESurveyBody Body,FVector PositionM);
    FVector SystemGravity(FVector PositionM);
    FLoads Loads(FQuat Hull,FVector Velocity,FVector Gravity,const SurveyWeather::FReading& Air,
        const FControls& Controls,double Gear,bool Armed,double Dt);
    FVector AngularAcceleration(FQuat Hull,FVector Spin,const FControls& Controls,bool Supported);
}
