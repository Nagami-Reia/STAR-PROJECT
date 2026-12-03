#pragma once

#include "CoreMinimal.h"
#include "SurveySystemCoordinates.h"

// Heliocentric J2000 states use metres and SI seconds after the survey epoch.
namespace SurveyEphemeris
{
    struct FState
    {
        FVector PositionM = FVector::ZeroVector;
        FVector VelocityMS = FVector::ZeroVector;
    };

    struct FBody
    {
        double Mu = 0., RadiusM = 0., SemiMajorM = 0., PeriodS = 0.;
        FVector Pole = FVector::ZAxisVector;
        double PrimeRad = 0., Albedo = 0.;
    };

    const FBody& Body(ESurveyBody Id);
    double StarMu();
    double StarRadiusM();
    double LuminosityW();
    double Duration();
    FState Planet(ESurveyBody Id, double Seconds);
    FState StationRelative(double Seconds);
    FQuat BodyRotation(ESurveyBody Id, double Seconds);
    FState FromBody(ESurveyBody Id, const FState& Local, double Seconds);
    FState InBody(ESurveyBody Id, const FState& System, double Seconds);
    FVector Gravity(const FVector& PositionM, double Seconds);
    FVector GravityInBody(ESurveyBody Id, const FState& Local, double Seconds);
    ESurveyBody ReferenceAt(const FVector& PositionM, double Seconds);
    double SunFraction(const FVector& EyeM, double Seconds);
    double Flux(const FVector& EyeM);
    // Ratio of reflected irradiance on a receiver facing a diffuse spherical body to that body's solar irradiance.
    double DiffuseReflection(double BondAlbedo,double RangeInRadii,double PhaseCosine);
    constexpr double PhotopicLumensPerWatt=9.83058787;
}
