#include "SurveyMode.h"
#include "PortRadio.h"
#include "SurveyScene.h"
#include "SurveyOrbitalStation.h"
#include "SurveyShip.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "GameFramework/PlayerController.h"

void ASurveyPawn::SpeakWatch(FName Key)
{
    if(!WatchRadio)
    {
        WatchRadio=NewObject<UAudioComponent>(this);
        WatchRadio->bAutoActivate=false;WatchRadio->bAllowSpatialization=false;
        AddInstanceComponent(WatchRadio);WatchRadio->RegisterComponent();
    }
    WatchRadio->SetVolumeMultiplier(.88f*VoiceLevel);
    WatchVoiceEnd=GetWorld()->GetTimeSeconds()+PlayPortRadio(*WatchRadio,Key,WatchSpeaker,WatchWords);
}

void ASurveyPawn::ObserveArray(APlayerController& PC)
{
    auto* W=GetWorld();auto* Scene=W->GetSubsystem<USurveyScene>();
    const FTransform Frame=SurveyOrbit::FrameM(Station.PhaseRad,W);
    const FVector Physical=Scene->UnprojectM(Frame.GetLocation());
    WatchSolar=SurveyEphemeris::SunFraction(Physical,Scene->Seconds);
    WatchFlux=SurveyEphemeris::Flux(Physical);
    if(!ArrayCamera)
    {
        ArrayCamera=W->SpawnActor<ACameraActor>();
        ArrayCamera->GetCameraComponent()->SetFieldOfView(69.f);
        ArrayCamera->GetCameraComponent()->PostProcessSettings.bOverride_WhiteTemp=true;
        ArrayCamera->GetCameraComponent()->PostProcessSettings.WhiteTemp=4500.f;
    }
    // The camera is mounted above the actual thermal mast, half a metre above its amber lamp.
    const FVector EyeM=Frame.TransformPosition(FVector(23.,-5.,16.25));
    const FVector ToStar=(Scene->ProjectM(FVector::ZeroVector)-EyeM).GetSafeNormal();
    const FVector Radial=(Frame.GetLocation()-SurveySystem::StageCentreM(ESurveyBody::Meridian,W)).GetSafeNormal();
    FVector CameraUp=FVector::VectorPlaneProject(Radial,ToStar).GetSafeNormal();
    if(CameraUp.IsNearlyZero()) CameraUp=FVector::VectorPlaneProject(Frame.GetUnitAxis(EAxis::Y),ToStar).GetSafeNormal();
    const FVector Aim=PowerWatch.bArrayView?(ToStar-CameraUp*.095).GetSafeNormal():
        (Frame.TransformPosition(FVector(-8.5,.8,0.))-EyeM).GetSafeNormal();
    const FVector Up=PowerWatch.bArrayView?CameraUp:Frame.GetUnitAxis(EAxis::Z);
    ArrayCamera->SetActorLocationAndRotation(EyeM*100.,FRotationMatrix::MakeFromXZ(Aim,Up).ToQuat());
    if(PC.GetViewTarget()!=ArrayCamera)PC.SetViewTarget(ArrayCamera);
    if(StationActor)StationActor->SetFerryReady(PowerWatch.bComplete);
}

void ASurveyPawn::CloseWatch(APlayerController& PC)
{
    PowerWatch.Phase=EWatchPhase::Off;PowerWatch.bPaused=false;
    if(WatchRadio) WatchRadio->Stop();
    PC.SetViewTarget(this);
    ApplyStationPose();WriteCheckpoint();
}

bool ASurveyPawn::UpdatePowerWatch(APlayerController& PC,double Dt)
{
    if(StationActor) StationActor->SetFerryReady(PowerWatch.bComplete);
    const bool Docked=Station.Access==EStationAccess::Berthed || Station.Access==EStationAccess::Interior;
    if(!Docked || NavigationPanel.IsValid()) return false;
    const auto Press=[&](FKey Key){return PC.WasInputKeyJustPressed(Key);};
    auto* Scene=GetWorld()->GetSubsystem<USurveyScene>();
    auto Choose=[&] {
        const double Offset=FMath::UnwindRadians(Station.PhaseRad-SurveyOrbit::StepPhase(.18,Scene->Seconds));
        return PowerWatch.SelectWindow(Scene->Seconds,Offset);
    };
    if(!PowerWatch.Open())
    {
        if(!Press(EKeys::F2)) return false;
        Choose();Ship->StopFlightBody();Ship->StopWalking();ObserveArray(PC);
        return true;
    }
    if(Press(EKeys::F1)) PowerWatch.bArrayView=!PowerWatch.bArrayView;
    const bool Leave=Press(EKeys::Escape) || Press(EKeys::F2);
    auto& F=PowerWatch;
    if(F.Phase==EWatchPhase::Dispatch || F.Phase==EWatchPhase::Safe || F.Phase==EWatchPhase::Missed)
    {
        if(Leave || (F.Phase==EWatchPhase::Safe && Press(EKeys::Enter))) {CloseWatch(PC);return true;}
        if(Press(EKeys::Enter))
        {
            if((F.Phase!=EWatchPhase::Missed || Choose()) && (F.Ingress>Scene->Seconds+2. || Choose()))
            {F.Start();SpeakWatch(TEXT("WatchOpen"));WriteCheckpoint();}
        }
        ObserveArray(PC);return true;
    }
    if(Leave) F.bPaused=!F.bPaused;
    if(F.bPaused)
    {
        if(Press(EKeys::Enter)) F.bPaused=false;
        if(Press(EKeys::BackSpace)) {F.bPaused=false;F.Phase=EWatchPhase::Missed;SpeakWatch(TEXT("WatchLoss"));WriteCheckpoint();}
        ObserveArray(PC);return true;
    }
    if(Press(EKeys::One)) F.bOven=!F.bOven;
    if(Press(EKeys::Two)) F.bTie=!F.bTie;
    Dt=FMath::Clamp(Dt,0.,.25);
    if(F.Phase==EWatchPhase::Waiting)
    {
        const double Remaining=F.Ingress-80.-Scene->Seconds;
        if(Remaining>0.) AdvanceSurveyClock(FMath::Min3(Remaining,Dt*680.,38.));
        if(Scene->Seconds>=F.Ingress-80.-.001) F.Phase=EWatchPhase::OnWatch;
        ApplyStationPose();ObserveArray(PC);return true;
    }
    const bool WasDark=F.bUmbra,WasCharged=F.TenderWh>=F.GoalWh-.001;
    AdvanceSurveyClock(23.*Dt);
    ApplyStationPose();ObserveArray(PC);
    F.Step(Dt*24.,WatchSolar,Scene->Seconds,PC.IsInputKeyDown(EKeys::E),WatchFlux);
    if(!WasDark && F.bUmbra) {SpeakWatch(TEXT("WatchIngress"));WriteCheckpoint();}
    if(!WasCharged && F.TenderWh>=F.GoalWh-.001) {SpeakWatch(TEXT("WatchCharged"));WriteCheckpoint();}
    if(F.Phase==EWatchPhase::Safe || F.Phase==EWatchPhase::Missed)
    {
        SpeakWatch(F.Phase==EWatchPhase::Safe?TEXT("WatchWin"):TEXT("WatchLoss"));
        if(StationActor)StationActor->SetFerryReady(F.bComplete);
        WriteCheckpoint();
    }
    return true;
}
