#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../StationResidence.h"
#include "../SurveyOrbitalStation.h"
#include "StationTestAudio.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/RectLightComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "ImageUtils.h"
#include "Sound/SoundBase.h"

namespace
{
struct FObservation {
    const TCHAR* Name;int Zone;double Hour;FVector Eye,Look;const TCHAR* Sound;float Level;
};
const FObservation Observations[]={
    {TEXT("lunch"),2,12.,{90,-32,1.98},{86,-36,1.72},TEXT("S_Heat"),.63f},
    {TEXT("clearing"),2,14.12,{90,-32,1.98},{86,-36,1.72},TEXT("S_Heat"),.08f},
    {TEXT("washdown"),2,14.63,{90,-32,1.98},{86,-36,1.72},TEXT("S_Heat"),.08f},
    {TEXT("quiet-galley"),2,23.3,{90,-32,1.98},{86,-36,1.72},TEXT("S_Heat"),.08f},
    {TEXT("dishwasher"),2,14.63,{91,19.7,1.78},{86,21.55,1.2},TEXT("S_Wash"),.78f},
    {TEXT("night-berths"),1,23.3,{92,9.,1.72},{86.4,11.6,1.62},TEXT("S_Vent"),.20f},
    {TEXT("water-plant"),1,16.,{82,-20.,1.75},{78,-20.8,1.15},TEXT("S_Plant"),.37f}
};
class FShiftVisit final:public IAutomationLatentCommand {
    FAutomationTestBase& Test;ASurveyOrbitalStation& S;APlayerController& PC;
    FStationLifeState Original;AActor* Previous;ACameraActor* Camera;bool HUD,Received=false;
    int Index=-1;double Age=0.;float DayFlux=0.;
    FString Dir;FDelegateHandle Capture;
    FStationTestAudio Audio;
    void Shot(int32 W,int32 H,const TArray<FColor>& Pixels) {
        Received=FImageUtils::SaveImageByExtension(*(Dir/(FString(Observations[Index].Name)+TEXT(".jpg"))),FImageView(Pixels.GetData(),W,H),94);
    }
    bool Next(){
        if(++Index==UE_ARRAY_COUNT(Observations)){Audio.Finish(Dir/TEXT("Equipment.wav"),Test);return true;}
        const auto& V=Observations[Index];FStationLifeState State=Original;State.ClockSeconds=V.Hour*3600.;S.Residence->Restore(State);
        const auto Local=MeridianHabitat::DeckFrame(0.,V.Zone==1?0.:180.);
        Camera->GetRootComponent()->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromXZ(V.Look-V.Eye,FVector::ZAxisVector).ToQuat(),V.Eye*100.)*Local);
        Age=0.;Received=false;return false;
    }
public:
    FShiftVisit(FAutomationTestBase& T,ASurveyOrbitalStation& Station,APlayerController& C):
        Test(T),S(Station),PC(C),Original(S.Residence->SavedState()),Previous(C.GetViewTarget()),HUD(C.GetHUD()->bShowHUD) {
        FParse::Value(FCommandLine::Get(),TEXT("HabitatOutput="),Dir);
        Test.TestTrue(TEXT("Game master mix available for equipment recording"),Audio.Start(&S,13.f));
        Camera=S.GetWorld()->SpawnActor<ACameraActor>();Camera->AttachToComponent(S.ResidenceParent(1),FAttachmentTransformRules::KeepRelativeTransform);
        Camera->GetCameraComponent()->SetFieldOfView(77.);PC.SetViewTarget(Camera);PC.GetHUD()->bShowHUD=false;
        Capture=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FShiftVisit::Shot);
    }
    ~FShiftVisit(){UGameViewportClient::OnScreenshotCaptured().Remove(Capture);PC.SetViewTarget(Previous);PC.GetHUD()->bShowHUD=HUD;Camera->Destroy();S.Residence->Restore(Original);}
    bool Update()override {
        if(Index<0)return Next();
        Age+=S.GetWorld()->GetDeltaSeconds();if(Age<1.45)return false;
        if(Age>5.){Test.AddError(TEXT("Missing schedule screenshot"));return true;}
        if(!Received){FScreenshotRequest::RequestScreenshot(false);return false;}
        const auto& V=Observations[Index];
        TInlineComponentArray<UAudioComponent*> Sources(&S);bool Audible=false;
        for(auto* A:Sources)if(A->Sound && A->Sound->GetName()==V.Sound) {
            FTransform Listener;
            if(Audio.Mixer && Audio.Mixer->GetListenerTransform(0,Listener))
                Test.AddInfo(FString::Printf(TEXT("%s %s mixer voice %d gain %.3f, distance %.2f m, virtual %d, master %.3f, app %.3f, muted %d, sources %d"),
                    V.Name,V.Sound,int(A->IsPlaying()),A->VolumeMultiplier,.01*FVector::Dist(A->GetComponentLocation(),Listener.GetTranslation()),
                    int(A->IsVirtualized()),Audio.Mixer->GetPrimaryVolume(),FApp::GetVolumeMultiplier(),
                    int(Audio.Mixer->IsAudioDeviceMuted()),Audio.Mixer->GetNumActiveSources()));
            Audible=A->IsPlaying() && FMath::Abs(A->VolumeMultiplier-V.Level)<.025f;
        }
        Test.TestTrue(FString(V.Name)+TEXT(" runs the scheduled spatial voice"),Audible);
        if(Index<4) {
            const auto Mount=MeridianHabitat::DeckFrame(0.,180.).TransformPosition(FVector(87.6,-33.6,3.082)*100.);
            TInlineComponentArray<URectLightComponent*> Lights(&S);float Flux=0.f;
            for(auto* L:Lights)if(L->IsVisible() && L->GetRelativeLocation().Equals(Mount,1.))Flux=L->Intensity;
            if(Index==0)DayFlux=Flux;
            Test.TestTrue(TEXT("Hot service, clearing and cleaning change the real galley fixture"),Flux>0.f &&
                (Index==0 || (Index==2?Flux>DayFlux:Flux<DayFlux)));
            Test.AddInfo(FString::Printf(TEXT("%s task light %.1f lm (%s)"),V.Name,Flux,StationLife::ShiftName(S.Residence->Shift())));
        }
        return Next();
    }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationLifeShiftTest,"StarProject.Orbit.StationLifeShifts",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FStationLifeShiftTest::RunTest(const FString&) {
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> S(W);if(!S)return false;
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FShiftVisit>(*this,**S,*W->GetFirstPlayerController()));return true;
}
#endif
