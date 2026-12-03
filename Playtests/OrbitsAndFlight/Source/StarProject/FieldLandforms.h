#pragma once
#include "CoreMinimal.h"
#include "SurveySystemCoordinates.h"

namespace FieldLandforms
{
    FVector2D DepositLine(ESurveyBody Body,int Strand,double Along);
    double Relief(ESurveyBody Body,double EastM,double NorthM);
    FLinearColor ExposedColor(ESurveyBody Body,double EastM,double NorthM,double HeightM,FLinearColor Background);
}
