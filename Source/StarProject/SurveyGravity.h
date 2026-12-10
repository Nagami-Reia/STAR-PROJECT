#pragma once

#include "CoreMinimal.h"

enum class ESurveyGravity { Space, Planet, Cabin, Dock, Habitat, Lift, Train };

struct FSurveyGravity
{
    ESurveyGravity Zone = ESurveyGravity::Space;
    FVector Up = FVector::UpVector;
    double Acceleration = 0.; // cm/s², towards -Up
    int Region = INDEX_NONE;
    static constexpr double Standard = 981.;
    static void MoveOnDeck(double& EyeZ,double& Speed,double FloorEyeZ,double CeilingEyeZ,bool Jump,double Dt);
};
