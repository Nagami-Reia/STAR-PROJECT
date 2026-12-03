#include "SurveyMode.h"
#include "HudPen.h"
#include "SurveyScene.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

void ASurveyHUD::DrawPowerWatch(const ASurveyPawn& Pilot,FHudPen& P)
{
    const auto& F=Pilot.PowerWatch;
    const double T=USurveyScene::Time(GetWorld());
    const float S=P.S,L=54.f*S,Bottom=P.H-37.f*S;
    const FLinearColor Paper(.012f,.023f,.030f,.93f),White(.89f,.92f,.88f),Green(.37f,.83f,.65f),
        Gold(.94f,.62f,.24f),Muted(.54f,.65f,.68f);
    auto Line=[&](const FString& Words,int Size,float Y,FLinearColor Ink)
    {P.Write(Words,P.Body(Size),L,Y,Ink,FHudPen::EAlign::Left,.5f);};
    auto Clock=[](double Seconds)
    {
        const int Time=FMath::Max(0,FMath::CeilToInt(Seconds));
        return FString::Printf(TEXT("%d:%02d"),Time/60,Time%60);
    };
    if(F.Phase==EWatchPhase::Dispatch || F.Phase==EWatchPhase::Safe || F.Phase==EWatchPhase::Missed || F.bPaused)
    {
        const float Top=Bottom-315*S,Width=FMath::Min(790*S,P.W-72*S);
        P.Box(L-17*S,Top,Width,315*S,7*S,Paper);
        Line(TEXT("Meridian Research Station  /  Berth power"),19,Top+41*S,Green);
        const bool Dispatch=F.Phase==EWatchPhase::Dispatch,Safe=F.Phase==EWatchPhase::Safe;
        const TCHAR* Title=F.bPaused?TEXT("Watch on hold"):Dispatch?TEXT("The Long Shadow"):Safe?TEXT("Ferry Eight is ready"):TEXT("Transfer missed");
        P.Write(Title,P.Label(42),L,Top+99*S,White);
        if(F.bPaused)
        {
            Line(TEXT("The electrical board and the station clock are on hold."),21,Top+153*S,White);
            Line(TEXT("Enter   Resume       Backspace   Stand down"),22,Bottom-35*S,Green);
        }
        else if(Dispatch)
        {
            Line(TEXT("Ferry Eight needs 52 Wh for the return trip."),23,Top+153*S,White);
            Line(TEXT("Keep the berth powered through Meridian's shadow."),22,Top+192*S,White);
            Line(F.Ingress>0.?TEXT("Next ingress in ")+Clock(F.Ingress-T):TEXT("No complete shadow in the next two orbits."),19,Top+236*S,Muted);
            Line(F.Ingress>0.?TEXT("Enter   Take the watch       Esc   Leave"):TEXT("Esc   Leave"),22,Bottom-35*S,Green);
        }
        else
        {
            Line(Safe?TEXT("The heater pack is aboard. The return lamp is lit in the archive."):
                TEXT("The ferry is holding at the berth for another charging window."),21,Top+153*S,White);
            Line(FString::Printf(TEXT("%.1f Wh delivered     %.1f Wh left in reserve"),F.TenderWh,F.ReserveWh),20,Top+202*S,Muted);
            Line(Safe?TEXT("Enter   Return to station"):TEXT("Enter   Take the next watch       Esc   Return to station"),22,Bottom-35*S,Safe?Green:Gold);
        }
        return;
    }
    const float Width=FMath::Min(536*S,P.W*.55f),Top=Bottom-329*S;
    P.Box(L-16*S,Top,Width,329*S,6*S,Paper);
    Line(F.bArrayView?TEXT("Array mast  /  Star camera"):TEXT("Array mast  /  Berth camera"),18,Top+36*S,Muted);
    const FString Status=F.Phase==EWatchPhase::Waiting?TEXT("Waiting for the window"):
        !F.bUmbra?TEXT("Prepare the reserve feed"):F.TenderWh<F.GoalWh-.001?TEXT("Charge the ferry pack"):TEXT("Stand by for sunlight");
    P.Write(Status,P.Label(30),L,Top+84*S,White);
    const auto* Controller=Cast<APlayerController>(Pilot.GetController());
    const auto& Radiators=Pilot.Station.Thermal.PanelK;
    if(Controller && Controller->IsInputKeyDown(EKeys::V) && Radiators.Num()==8)
    {
        Line(FString::Printf(TEXT("Port radiator bank      %.1f to %.1f K"),Radiators[3],Radiators[0]),19,Top+126*S,White);
        Line(FString::Printf(TEXT("Starboard bank           %.1f to %.1f K"),Radiators[7],Radiators[4]),18,Top+157*S,Muted);
    }
    else
    {
        Line(FString::Printf(TEXT("Sunlight %.0f%%     Berth load %.0f W"),Pilot.WatchSolar*100.,F.EssentialW+(F.bOven?F.OvenW:0.)),19,Top+126*S,White);
        Line(FString::Printf(TEXT("Main %.0f Wh     Reserve %.0f Wh     Ferry %.0f / 52 Wh"),F.PrimaryWh,F.ReserveWh,F.TenderWh),
            18,Top+157*S,F.PrimaryWh<20.?Gold:Muted);
    }
    Line(FString::Printf(TEXT("1   Sample oven %s       2   Reserve %s"),F.bOven?TEXT("on"):TEXT("off"),F.bTie?TEXT("connected"):TEXT("open")),
        19,Top+204*S,White);
    if(F.Phase==EWatchPhase::Waiting || !F.bUmbra)
        Line(TEXT("Shadow in ")+Clock(F.Ingress-T),20,Top+244*S,Green);
    else if(F.TenderWh<F.GoalWh-.001) Line(TEXT("Hold E   Charge the ferry pack"),21,Top+244*S,Green);
    else Line(TEXT("Sunrise in ")+Clock(F.Egress-T),20,Top+244*S,Green);
    Line(TEXT("F1  Camera      F2  Hold watch      Hold V  Radiators"),17,Bottom-27*S,Muted);
    if(GetWorld()->GetTimeSeconds()<Pilot.WatchVoiceEnd)
    {
        const float Mid=P.W*.55f;
        const auto Font=P.Body(18);
        P.Band(Mid,87*S,FMath::Min(P.W*.43f,P.Width(Pilot.WatchWords,Font)*.5f+18*S),40*S,.76f);
        P.Write(Pilot.WatchSpeaker,P.Label(15),Mid,78*S,Green,FHudPen::EAlign::Centre);
        P.Write(Pilot.WatchWords,Font,Mid,102*S,White,FHudPen::EAlign::Centre);
    }
}
