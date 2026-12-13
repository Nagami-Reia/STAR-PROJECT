#include "SurveyMode.h"
#include "PortRadio.h"
#include "SurveyScene.h"
#include "SurveyOrbitalStation.h"
#include "SurveyShip.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/LightComponent.h"
#include "GameFramework/PlayerController.h"

namespace
{
    void DisplayStationLoad(ASurveyOrbitalStation* Station,const FStationPowerWatch& Watch)
    {
        if(!Station)return;
        const bool Active=Watch.Phase==EWatchPhase::OnWatch || Watch.Phase==EWatchPhase::Missed;
        const double Voltage=Watch.PrimaryWh+(Watch.bTie?.48*Watch.ReserveWh:0.);
        const double Reserve=Active?1.-FMath::SmoothStep(1.,21.,Voltage):0.;
        const double Loss=Active?FMath::SmoothStep(0.,6.,Watch.BrownoutSeconds):0.;
        auto* Design=GetMutableDefault<ASurveyOrbitalStation>();
        TInlineComponentArray<ULightComponent*> Lamps(Station);
        for(auto* Lamp:Lamps)
        {
            const FName Key=Lamp->GetFName();
            const auto* Normal=Cast<ULightComponent>(Design->GetDefaultSubobjectByName(Key));
            if(!Normal)continue;
            const bool Floor=Key==TEXT("LockLight") || Key==TEXT("CorridorLight") || Key==TEXT("ArchiveCornerReturn");
            const bool Outside=Key==TEXT("ExternalWorkLight");
            const bool Work=Key==TEXT("ArchiveWorkLight") || Lamp->GetName().StartsWith(TEXT("GalleryDiffuser"));
            if(!Floor && !Work && !Outside)continue;
            // Locator beacons have their own circuit. Keep the aisle lit when
            // the archive lights shed load and the external wash decays.
            const double Load=FMath::Max(Reserve,Loss);
            const double Fade=Floor?.23*Load:Outside?.54*Reserve+.39*Loss:.65*Reserve+.30*Loss;
            const float Flux=Normal->Intensity*(1.-Fade);
            if(!FMath::IsNearlyEqual(Lamp->Intensity,Flux,.001f))Lamp->SetIntensity(Flux);
            if(Floor)
            {
                const FLinearColor Target=FMath::Lerp(Normal->GetLightColor(),FLinearColor(1.f,.43f,.15f),float(Load));
                if(!Lamp->GetLightColor().Equals(Target,.005f))Lamp->SetLightColor(Target);
            }
        }
    }
}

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
    DisplayStationLoad(StationActor,PowerWatch);
}

void ASurveyPawn::CloseWatch(APlayerController& PC)
{
    PowerWatch.Phase=EWatchPhase::Off;PowerWatch.bPaused=false;
    DisplayStationLoad(StationActor,PowerWatch);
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
