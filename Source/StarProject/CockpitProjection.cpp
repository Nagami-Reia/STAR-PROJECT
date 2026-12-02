#include "SurveyMode.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyTerrain.h"
#include "SurveyVessel.h"
#include "SurveyPort.h"
#include "SurveyOrbitalStation.h"
#include "Components/WidgetComponent.h"
#include "Rendering/DrawElements.h"
#include "Materials/MaterialInterface.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

namespace
{
constexpr float Width=1024.f, Height=384.f;
constexpr double DepthCm=84., PixelCm=.12;
const FVector2D Centre(Width*.5,Height*.5);
const FLinearColor Ice(.60f,.96f,1.f), Cyan(.12f,.86f,1.f), Trace(.14f,.8f,.92f,.55f);

// Intersect the actual beacon sightline with the same plane used by the ship's projector.
FVector2D SightPoint(FVector Local,bool ClampToGlass)
{
    const FVector2D Side(Local.Y,-Local.Z);
    FVector2D Offset=Side*(DepthCm/(PixelCm*FMath::Max(.01,Local.X)));
    if(ClampToGlass && (Local.X<=0. || FMath::Abs(Offset.X)>Width*.48 || FMath::Abs(Offset.Y)>Height*.45))
    {
        FVector2D D=Side.GetSafeNormal();
        if(D.IsNearlyZero()) D=FVector2D(0,-1);
        Offset=D/FMath::Max(FMath::Abs(D.X)/(Width*.48),FMath::Abs(D.Y)/(Height*.45));
    }
    return Centre+Offset;
}
}

