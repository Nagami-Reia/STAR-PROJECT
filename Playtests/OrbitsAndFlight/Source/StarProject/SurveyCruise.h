#pragma once
#include "SurveyEphemeris.h"

namespace SurveyCruise
{
    // A flight between two fixed surface sites has a range-scaled speed ceiling in clear space.
    double PlannedSeconds(double RangeM);
    double LeadSeconds(double DepartureRangeM,double RemainingM);
    bool Step(SurveyEphemeris::FState& Ship, double DepartureRangeM, const SurveyEphemeris::FState& Destination,
        const FVector& PredictedM, ESurveyBody DestinationBody, double Seconds, double Dt);
    void Brake(SurveyEphemeris::FState& Ship, const FVector& RestVelocity, double SpeedChangeMS2, double Dt);
}
