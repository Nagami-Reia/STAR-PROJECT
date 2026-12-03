#pragma once

#include "CoreMinimal.h"
#include "SurveySystemCoordinates.h"
#include "SurveyWeather.h"
#include "SurveyLaunch.h"

class APlayerController;
struct FSurveyPilotLog;

namespace SurveyFlight
{
    constexpr double MassKg=SurveyLaunch::FullKg;
    constexpr double OrbitalEntryM=250000.;
    constexpr double OrbitalReturnM=180000.;

    struct FControls
    {
        double Throttle=0.;
        bool Boost=false, Precision=false, Brake=false, SpeedBrake=false, DampRates=true;
        bool SurfaceAssist=false, PropulsionEnabled=true;
        double VehicleKg=MassKg, WingHeightM=1.e9;
        FVector SurfaceUp=FVector::UpVector;
        FVector Stick=FVector::ZeroVector;       // right roll, nose up, right yaw
        FVector Translation=FVector::ZeroVector; // forward, right, up
    };

    struct FLoads
    {
        FVector Acceleration=FVector::ZeroVector; // world m/s²
        FVector AerodynamicAngularAcceleration=FVector::ZeroVector;
        FVector Jets=FVector::ZeroVector;
        double Main=0., Lift=0.;
        double DrawPropellant(double& RemainingKg,double VehicleKg,double Dt,double AttitudeForceN=0.);
    };

    void MoveThrottle(double& Throttle,bool& Boost,bool Increase,bool Decrease,double Dt);
    FControls Read(APlayerController& PC,FSurveyPilotLog& Pilot,FVector2D Look,double Dt,bool Input=true);
    FControls ReadDocking(APlayerController& PC,FVector2D Look,double Dt,bool Input);
    FVector DockingAcceleration(FVector StationVelocity,const FControls& Controls,double RangeM);
    SurveyWeather::FReading StandardAir(ESurveyBody Body,FVector PositionM);
    SurveyWeather::FReading AirAbove(ESurveyBody Body,FVector BodyPositionM);
    FVector SystemGravity(FVector PositionM,double Seconds);
    FLoads Loads(FQuat Hull,FVector Velocity,FVector Gravity,const SurveyWeather::FReading& Air,
        const FControls& Controls,double Gear,bool Armed,double Dt);
    FVector AngularAcceleration(FQuat Hull,FVector Spin,const FControls& Controls,bool Supported);
}
