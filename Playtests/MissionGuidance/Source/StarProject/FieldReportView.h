#pragma once

#include "SurveyJournal.h"

class SWidget;
TSharedRef<SWidget> MakeFieldReport(const FFieldInvestigation& File,bool FromAtlas,
    TFunction<bool(EFieldFinding)> Submit,FSimpleDelegate Close);
TSharedRef<SWidget> MakeFieldAtlas(const TArray<ESurveyBody>& Filed,
    TFunction<void(ESurveyBody)> Open,FSimpleDelegate Close,FText Empty=FText::GetEmpty(),
    FSimpleDelegate CounterAction={},bool bHasReceipt=false);
TSharedRef<SWidget> MakeAtlasReceipt(FSimpleDelegate Return);