class SCockpitProjection : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SCockpitProjection) {}
    SLATE_END_ARGS()
    void Construct(const FArguments&,ASurveyPawn* InPilot)
    {
        Pilot=InPilot;
        SetVisibility(EVisibility::HitTestInvisible);
        ForceVolatile(true);
    }
    virtual FVector2D ComputeDesiredSize(float) const override {return FVector2D(Width,Height);}
    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G,const FSlateRect&,
        FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle&,bool) const override
    {
        const auto* P=Pilot.Get();
        if(!P || !P->IsFlying() || P->NavigationPanel.IsValid()) return Layer;
        auto Line=[&](FVector2D A,FVector2D B,FLinearColor Ink,float Thickness=2.f)
        {
            FSlateDrawElement::MakeLines(Out,Layer+1,G.ToPaintGeometry(),{FVector2f(A),FVector2f(B)},
                ESlateDrawEffect::None,Ink,true,Thickness);
        };
        auto Text=[&](float X,float Y,const FString& Value,int Size,FLinearColor Ink)
        {
            const FSlateFontInfo Font=FCoreStyle::GetDefaultFontStyle("Bold",Size);
            FSlateDrawElement::MakeText(Out,Layer+2,G.ToPaintGeometry(FVector2f(Width-X,40),FSlateLayoutTransform(FVector2f(X,Y))),
                Value,Font,ESlateDrawEffect::None,Ink);
        };
        auto Outline=[&](float X,float Y,float W,float H)
        {
            const TArray<FVector2f> Corners={{X,Y+8},{X+8,Y},{X+W,Y},{X+W,Y+H},{X,Y+H},{X,Y+8}};
            FSlateDrawElement::MakeLines(Out,Layer+1,G.ToPaintGeometry(),Corners,ESlateDrawEffect::None,Ice,true,1.5f);
        };
        auto Panel=[&](float X,float Y,float W,float H,float Opacity=.54f)
        {
            FSlateDrawElement::MakeBox(Out,Layer,G.ToPaintGeometry(FVector2f(W,H),FSlateLayoutTransform(FVector2f(X,Y))),
                FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,FLinearColor(.01f,.065f,.10f,Opacity));
            Line({X,Y+H},{X,Y+8},Trace);
            Line({X,Y+8},{X+8,Y},Cyan);
            Line({X+8,Y},{X+W,Y},Trace);
        };
        const FVector Pos=P->ShipPosition(), Up=Pos.GetSafeNormal();
        const double Alt=(Pos.Size()-SurveyTerrain::MeanRadius)*.01;
        const bool Air=SurveyAtmosphere::Sample(SurveyAtmosphere::GetPlanet(0),Alt,FMath::Asin(Up.Z)).PressurePa>0.;
        const double StationD2=IsValid(P->OrbitalStation)?FVector::DistSquared(Pos,P->OrbitalStation->GetActorLocation()):DBL_MAX;
        const bool Docking=P->DrivePhase==EQuantumPhase::Idle && StationD2<FMath::Square(18000.*100.) &&
            (P->Destination==ASurveyPawn::StationBeacon || P->Destination==ASurveyOrbitalStation::StationDestination ||
             P->Destination==ASurveyOrbitalStation::DatumDestination || StationD2<FMath::Square(1250.*100.));
        auto Arc=[&](FVector2D Origin,double Rx,double Ry,int First,int Last,FLinearColor Ink)
        {
            TArray<FVector2f> Points;
            for(int I=0;I<=24;++I)
            {
                const double A=FMath::DegreesToRadians(First+(Last-First)*I/24.);
                Points.Add(FVector2f(Origin+FVector2D(Rx*FMath::Cos(A),Ry*FMath::Sin(A))));
            }
            FSlateDrawElement::MakeLines(Out,Layer+1,G.ToPaintGeometry(),MoveTemp(Points),ESlateDrawEffect::None,Ink,true,2.f);
        };
        // Graduations scroll past a fixed index. The signed altitude tape also works in basins.
        auto Tape=[&](double X,double Value,double Step,const TCHAR* Unit,bool AltitudeTape)
        {
            const double Side=AltitudeTape?1.:-1.;
            const int Index=FMath::FloorToInt(Value/Step);
            Text(X-20,86,Unit,12,Cyan);
            for(int I=Index-4;I<=Index+4;++I)
            {
                const double Y=Centre.Y+(Value/Step-I)*24.;
                if(Y<111 || Y>272 || (!AltitudeTape && I<0)) continue;
                Line({X,Y},{X+Side*(I%2==0?12:6),Y},Trace,1.5);
                if(I%2==0 && FMath::Abs(Y-Centre.Y)>16.)
                    Text(X+(AltitudeTape?18:-65),Y-9,AltitudeTape?FString::Printf(TEXT("%.2f"),I*Step):FString::Printf(TEXT("%.0f"),I*Step),11,Ice);
            }
            const double BoxX=AltitudeTape?X+10:X-83;
            Outline(BoxX,Centre.Y-14,73,28);
            Text(BoxX+6,Centre.Y-12,AltitudeTape?FString::Printf(TEXT("%.2f"),Value):FString::Printf(TEXT("%.0f"),Value),15,Ice);
            Line({X-Side*6,Centre.Y-5},{X,Centre.Y},Cyan);
            Line({X,Centre.Y},{X-Side*6,Centre.Y+5},Cyan);
        };
        Tape(220,P->FlightSpeedMS,P->FlightSpeedMS>1000.?1000.:25.,TEXT("M/S"),false);
        if(Air) Tape(804,Alt*.001,.05,TEXT("KM"),true);
        // The distant gantry sits on the heading tape during final. The docking
        // presentation uses its berth cue for steering and leaves the sign clear.
        if(Air && !Docking)
        {
            const FVector Forward=P->GetActorForwardVector(), Right=P->GetActorRightVector();
            const double Pitch=FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Forward.Dot(Up),-1.,1.)));
            const double Roll=FMath::Atan2(-Right.Dot(Up),P->GetActorUpVector().Dot(Up));
            const FVector2D Along(FMath::Cos(Roll),-FMath::Sin(Roll)), Down(-Along.Y,Along.X);
            const int Mid=FMath::RoundToInt(Pitch/5.);
            for(int I=Mid-2;I<=Mid+2;++I)
            {
                const double Y=(Pitch-5.*I)*9.;
                if(FMath::Abs(Y)>85 || FMath::Abs(I)>18) continue;
                for(int Side : {-1,1})
                {
                    const FVector2D Tip=Centre+Down*Y+Along*(Side*106);
                    Line(Tip,Tip+Along*(Side*23),Cyan,1.5);
                    Line(Tip,Tip+Down*(I<0?-7:7),Cyan,1.5);
                    const FVector2D Label=Tip+Along*(Side*42);
                    Text(Label.X-10,Label.Y-8,FString::FromInt(I*5),11,Ice);
                }
            }
            Text(292,271,FString::Printf(TEXT("P %+.0f°   R %+.0f°"),Pitch,FMath::RadiansToDegrees(Roll)),12,Ice);
            FVector East=FVector::CrossProduct(FVector::UpVector,Up).GetSafeNormal();
            if(East.IsNearlyZero()) East=FVector::YAxisVector;
            const FVector North=FVector::CrossProduct(Up,East);
            const FVector Course=FMath::Abs(Forward.Dot(Up))>.9999?FVector::CrossProduct(Up,Right):Forward;
            const double Heading=FMath::Fmod(360.+FMath::RadiansToDegrees(FMath::Atan2(Course.Dot(East),Course.Dot(North))),360.);
            const int Nearest=FMath::RoundToInt(Heading/5.);
            for(int I=Nearest-5;I<=Nearest+5;++I)
            {
                const double X=Centre.X+(5.*I-Heading)*5.;
                Line({X,68},{X,I%2==0?60.:64.},Trace);
                if(I%4==0) Text(X-14,40,FString::Printf(TEXT("%03d"),(I*5+360)%360),12,Ice);
            }
            Line({505,78},{512,70},Cyan);Line({512,70},{519,78},Cyan);
            Text(498,79,FString::Printf(TEXT("%03d"),FMath::RoundToInt(Heading)%360),12,Ice);
        }
        Arc(Centre,16,16,-48,48,Ice);Arc(Centre,16,16,132,228,Ice);
        const FVector2D CursorCue=Centre+P->MouseCue*70.;
        Line(CursorCue-FVector2D(2,0),CursorCue+FVector2D(2,0),FLinearColor::White,4.f);
        const FTransform Hull=P->Ship->GetActorTransform();
        const auto LocalSight=[&](FVector Target){return Hull.InverseTransformPosition(Target)-SurveyVessel::SeatEye;};
        if(P->DrivePhase!=EQuantumPhase::Idle)
        {
            const bool Travel=P->DrivePhase==EQuantumPhase::Travelling, Ready=P->DrivePhase==EQuantumPhase::Ready;
            const FVector Target=P->BeaconPosition(P->DriveTarget);
            const double Range=FVector::Dist(Pos,Target);
            const double Fraction=Travel?(P->DriveStartDistance-Range)/FMath::Max(1.,P->DriveStartDistance-15.e5):P->CalibrationFraction();
            const bool Clear=P->QuantumAltitudeClear(), Aligned=P->BeaconAligned();
            const FLinearColor Amber(1.f,.53f,.09f), Green(.32f,1.f,.48f);
            const FLinearColor State=Travel?Cyan:Clear && Aligned?Green:Amber;
            const FString Status=Travel?TEXT("QUANTUM TRANSIT"):!Clear?FString::Printf(TEXT("CLIMB ABOVE %.0f KM"),P->QuantumFloorKm):
                !Aligned?TEXT("ALIGN BEACON"):Ready?TEXT("READY"):
                FString::Printf(TEXT("CALIBRATION   %.0f%%"),FMath::FloorToDouble(100.*Fraction));
            if(Travel) Outline(397,2,230,34);
            else Panel(397,2,230,34);
            Text(413,4,Status,15,State);
            Line({400,32},{624,32},Trace,3);
            if(Fraction>0.) Line({400,32},{400+224*FMath::Clamp(Fraction,0.,1.),32},State,3);
            Arc(Centre,182,135,-45,45,State);Arc(Centre,182,135,135,225,State);
            if(!Travel)
            {
                const FVector2D Mark=SightPoint(LocalSight(Target),true);
                Arc(Mark,14,14,0,360,State);
                Line(Mark-FVector2D(13,13),Mark-FVector2D(19,19),State);
                Line(Mark+FVector2D(13,13),Mark+FVector2D(19,19),State);
                // The dotted ellipse contracts as sightline error closes.
                const double Error=FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(
                    P->GetActorForwardVector().Dot((Target-Pos).GetSafeNormal()),-1.,1.)));
                const double Radius=37.+FMath::Min(Error,25.)*1.25;
                for(int I=0;I<32;++I)
                {
                    const double A=I*UE_TWO_PI/32.;
                    const FVector2D Dot=Mark+FVector2D(FMath::Cos(A)*Radius,FMath::Sin(A)*Radius*.30);
                    Line(Dot,Dot+FVector2D(2,0),State,2);
                }
            }
            Text(410,298,P->TargetLabel(P->DriveTarget),15,State);
            Text(410,324,FString::Printf(TEXT("%.1f km"),Range/1.e5),13,Ice);
            if(Ready && Clear && Aligned)
            {
                Text(540,324,TEXT("Hold LMB"),13,Ice);
                Line({540,350},{627,350},Trace,2);
                if(P->HoldLaunch>0.) Line({540,350},{540+87*FMath::Min(1.,P->HoldLaunch),350},Green,3);
            }
            if(Travel) Text(540,324,TEXT("Hold B: cancel"),13,Ice);
        }
        else if(Docking)
        {
            const auto Cue=P->OrbitalStation->DockCue(Pos);
            const bool Landed=P->IsShipLanded() && Cue.RangeM<60.;
            const FLinearColor Amber(1.f,.72f,.29f);
            Panel(12,3,345,74,.96f);
            const FString Range=Cue.RangeM>999.?FString::Printf(TEXT("%.1f km"),Cue.RangeM*.001):
                FString::Printf(TEXT("%.0f m"),Cue.RangeM);
            Text(24,6,TEXT("DOCK 01     ")+Range,18,Ice);
            FString Instruction;
            switch(Cue.Leg) {
            case EMeridianDockLeg::ClearRing: Instruction=TEXT("Outboard gate / clear the ring");break;
            case EMeridianDockLeg::Entry: Instruction=TEXT("Apron entry / climb above deck");break;
            case EMeridianDockLeg::Final: Instruction=TEXT("Join inbound centreline");break;
            case EMeridianDockLeg::Berth:
                Instruction=Landed?TEXT("Landed  /  F leave seat"):FString::Printf(TEXT("Skids %.0f m   /   Axis %+.0f m"),
                    FMath::Max(0.,Cue.HeightAboveDeckM-2.2),Cue.CrossTrackM);break;
            }
            Text(24,42,Instruction,13,Amber);
            if(!Landed) {
                const FVector2D Mark=SightPoint(LocalSight(Cue.Target),true);
                // Hollow corners leave the deck paint and beacon visible.
                for(double S : {-1.,1.}) {
                    const FVector2D A=Mark+FVector2D(15*S,-10),B=Mark+FVector2D(15*S,10);
                    Line(A,B,Amber);Line(A,A-FVector2D(7*S,0),Amber);Line(B,B-FVector2D(7*S,0),Amber);
                }
                Text(FMath::Clamp(Mark.X+18.,5.,Width-52.),FMath::Clamp(Mark.Y-11.,82.,Height-29.),TEXT("01"),12,Amber);
            }
        }
        else if(Air)
        {
            int Pad=0; double Offset=0.;
            if(P->PadGuidance(Pad,Offset))
            {
                const FVector Deck=P->Port->PadPosition(Pad-1);
                const FTransform& Frame=P->Port->GetActorTransform();
                const double AGL=Frame.InverseTransformVectorNoScale(Pos-Deck).Z*.01-2.2;
                const bool Landed=Offset<50. && P->IsShipLanded();
                // Keep approach guidance above the speed tape, clear of both physical consoles.
                Panel(12,3,355,77);
                Text(24,7,FString::Printf(TEXT("HANGAR %02d    %.1f m"),Pad,Offset),18,Ice);
                Text(24,44,Landed?TEXT("Touchdown / F to leave seat"):Offset>48.?TEXT("Approach above roof / 150 m min"):
                    Offset>10.?TEXT("Centre over flight well"):P->VerticalSpeed< -5.?TEXT("Hold Alt / precision descent"):TEXT("Aligned / Alt + Ctrl to descend"),14,Cyan);
                const double H=Offset>48.?FMath::Clamp(150.+Offset*.15,150.,400.):FMath::Clamp(AGL*.5,4.,150.);
                const FVector Sight=LocalSight(Deck+Frame.GetUnitAxis(EAxis::Z)*H*100.);
                const FVector2D M=SightPoint(Sight,false);
                if(!Landed && Sight.X>0 && M.X>18 && M.X<Width-110 && M.Y>18 && M.Y<Height-25)
                {
                    for(int Side : {-1,1})
                    {
                        const FVector2D A=M+FVector2D(Side*17,-12),B=A+FVector2D(0,24);
                        Line(A,B,Cyan);Line(A,A-FVector2D(Side*7,0),Cyan);Line(B,B-FVector2D(Side*7,0),Cyan);
                    }
                    Text(M.X+23,M.Y-10,FString::Printf(TEXT("%02d / %.0f m"),Pad,H),12,Cyan);
                }
            }
        }
        return Layer+2;
    }
