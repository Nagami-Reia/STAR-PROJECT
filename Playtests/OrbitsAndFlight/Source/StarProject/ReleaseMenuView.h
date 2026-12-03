#pragma once

#include "CoreMinimal.h"

class SWidget;

struct FSurveyPlayerOptions
{
    FIntPoint Resolution = FIntPoint(1280,720);
    bool bBorderless = false;
    float Master = 1.f;
    float Voice = 1.f;
};

struct FSurveyFrontDesk
{
    bool bPause = false;
    bool bHasJournal = false;
    FText RecoveryNotice;
    FSurveyPlayerOptions Options;
    TArray<FIntPoint> Resolutions;
    FIntPoint DesktopResolution = FIntPoint::ZeroValue;
    TFunction<FText(FName)> Text;
    FSimpleDelegate Play, Quit, Reset, Recover;
    TFunction<void(const FSurveyPlayerOptions&)> Apply;
};

TSharedRef<SWidget> MakeReleaseMenu(FSurveyFrontDesk Desk);
