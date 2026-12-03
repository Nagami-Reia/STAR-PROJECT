#pragma once

#include "CoreMinimal.h"

class SWidget;

TSharedRef<SWidget> MakeSurveyReportView(bool bFiled, FText Coordinates, TFunction<FText(FName)> GetCopy,
    TFunction<bool(int32)> Submit, FSimpleDelegate Close);
