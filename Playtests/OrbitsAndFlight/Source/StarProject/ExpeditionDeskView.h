#pragma once
#include "CoreMinimal.h"
class SWidget;

struct FExpeditionAssignment
{
    FText Name,Site,Status,Objective;
    bool bFiled=false;
    bool bCanTrack=true;
};

TSharedRef<SWidget> MakeExpeditionDesk(const TArray<FExpeditionAssignment>& Entries,int32 InitialIndex,
    FText FiledSummary,TFunction<void(int32)> Track,FSimpleDelegate Close);