private:
    TWeakObjectPtr<ASurveyPawn> Pilot;
};

// The physical multifunction displays stay powered when the pilot steps into the cabin.
enum class EConsolePage { Attitude, Navigation, Bearing };

class SFlightConsole : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SFlightConsole) {}
    SLATE_END_ARGS()
    void Construct(const FArguments&,ASurveyPawn* Owner,EConsolePage InPage)
    {
        Pilot=Owner;
        Page=InPage;
        SetVisibility(EVisibility::HitTestInvisible);
        ForceVolatile(true);
    }
    FVector2D ComputeDesiredSize(float) const override {return Page==EConsolePage::Bearing?FVector2D(256,256):FVector2D(600,350);}
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,
        int32 Layer,const FWidgetStyle&,bool) const override
    {
        const auto* P=Pilot.Get();
        if(!P || !P->Ship) return Layer;
        const FLinearColor Pale(.78f,.90f,1.f), Blue(.19f,.43f,.70f), Gold(1.f,.64f,.13f);
        auto Box=[&](float X,float Y,float W,float H,FLinearColor Ink)
        {
            FSlateDrawElement::MakeBox(Out,Layer,G.ToPaintGeometry(FVector2f(W,H),FSlateLayoutTransform(FVector2f(X,Y))),
                FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,Ink);
        };
        auto Text=[&](float X,float Y,const FString& Value,int Size,FLinearColor Ink)
        {
            FSlateDrawElement::MakeText(Out,Layer+2,G.ToPaintGeometry(FVector2f(600-X,56),FSlateLayoutTransform(FVector2f(X,Y))),
                Value,FCoreStyle::GetDefaultFontStyle("Bold",Size),ESlateDrawEffect::None,Ink);
        };
        auto Line=[&](FVector2D A,FVector2D B,FLinearColor Ink,float Weight=3)
        {
            FSlateDrawElement::MakeLines(Out,Layer+1,G.ToPaintGeometry(),{FVector2f(A),FVector2f(B)},ESlateDrawEffect::None,Ink,true,Weight);
        };
        if(Page==EConsolePage::Bearing)
        {
            const FVector2D C(128,128);
            for(int Ring=1;Ring<=3;++Ring)
            {
                TArray<FVector2f> Points;
                for(int I=0;I<=48;++I)
                {
                    const double A=UE_TWO_PI*(I%48)/48.;
                    Points.Add(FVector2f(C+FVector2D(FMath::Cos(A),FMath::Sin(A))*Ring*38.));
                }
                FSlateDrawElement::MakeLines(Out,Layer+1,G.ToPaintGeometry(),MoveTemp(Points),
                    ESlateDrawEffect::None,Ring==3?Blue:Trace,true,2);
            }
            for(int I=0;I<12;++I)
            {
                const double A=UE_TWO_PI*I/12.;
                const FVector2D D(FMath::Cos(A),FMath::Sin(A));
                Line(C+D*103.,C+D*115.,Pale,2);
            }
            Line(C+FVector2D(-8,7),C-FVector2D(0,12),Pale);
            Line(C-FVector2D(0,12),C+FVector2D(8,7),Pale);
            const FVector Fix=P->BeaconPosition(P->DisplayBeacon());
            if(!Fix.IsNearlyZero())
            {
                const FVector Ray=P->Ship->GetActorQuat().UnrotateVector((Fix-P->ShipPosition()).GetSafeNormal());
                const FVector2D Mark=C+FVector2D(Ray.Y,-Ray.X)*91.;
                const FVector2D A(7,0),B(0,7);
                Line(Mark-A,Mark-B,Gold);Line(Mark-B,Mark+A,Gold);
                Line(Mark+A,Mark+B,Gold);Line(Mark+B,Mark-A,Gold);
            }
            return Layer+2;
        }
        const bool bNavigation=Page==EConsolePage::Navigation;
        Box(0,0,600,350,FLinearColor(.017f,.029f,.05f));
        Box(0,0,600,53,FLinearColor(.055f,.12f,.19f));
        Box(0,51,600,3,Blue);
        Box(12,15,6,21,Gold);
        Text(29,5,bNavigation?TEXT("NAVIGATION"):TEXT("FLIGHT SYSTEMS"),26,Pale);
        Text(478,14,bNavigation?TEXT("MFD  02"):TEXT("MFD  01"),16,Cyan);
        if(!bNavigation)
        {
            const FVector Up=P->ShipPosition().GetSafeNormal();
            const double Pitch=FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(P->Ship->GetActorForwardVector().Dot(Up),-1.,1.)));
            const double Roll=FMath::Atan2(-P->Ship->GetActorRightVector().Dot(Up),P->Ship->GetActorUpVector().Dot(Up));
            const FVector2D C(139,167),Axis(FMath::Cos(Roll),-FMath::Sin(Roll)),Down(-Axis.Y,Axis.X);
            for(int I=0;I<36;++I)
            {
                const double A=UE_TWO_PI*I/36.;
                const FVector2D D(FMath::Cos(A),FMath::Sin(A));
                Line(C+D*(I%3==0?78:84),C+D*91,Blue,2);
            }
            const double Shift=Pitch*.74;
            const FVector2D Horizon=C+Down*Shift;
            const double Half=FMath::Sqrt(78.*78.-Shift*Shift);
            Line(Horizon-Axis*Half,Horizon+Axis*Half,Cyan);
            // Fixed forward-view silhouette against the moving local horizon.
            TArray<FVector2D> Hull={{-54,5},{-16,-1},{-8,-11},{0,-17},{8,-11},{16,-1},{54,5},{18,7},{7,13},{-7,13},{-18,7},{-54,5}};
            for(int I=1;I<Hull.Num();++I) Line(C+Hull[I-1],C+Hull[I],Pale,3);
            Text(252,75,FString::Printf(TEXT("PITCH   %+.1f°"),Pitch),24,Pale);
            Text(252,127,FString::Printf(TEXT("ROLL    %+.1f°"),FMath::RadiansToDegrees(Roll)),24,Pale);
            Text(252,189,FString::Printf(TEXT("%.0f m/s"),P->IsFlying()?P->FlightSpeedMS:0.),26,Cyan);
            const TCHAR* Status=TEXT("FLIGHT");
            switch(P->DeckStatus)
            {
                case EDeckStatus::Landed: Status=TEXT("LANDED");break;
                case EDeckStatus::Landing: Status=TEXT("DESCENDING");break;
                case EDeckStatus::AlignGear: Status=TEXT("ALIGN GEAR");break;
                case EDeckStatus::Offline: Status=TEXT("STANDBY");break;
                default: break;
            }
            if(P->DrivePhase==EQuantumPhase::Travelling) Status=TEXT("QUANTUM FLIGHT");
            Line({19,266},{581,266},Blue,2);
            Text(24,280,Status,26,Gold);
            Text(340,288,P->bLaddersDeployed?TEXT("LADDER DOWN"):TEXT("LADDER STOWED"),18,Pale);
        }
        else
        {
            const bool Active=P->DrivePhase!=EQuantumPhase::Idle;
            const int Beacon=P->DisplayBeacon();
            const FVector Fix=P->BeaconPosition(Beacon);
            const double Range=FVector::Dist(P->ShipPosition(),Fix);
            Text(21,61,P->TargetLabel(Beacon),23,Pale);
            Text(21,110,Fix.IsNearlyZero()?TEXT("NO SIGNAL"):FString::Printf(TEXT("%.1f km"),Range/1.e5),36,Cyan);
            double Fraction=P->CalibrationFraction();
            const TCHAR* State=TEXT("STANDBY");
            if(P->DrivePhase==EQuantumPhase::Travelling)
            {
                State=TEXT("IN TRANSIT");
                Fraction=(P->DriveStartDistance-Range)/FMath::Max(1.,P->DriveStartDistance-15.e5);
            }
            else if(Active)
            {
                State=!P->QuantumAltitudeClear()?TEXT("ALTITUDE INHIBIT"):!P->BeaconAligned()?TEXT("ALIGN BEACON"):
                    P->DrivePhase==EQuantumPhase::Ready?TEXT("READY"):TEXT("CALIBRATION");
            }
            else if(P->LastArrival==Beacon && Range<30.e5){State=TEXT("ARRIVED");Fraction=1.;}
            Fraction=FMath::Clamp(Fraction,0.,1.);
            Text(22,204,State,24,Gold);
            Text(463,204,FString::Printf(TEXT("%.0f%%"),100.*Fraction),24,Pale);
            Box(23,259,554,15,Blue);
            if(Fraction>0) Box(23,259,554*Fraction,15,Cyan);
            Text(22,294,TEXT("QUANTUM DRIVE"),17,Pale);
            Text(403,294,Active?TEXT("B / CANCEL"):TEXT("B / PREP"),17,Cyan);
        }
        return Layer+2;
    }
