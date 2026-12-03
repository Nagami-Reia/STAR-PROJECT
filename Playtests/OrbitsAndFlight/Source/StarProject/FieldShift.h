#pragma once
#include "CoreMinimal.h"
#include "SurveySystemCoordinates.h"

class AActor;
namespace FieldShift
{
    bool Dress(AActor& District,ESurveyBody Body,TFunctionRef<double(double,double)> Ground);
}
