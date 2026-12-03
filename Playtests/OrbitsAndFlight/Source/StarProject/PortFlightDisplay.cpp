#include "PortFlightOperations.h"
#include "PortCraftPerformance.h"
#include "HudPen.h"
#include "SurveyAtmosphereModel.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

void APortFlightOperations::Draw(const FPortFlightLog& F,FHudPen& P,APlayerController& PC) const
{
    using Align=FHudPen::EAlign;
    const FLinearColor White=FLinearColor::FromSRGBColor(FColor(240,241,231)),
        Green=FLinearColor::FromSRGBColor(FColor(142,239,187)),
        Amber=FLinearColor::FromSRGBColor(FColor(255,202,112)),
        Dim=FLinearColor::FromSRGBColor(FColor(177,186,184)),
        Ink=FLinearColor(.009f,.017f,.022f,.92f);
    const float S=P.S,L=66*S,H=P.H;
    auto Left=[&](const FString& Text,float Size,float X,float Y,FLinearColor C)
    {P.Write(Text,P.Body(Size),X,Y,C,Align::Left,.35f);};
    const bool Cover=F.IsAirCover();
    const bool Cold=F.Contract==EPortContract::ColdChain,Sounding=F.Contract==EPortContract::ShelfSurvey;
    const FString World=SurveyAtmosphere::GetPlanet(uint8(F.Body)).Name;
    if(F.Phase==EPortFlightPhase::Dispatch)
    {
        const bool Circuit=F.Contract==EPortContract::Circuit;
        const float Width=FMath::Min(P.W*.64f,850*S),Top=H-(Circuit?455:411)*S;
        P.Box(L-19*S,Top,Width,H-Top-30*S,7*S,Ink);
        Left(World+TEXT("  /  Flight operations"),21,L,Top+43*S,Green);
        P.Write(PortFlight::ContractName(F.Contract),P.Label(42),L,Top+101*S,White);
        FString Brief=Cover?TEXT("Sable Charter is closing on a survey carrier."):F.Contract==EPortContract::Express?TEXT("Sable Charter has closed the public line."):
            F.Contract==EPortContract::Redbank?TEXT("Six surveyors are waiting behind the dust front."):
            Cold?TEXT("A core from the rift is warming in its carrier."):
            Sounding?TEXT("The kiln has a load ready. Two shelves cross the flow."):TEXT("Choose a ship and fly the three beacon circuit.");
        Left(Brief,23,L,Top+153*S,White);
        if(!Circuit) Left(Cover?TEXT("Fly the Tern. Get the carrier and its six crew home."):F.Contract==EPortContract::Express?TEXT("Fly the Tern and restore the Express signals."):Cold?
            TEXT("Take the Wisp across the rift and bring the core back cold."):Sounding?
            TEXT("Fly the Bale. Test both shelves before the hauler moves."):TEXT("Find their shelter and guide the carrier home."),23,L,Top+185*S,White);
        const float Options=Top+(Circuit?206:238)*S;
        Left(TEXT("1  Local dispatch       2  Open circuit       3  Air Cover"),20,L,Options,Dim);
        Left(FString::Printf(TEXT("Left / Right   %s"),PortFlight::DifficultyName(F.Difficulty)),20,L,Options+39*S,White);
        if(Circuit) Left(FString::Printf(TEXT("R   %s       T   %d traffic craft"),PortFlight::RigName(F.Rig),F.Traffic),20,L,Options+79*S,White);
        Left(TEXT("Enter   Launch"),25,L,H-67*S,Green);
        P.Write(TEXT("Esc   Back"),P.Body(19),L+Width-45*S,H-67*S,Dim,Align::Right);
        return;
    }
    if(F.Phase==EPortFlightPhase::Safe || F.Phase==EPortFlightPhase::Missed || bHolding)
    {
        const bool Safe=F.Phase==EPortFlightPhase::Safe;
        const float Top=H-336*S,Width=FMath::Min(P.W*.66f,830*S);
        P.Box(L-19*S,Top,Width,300*S,7*S,Ink);
        Left(PortFlight::ContractName(F.Contract),22,L,Top+42*S,Green);
        P.Write(bHolding?TEXT("Flight on hold"):Safe?(Cover?TEXT("Airspace secure"):TEXT("Dispatch complete")):Cover?TEXT("Cover withdrawn"):Cold?TEXT("Core rejected"):Sounding?TEXT("Haul suspended"):TEXT("Signal lost"),P.Label(43),L,Top+103*S,Safe?Green:White);
        FString Consequence;
        if(bHolding) Consequence=TEXT("Your ship and the traffic are holding position.");
        else if(F.FuelKg<=0. && !Safe) Consequence=TEXT("The ship is down with an empty service tank.");
        else if(Cover) Consequence=Safe?TEXT("The carrier is down. All six crew are back at the port."):TEXT("The carrier has diverted to the alternate field.");
        else if(Cold) Consequence=Safe?TEXT("The Coldstep archive has accepted the sealed core."):TEXT("The core crossed its transport limit. The archive needs a new sample.");
        else if(Sounding) Consequence=Safe?TEXT("Kiln dispatch has cleared the west shelf for the hauler."):TEXT("The east shelf gave under the test load. The hauler is holding.");
        else if(!Safe) Consequence=F.Contract==EPortContract::Redbank?TEXT("The shutters are down at Redbank."):TEXT("The Express is holding at a red signal.");
        else if(F.Contract==EPortContract::Express) Consequence=TEXT("The public line is open to the Geological Exchange.");
        else Consequence=F.Contract==EPortContract::Redbank?TEXT("All six surveyors are aboard the recovery carrier."):TEXT("All three practice beacons have your registration.");
        Left(Consequence,23,L,Top+154*S,White);
        const FString Record=Cover?FString::Printf(TEXT("%d / 3 contacts driven off     Hull %d%%     %d threats diverted"),F.Air.Defeated,FMath::RoundToInt(F.Integrity*100.),F.Air.Deflections):Cold?FString::Printf(TEXT("Core %.1f K     Cooler %.1f Wh"),F.Samples.CoreK,F.Samples.BatteryWh):
            Sounding && F.Samples.HasReading(2)?FString::Printf(TEXT("West %.1f mm     East %.1f mm"),F.Samples.SoundingsM[1]*1000.,F.Samples.SoundingsM[2]*1000.):
            FString::Printf(TEXT("%d:%02d elapsed     Service tank %.0f kg"),int(F.Seconds)/60,int(F.Seconds)%60,F.FuelKg);
        Left(Record,20,L,Top+200*S,Dim);
        Left(bHolding?TEXT("Enter   Resume      Backspace   Stand down"):Safe?TEXT("Enter   Return to port"):TEXT("Enter   Retry from checkpoint      Esc   Return to port"),22,L,Top+263*S,Green);
        return;
    }
    const bool Cockpit=F.Rig==0 && !F.bChase;
    if(Cover)DrawAir(F,P,PC);
    else
    {
        const bool Claim=F.Contract==EPortContract::Express && F.Leg>0 && !F.bReleasedClaim;
        const float X=54*S,Y=57*S;
        P.Band(X+146*S,Y+18*S,190*S,48*S,.49f);
        P.Write(PortFlight::LegName(F.Contract,F.Leg),P.Label(29),X,Y+22*S,White);
        if(Cold && F.Leg>0)
        {
            Left(FString::Printf(TEXT("Core %.1f / %.1f K     %.1f Wh"),F.Samples.CoreK,FFieldDispatch::LimitK,F.Samples.BatteryWh),18,X,Y+52*S,F.Samples.CoreK>132.?Amber:White);
            Left(F.Samples.bCooler?TEXT("R   Stop the cooler"):TEXT("R   Start the cooler"),18,X,Y+76*S,Green);
        }
        else if(Sounding)
        {
            Left(FString::Printf(TEXT("Penetration %.1f mm     Test load 90 N"),F.Samples.PenetrationM*1000.),18,X,Y+52*S,White);
            if(F.Samples.HasReading(1))Left(FString::Printf(TEXT("West shelf %.1f mm"),F.Samples.SoundingsM[1]*1000.),18,X,Y+76*S,Dim);
            if(F.Samples.HasReading(2))Left(FString::Printf(TEXT("East shelf %.1f mm"),F.Samples.SoundingsM[2]*1000.),18,X,Y+100*S,Dim);
        }

        else if(!Cold)Left(FString::Printf(TEXT("Block %d / 3     Signal %d%%"),F.Leg+1,FMath::RoundToInt(F.Integrity*100.)),18,X,Y+52*S,F.Integrity<.35?Amber:Dim);
        FVector2D Screen;
        const bool Projected=PC.ProjectWorldLocationToScreen(GetActorTransform().TransformPosition(Destinations[F.Leg]*100.),Screen);
        const float SX=Projected?FMath::Clamp(float(Screen.X),95*S,P.W-95*S):P.W*.5f;
        const float SY=Projected?FMath::Clamp(float(Screen.Y),135*S,H-230*S):H*.32f;
        const FLinearColor C=Claim?Amber:Green;
        if(RangeM>30.)
        {
            P.Arc(FVector2f(SX,SY),17*S,2.0*S,0.,1.,C);
            P.Write(FString::Printf(TEXT("%.0f m"),RangeM),P.Instrument(19),SX,SY+42*S,C,Align::Centre);
        }
        FString Action=RangeM>=F.ServiceRange()?F.bRouteAssist?TEXT("G   Take the controls"):TEXT("G   Follow the relay"):Claim?
            TEXT("Left mouse   Clear the charter claim"):F.Contract==EPortContract::Redbank?TEXT("Hold E   Pass the crew register"):TEXT("Hold E   Link the relay");

        if(F.IsFieldWork())
        {
            if(Sounding && F.Samples.HasReading(2))Action=TEXT("Clear the haul road     1  West shelf     2  East shelf");
            else if(RangeM>=F.ServiceRange())Action=F.bRouteAssist?TEXT("G   Take the controls"):TEXT("G   Follow the field route");
            else if(F.VelocityMS.Size()>=9.)Action=TEXT("Steady below 9 m/s");
            else if(Sounding)Action=TEXT("Hold E   Load the probe");
            else {const TCHAR* Jobs[]={TEXT("Hold E   Secure the sample"),TEXT("Hold E   Check the seal"),TEXT("Hold E   Hand over the core")};Action=Jobs[F.Leg];}
        }
        const float ActionY=Cockpit?H*.57f:H-100*S;
        P.Band(P.W*.5f,ActionY,FMath::Max(270*S,P.Width(Action,P.Label(24))*.5f+17*S),37*S,.72f);
        P.Write(Action,P.Label(24),P.W*.5f,ActionY+8*S,RangeM<F.ServiceRange()?C:White,Align::Centre);
        if(RangeM<F.ServiceRange() && !Claim && !(Sounding && F.Samples.HasReading(2)))
        {
            const float W=218*S;
            P.Box((P.W-W)*.5f,ActionY+28*S,W,4*S,2*S,Ink);
            if(F.Link>.001) P.Box((P.W-W)*.5f,ActionY+28*S,W*F.Link,4*S,2*S,Green);
        }
        const FString Trim=F.bRouteAssist?TEXT("Formation assist"):F.bMouseAim?TEXT("Mouse steering"):TEXT("Direct steering");
        Left(Trim,18,X,H-53*S,Dim);
        if(F.FuelKg<FPortCraftPerformance::Get(F.Rig).TankKg*.25)
            P.Write(FString::Printf(TEXT("Service tank %.0f kg"),F.FuelKg),P.Body(18),P.W-X,H-83*S,Amber,Align::Right);
        P.Write(FString::Printf(TEXT("%.0f m/s"),F.VelocityMS.Size()),P.Instrument(21),P.W-X,H-54*S,White,Align::Right);
        if(!F.bRouteAssist) P.Write(TEXT("W / S  Power     A / D  Turn     Space / C  Lift"),P.Body(18),
            Cockpit?P.W-X:P.W*.5f,Cockpit?52*S:H-32*S,White,Cockpit?Align::Right:Align::Centre);
    }
    if(GetWorld()->GetTimeSeconds()<RadioUntil)
    {
        const auto Font=P.Body(21);
        const float Mid=P.W*.5f;
        const float CaptionY=Cockpit?153*S:H-192*S;
        P.Band(Mid,CaptionY,FMath::Min(P.W*.48f,P.Width(Speech,Font)*.5f+23*S),37*S,.64f);
        P.Write(Speaker,P.Label(16,40),Mid,CaptionY-11*S,Green,Align::Centre);
        P.Write(Speech,Font,Mid,CaptionY+18*S,White,Align::Centre);
    }
}
