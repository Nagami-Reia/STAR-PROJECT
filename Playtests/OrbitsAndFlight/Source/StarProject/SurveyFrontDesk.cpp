#include "SurveyMode.h"
#include "ReleaseMenuView.h"
#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "UnrealClient.h"

namespace
{
FIntPoint ViewSize(UGameViewportClient* Viewport,UGameUserSettings& Settings)
{
    FVector2D Size=FVector2D::ZeroVector;
    if (Viewport) Viewport->GetViewportSize(Size);
    if (Size.X>=1. && Size.Y>=1.) return FIntPoint(FMath::RoundToInt(Size.X),FMath::RoundToInt(Size.Y));
    const FIntPoint Saved=Settings.GetScreenResolution();
    return Saved.X>0 && Saved.Y>0 ? Saved : FIntPoint(1280,720);
}

FText DeskText(FName Key)
{
    return FText::FromStringTable(TEXT("SurveyRelease"),Key.ToString());
}

EWindowMode::Type CurrentWindowMode(UGameViewportClient* Viewport,UGameUserSettings& Settings)
{
    return Viewport && Viewport->Viewport ? Viewport->Viewport->GetWindowMode() : Settings.GetFullscreenMode();
}
}

void ASurveyPawn::SetSurveyAudio(float Master,float Voice)
{
    MasterLevel=FMath::Clamp(Master,0.f,1.f);
    VoiceLevel=FMath::Clamp(Voice,0.f,1.f);
    if (auto Device=GetWorld()->GetAudioDevice()) Device->SetTransientPrimaryVolume(MasterLevel);
    if (ArchivistVoice) ArchivistVoice->SetVolumeMultiplier(.82f*VoiceLevel);
}

void ASurveyPawn::OpenFrontDesk(const FText& Failure)
{
    auto* Settings=GEngine ? GEngine->GetGameUserSettings() : nullptr;
    auto* Viewport=GetWorld()->GetGameViewport();
    if (!Settings || !Viewport) return;
    FSurveyFrontDesk Desk;
    Desk.bPause=bSurveyStarted;
    Desk.RecoveryNotice=Failure;
    if (!bSurveyStarted && bCheckpointEnabled)
    {
        bool bDamaged=false;
        Desk.bHasJournal=USurveyJournal::ReadNewest(Profile,bDamaged)!=nullptr;
        if (bDamaged && Failure.IsEmpty())
            Desk.RecoveryNotice=DeskText(Desk.bHasJournal?TEXT("Recovery.Previous"):TEXT("Recovery.Damaged"));
    }
    Desk.Text=DeskText;
    Desk.Options.Resolution=ViewSize(Viewport,*Settings);
    Desk.Options.bBorderless=CurrentWindowMode(Viewport,*Settings)!=EWindowMode::Windowed;
    Desk.Options.Master=MasterLevel;
    Desk.Options.Voice=VoiceLevel;
    const FIntPoint Desktop=Settings->GetDesktopResolution();
    Desk.DesktopResolution=Desktop;
    for (const FIntPoint Size : {FIntPoint(960,540),FIntPoint(1280,720),FIntPoint(1920,1080)})
        if (Desktop.X<=0 || (Size.X<=Desktop.X && Size.Y<=Desktop.Y)) Desk.Resolutions.Add(Size);
    if (Desktop.X>=960 && Desktop.Y>=540) Desk.Resolutions.AddUnique(Desktop);
    Desk.Resolutions.AddUnique(Desk.Options.Resolution);
    Desk.Resolutions.Sort([](const FIntPoint& A,const FIntPoint& B){return A.X==B.X? A.Y<B.Y : A.X<B.X;});
    Desk.Apply=[this,Settings,Viewport](const FSurveyPlayerOptions& Choice)
    {
        const EWindowMode::Type Mode=Choice.bBorderless ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed;
        const bool bResize=Mode!=CurrentWindowMode(Viewport,*Settings) ||
            (!Choice.bBorderless && Choice.Resolution!=ViewSize(Viewport,*Settings));
        Settings->SetFullscreenMode(Mode);
        Settings->SetScreenResolution(Choice.Resolution);
        if (bResize) Settings->ApplyResolutionSettings(false);
        Settings->ConfirmVideoMode();
        Settings->SaveSettings();
        SetSurveyAudio(Choice.Master,Choice.Voice);
        GConfig->SetFloat(TEXT("StarProject.Audio"),TEXT("Master"),MasterLevel,GGameUserSettingsIni);
        GConfig->SetFloat(TEXT("StarProject.Audio"),TEXT("Voice"),VoiceLevel,GGameUserSettingsIni);
        GConfig->Flush(false,GGameUserSettingsIni);
    };
    if(bCheckpointEnabled && (Desk.bPause || Desk.bHasJournal || !Desk.RecoveryNotice.IsEmpty()))
        Desk.Reset=FSimpleDelegate::CreateWeakLambda(this,[this]
        {
            if(!USurveyJournal::ResetProfile(Profile))
            {
                OpenFrontDesk(DeskText(TEXT("Reset.Failed")));
                return;
            }
            bCheckpointEnabled=false;
            bSurveyStarted=false;
            CloseNavigation();
            UGameplayStatics::SetGamePaused(this,false);
            UGameplayStatics::OpenLevel(this,FName(*UGameplayStatics::GetCurrentLevelName(this)));
        });
    Desk.Play=FSimpleDelegate::CreateUObject(this,&ASurveyPawn::StartOrResumeSurvey);
    if(Desk.bPause) Desk.Recover=FSimpleDelegate::CreateUObject(this,&ASurveyPawn::RecoverToShip);
    Desk.Quit=FSimpleDelegate::CreateWeakLambda(this,[this]
    {
        if (bSurveyStarted && bCheckpointEnabled && !WriteCheckpoint())
        {
            OpenFrontDesk(FText::FromString(Notice));
            return;
        }
        UKismetSystemLibrary::QuitGame(this,Cast<APlayerController>(GetController()),EQuitPreference::Quit,false);
    });
    bFrontDeskOpen=true;
    ShowFieldPanel(MakeReleaseMenu(MoveTemp(Desk)));
    UGameplayStatics::SetGamePaused(this,true);
}

void ASurveyPawn::StartOrResumeSurvey()
{
    const bool bOpening=!bSurveyStarted;
    USurveyJournal* Saved=nullptr;
    if (bOpening && bCheckpointEnabled)
    {
        bool bDamaged=false;
        Saved=USurveyJournal::ReadNewest(Profile,bDamaged);
        if (!Saved && bDamaged && !USurveyJournal::PreserveDamagedSlots(Profile))
        {
            OpenFrontDesk(DeskText(TEXT("Recovery.BackupFailed")));
            return;
        }
    }
    bSurveyStarted=true;
    bFrontDeskOpen=false;
    CloseNavigation();
    UGameplayStatics::SetGamePaused(this,false);
    if (bOpening)
    {
        if (Saved) RestoreCheckpoint(Saved);
        else
        {
            PilotLog.Assignment=0;
            if (bCheckpointEnabled) WriteCheckpoint();
        }
    }
}
