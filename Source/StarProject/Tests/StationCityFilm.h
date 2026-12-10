#pragma once
#include "StationTestAudio.h"
#include "../SurveyMode.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/HUD.h"
#include "ImageUtils.h"
#include "Misc/CoreDelegates.h"
#include "UnrealClient.h"

// A single observer spans boarding the player's own ship, spaceflight, both
// transit systems and the return walk. Individual route commands can take
// milestone screenshots without interrupting presentation-time capture.
class FStationCityFilm
{
public:
    FStationCityFilm(FAutomationTestBase& InTest,ASurveyPawn& Pilot,APlayerController& Controller)
        : Test(InTest),P(Pilot),PC(Controller),PreviousHUD(PC.GetHUD()->bShowHUD)
    {
        FParse::Value(FCommandLine::Get(),TEXT("HabitatOutput="),Dir);
        PC.GetHUD()->bShowHUD=false;
        Film=FParse::Param(FCommandLine::Get(),TEXT("CityFilm"));
        if(!Film)return;
        IFileManager::Get().MakeDirectory(*(Dir/TEXT("frames")),true);
        Test.TestTrue(TEXT("Connected to the game's hardware-clocked stereo bus"),Audio.Start(&P,610.f));
        FFileHelper::SaveStringToFile(FString::Printf(TEXT("%.7f"),Audio.StartTime),*(Dir/TEXT("start-time.txt")));
        Capture=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FStationCityFilm::Frame);
        Tick=FCoreDelegates::OnBeginFrame.AddLambda([this]{FScreenshotRequest::RequestScreenshot(PC.bShowMouseCursor);});
    }
    ~FStationCityFilm(){Close();}
    void Close(){
        if(Closed)return;Closed=true;
        if(Film) {
            FCoreDelegates::OnBeginFrame.Remove(Tick);UGameViewportClient::OnScreenshotCaptured().Remove(Capture);
            Audio.Finish(Dir/TEXT("StationMix.wav"),Test);
            Test.TestTrue(TEXT("Saved frame-by-frame presentation times"),FFileHelper::SaveStringToFile(Times,*(Dir/TEXT("frame-times.csv"))));
            Test.AddInfo(FString::Printf(TEXT("Continuous first person capture: %d presented frames"),Count));
        }
        PC.GetHUD()->bShowHUD=PreviousHUD;
    }
private:
    void Frame(int W,int H,const TArray<FColor>& Data) {
        Times+=FString::Printf(TEXT("%d,%.7f,%d,%d,%d\n"),Count,Audio.Elapsed(),P.StationRegion(),int(P.IsFlying()),int(P.InCabin()));
        if(!FImageUtils::SaveImageByExtension(*(Dir/TEXT("frames")/FString::Printf(TEXT("%06d.jpg"),Count)),
              FImageView(Data.GetData(),W,H),91))Test.AddError(TEXT("Unable to save presentation frame"));
        ++Count;
    }
    FAutomationTestBase& Test;ASurveyPawn& P;APlayerController& PC;
    bool PreviousHUD,Film=false,Closed=false;
    FStationTestAudio Audio;FDelegateHandle Capture,Tick;FString Dir,Times=TEXT("frame,wall_seconds,region,flying,in_cabin\n");int Count=0;
};