private:
    TWeakObjectPtr<ASurveyPawn> Pilot;
    EConsolePage Page=EConsolePage::Attitude;
};

void ASurveyPawn::InstallCockpitProjection()
{
    // This translucent pass is composited after temporal reconstruction. Changed digits
    // and camera-fixed strokes never sample the previous frame's moving landscape.
    auto* Ink=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Survey/Vessel/M_CockpitDisplay"));
    auto Install=[&](const TCHAR* Name,FTransform Frame,FVector2D Size,double Scale,TSharedRef<SWidget> Page)
    {
        auto* Display=NewObject<UWidgetComponent>(Ship,Name);
        Display->SetupAttachment(Ship->GetRootComponent());
        Display->PrimaryComponentTick.TickGroup=TG_PostPhysics;
        Display->AddTickPrerequisiteActor(this);
        Display->SetWidgetSpace(EWidgetSpace::World);
        Display->SetDrawSize(Size);
        Frame.SetScale3D(Frame.GetScale3D()*Scale);
        Display->SetRelativeTransform(Frame);
        Display->SetBlendMode(EWidgetBlendMode::Transparent);
        Display->SetMaterial(0,Ink);
        Display->SetBackgroundColor(FLinearColor::Transparent);
        Display->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Display->SetCastShadow(false);
        Display->SetWindowFocusable(false);
        Display->RegisterComponent();
        Display->SetSlateWidget(Page);
    };
    Install(TEXT("CockpitHologram"),FTransform(FRotator(0,180,0),SurveyVessel::SeatEye+FVector(DepthCm,0,0)),
        {Width,Height},PixelCm,SNew(SCockpitProjection,this));
    for(int Side : {-1,1})
    {
        auto Frame=SurveyVessel::InstrumentMount(Side);
        Frame.AddToTranslation(Frame.GetUnitAxis(EAxis::X)*.7);
        Install(Side<0?TEXT("FlightMFD"):TEXT("NavigationMFD"),Frame,{600,350},.09,SNew(SFlightConsole,this,Side>0?EConsolePage::Navigation:EConsolePage::Attitude));
    }
    auto Scope=SurveyVessel::BearingScopeMount();
    Scope.AddToTranslation(Scope.GetUnitAxis(EAxis::X)*.65);
    Install(TEXT("BeaconBearingScope"),Scope,{256,256},.0675,SNew(SFlightConsole,this,EConsolePage::Bearing));
}
