#pragma once
#include "CoreMinimal.h"
#include "SurveyAirframe.generated.h"

// Instrumented survey launch. Proper acceleration excludes the local gravitational field.
USTRUCT()
struct FSurveyAirframe
{
    GENERATED_BODY()
    UPROPERTY() double SkinK=284.;
    UPROPERTY() double Spar=1.;
    UPROPERTY() double CrewReserve=1.;
    double NormalG=0.;
    double HeatFluxWM2=0.;
    double ImpactKJ=0.;

    void Step(double Density,double AirK,double Airspeed,double SolarWM2,double UpAcceleration,double Dt);
    static double ClosingSpeed(FVector CentreVelocityMS,FVector AngularRadS,FVector LeverM,FVector SurfaceVelocityMS,FVector Normal);
    void Touchdown(double NormalMS,double MassKg,double Gear);
    void Service(double Seconds);
    double ControlAuthority() const;
    bool Valid() const;
};
