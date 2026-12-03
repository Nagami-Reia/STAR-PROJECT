#pragma once
#include "CoreMinimal.h"
#include "SurveySystemCoordinates.h"

namespace FieldDebris
{
    void Install(AActor& District,ESurveyBody Body,TFunctionRef<double(double,double)> HeightM);
}
