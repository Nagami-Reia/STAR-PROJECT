#pragma once
#include "CoreMinimal.h"

struct FSurveyEclipse
{
    FString Observer,Occluder;
    double Begin,Peak,End,Depth;
};

const TArray<FSurveyEclipse>& SurveyEventCalendar();
