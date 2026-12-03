#include "SurveyMode.h"
#include "PortFlightOperations.h"
#include "HudPen.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyFieldDistrict.h"
#include "SurveyOrbitalStation.h"
#include "SurveySettlement.h"
#include "SurveyShip.h"
#include "SurveyWeather.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

namespace
{
using EAlign=FHudPen::EAlign;
FLinearColor Tone(uint8 R,uint8 G,uint8 B,float A=1.f) { return FLinearColor::FromSRGBColor(FColor(R,G,B)).CopyWithNewOpacity(A); }
const FLinearColor White=Tone(247,249,250),Gold=Tone(255,205,64),Ink=Tone(12,16,20);
const FLinearColor Digits=Tone(226,243,255),Units=Tone(182,212,238),Warning=Tone(255,62,48),Caution=Tone(255,190,70);

float Ramp(double T,double From,double To) { return FMath::SmoothStep(From,To,T); }
float OutCubic(double T) { T=FMath::Clamp(T,0.,1.); return 1.-FMath::Cube(1.-T); }
float OutBack(double T) { T=FMath::Clamp(T,0.,1.)-1.; return 1.+2.4*T*T*T+1.4*T*T; }
FLinearColor Fade(FLinearColor C,float A) { C.A*=A; return C; }

// Type arrives from the left behind a few unresolved characters, then leaves the same way.
FString Decode(const FString& Full,double Characters,double Now)
{
    const int32 Known=FMath::FloorToInt(Characters);
    if(Known>=Full.Len()) return Full;
    if(Known<0) return {};
    static const TCHAR Noise[]=TEXT("<>/=+#%01X7");
    FString Shown=Full.Left(Known);
    const int32 Frame=FMath::FloorToInt(Now*28.);
    for(int32 I=0;I<2 && Known+I<Full.Len();++I)
        Shown+=Full[Known+I]==' '?TCHAR(' '):Noise[(Frame*7+I*5+Known*3)%(UE_ARRAY_COUNT(Noise)-1)];
    return Shown;
}

FString Fixed(double Value,int32 Decimals)
{
    return Decimals>1?FString::Printf(TEXT("%.2f"),Value):Decimals==1?FString::Printf(TEXT("%.1f"),Value):FString::Printf(TEXT("%.0f"),Value);
}
FString Signed(double Value,int32 Decimals) { return (Value>0.?TEXT("+"):TEXT(""))+Fixed(Value,Decimals); }

FString Distance(double Metres)
{
    return Metres>=99950.?FText::AsNumber(FMath::RoundToInt64(Metres*.001)).ToString()+TEXT(" km"):
        Metres>=1000.?FString::Printf(TEXT("%.1f km"),Metres*.001):FString::Printf(TEXT("%.0f m"),Metres);
}

struct FReading
{
    FString Name,Value,Unit;
    FLinearColor Color=Digits;
    bool bNewGroup=false;
};
}

class FMissionDisplay
{
public:
    enum class ECard : uint8 { None, New, Now, Done };

    FHudPen Pen;
    double Clock=0.,Dt=0.;

    // Arrival caption
    TArray<FString> Arrival;
    double ArrivalAge=1.e6;
    bool bArrived=false;

    // Objective card
    ECard Card=ECard::None;
    double CardAge=0.;
    FString CardText,Announced,Candidate;
    double CandidateAge=0.;
    int32 Progress=-1;
    bool bMilestone=false,bMarkerSent=false;
    double SinceProgress=0.,ClosestM=1.e30;

    // Waypoint
    FString MarkerKey;
    double MarkerAge=1.e6;
    FVector2f MarkerShown=FVector2f::ZeroVector,MarkerShift=FVector2f::ZeroVector;
    bool bMarkerShown=false,bMarkerClamped=false,bMarkerBeneath=false;
    float CardHalf=0.f;
    float NameAlpha=0.f;

    // Key prompts
    FGuidePrompts Prompts;
    float PromptAlpha=0.f;
    double PromptAge=0.;
    FString Caption;
    double CaptionAge=1.e6,CaptionUntil=0.,NoticeSeen=0.;
    FString Advisory;
    double TipAge=0.;
    int32 Tip=0;
    FVector TipStart=FVector::ZeroVector;
    double SteeringTip=0.,FreeAge=0.;

    static constexpr double ArrivalLength=6.4,CardLength=6.2,DoneLength=2.5,SendAt=2.5,Flight=.62;
    double CardEnd() const { return Card==ECard::Done?DoneLength:Card==ECard::Now?4.2:CardLength; }
    bool HoldingMarker() const { return Card==ECard::New && !bMarkerSent; }

    void Announce(ECard Kind,const FString& Text)
    {
        Card=Kind; CardText=Text; CardAge=0.; bMarkerSent=Kind!=ECard::New;
    }

    void Follow(const ASurveyPawn& Pilot,const FGuideStep& Step,const FString& Place,const FString& Time,const FString& Survey)
    {
        if(!bArrived)
        {
            bArrived=true;
            if(!Survey.IsEmpty()) Arrival.Add(Survey.ToUpper());
            Arrival.Add(Place);
            if(!Time.IsEmpty()) Arrival.Add(Time);
            ArrivalAge=0.;
            Progress=Step.Progress;
            TipStart=Pilot.GetActorLocation();
        }
        ArrivalAge+=Dt;
        if(Step.Progress>Progress && Progress>=0) { bMilestone=true; SinceProgress=0.; }
        Progress=Step.Progress;

        // Let a new instruction settle so a passing state does not interrupt the player.
        if(Step.Objective!=Candidate) { Candidate=Step.Objective; CandidateAge=0.; }
        else CandidateAge+=Dt;
        if(Card!=ECard::None)
        {
            CardAge+=Dt;
            if(CardAge>CardEnd()) Card=ECard::None;
        }
        const bool Opening=ArrivalAge<3.1 && Arrival.Num()>0;
        if(Candidate!=Announced && CandidateAge>.35 && !Opening && Card!=ECard::Done)
        {
            if(bMilestone && !Announced.IsEmpty()) Announce(ECard::Done,Announced);
            else if(!Candidate.IsEmpty()) Announce(ECard::New,Candidate);
            else Card=ECard::None;
            if(bMilestone && !Announced.IsEmpty()) Announced.Reset();
            else { Announced=Candidate; SinceProgress=0.; ClosestM=1.e30; }
            bMilestone=false;
        }
        // Bring the instruction back when the player has made no headway for a while.
        if(Step.Target.IsSet() && !Announced.IsEmpty())
        {
            const double Range=FVector::Dist(Pilot.GetActorLocation(),Step.Target.GetValue())*.01;
            if(Range<ClosestM*.9-3.) { ClosestM=Range; SinceProgress=0.; }
            else SinceProgress+=Dt;
            if(SinceProgress>70. && Card==ECard::None) { Announce(ECard::Now,Announced); SinceProgress=0.; ClosestM=Range; }
        }
    }

    void DrawArrival() const
    {
        if(ArrivalAge>ArrivalLength) return;
        const float S=Pen.S,X=FMath::Max(28.f*S,Pen.W*.045f);
        float Y=Pen.H*.80f;
        for(int32 I=0;I<Arrival.Num();++I)
        {
            const bool Heading=I==0 && Arrival.Num()>1;
            const double Start=.45+I*.42,Leave=ArrivalLength-1.35+I*.12;
            const double Count=ArrivalAge<Leave?(ArrivalAge-Start)*38.:Arrival[I].Len()*(1.-(ArrivalAge-Leave)/.55);
            const FString Shown=ArrivalAge<Start?FString():Decode(Arrival[I],Count,Clock);
            const FSlateFontInfo Font=Heading?Pen.Label(34.f,45):Pen.Label(24.f,30);
            Pen.Write(Shown,Font,X,Y,Heading?White:Fade(White,.86f),EAlign::Left,.6f);
            Y+=(Heading?35.f:30.f)*S;
        }
    }

    void DrawCard(FVector2f MarkerGoal,bool bGoal)
    {
        if(Card==ECard::None) return;
        const float S=Pen.S,X=Pen.W*.5f,Y=FMath::Max(84.f*S,Pen.H*.112f);
        const double End=CardEnd(),T=CardAge;
        const float Out=1.f-Ramp(T,End-.42,End);
        const FSlateFontInfo Heading=Pen.Label(20.f,160),Text=Pen.Label(36.f,18);
        const FString Title=ASurveyPawn::LogText(Card==ECard::New?TEXT("Guide.New"):Card==ECard::Done?TEXT("Guide.Done"):TEXT("Guide.Now")).ToString().ToUpper();
        const float TextWidth=Pen.Width(CardText,Text),Half=FMath::Max(TextWidth,Pen.Width(Title,Heading))*.5f;
        const float Opened=OutCubic((T-.06)/.42);
        CardHalf=Half;
        Pen.Band(X,Y+24.f*S,(Half*1.5f+230.f*S)*FMath::Max(.2f,Opened),88.f*S,.30f*Opened*Out);

        // The marker lands first, the rule opens from it, then the type resolves.
        const float Pop=OutBack(T/.30),Flash=1.f-Ramp(T,0.,.34);
        const FVector2f Badge(X,Y-24.f*S);
        const float Rule=(Half+26.f*S)*Opened,Gap=17.f*S;
        if(Rule>Gap)
        {
            const FLinearColor Trace=Fade(White,.42f*Out);
            Pen.Line({X-Rule,Badge.Y},{X-Gap,Badge.Y},1.2f*S,Trace);
            Pen.Line({X+Gap,Badge.Y},{X+Rule,Badge.Y},1.2f*S,Trace);
        }
        const float Arrive=Ramp(T,0.,.12);
        if(Card==ECard::Done)
        {
            Pen.Diamond(Badge,11.f*S*Pop,Fade(White,Arrive*Out));
            const float Tick=OutCubic((T-.16)/.22);
            const FVector2f A=Badge+FVector2f(-4.4f,.2f)*S,B=Badge+FVector2f(-1.2f,3.4f)*S,C=Badge+FVector2f(4.6f,-3.4f)*S;
            if(Tick>0.f) Pen.Line(A,FMath::Lerp(A,B,FMath::Min(1.f,Tick*2.5f)),2.1f*S,Fade(Ink,Out));
            if(Tick>.4f) Pen.Line(B,FMath::Lerp(B,C,(Tick-.4f)/.6f),2.1f*S,Fade(Ink,Out));
        }
        else
        {
            const float Left=Card==ECard::New && bGoal && T>SendAt?.30f:1.f;
            Marker(Badge,S*Pop*(1.f+.9f*Flash),Arrive*Out*Left);
        }
        if(Flash>0.f) Pen.Arc(Badge,(16.f+30.f*(1.f-Flash))*S,2.f*S,0.f,1.f,Fade(Card==ECard::Done?White:Gold,.8f*Flash));

        const float TitleX=X-Pen.Width(Title,Heading)*.5f;
        Pen.Write(T<.14?FString():Decode(Title,(T-.14)*42.,Clock),Heading,TitleX,Y+10.f*S,Fade(Card==ECard::Done?White:Gold,Out),EAlign::Left,.45f);
        const double Typed=T>End-.42?CardText.Len()*(1.-(T-End+.42)/.36):(T-.34)*52.;
        Pen.Write(T<.34?FString():Decode(CardText,Typed,Clock),Text,X-TextWidth*.5f,Y+49.f*S,Card==ECard::Done?Fade(White,.78f):White,EAlign::Left,.5f);

        // Carry the marker from the instruction to the place it names.
        if(Card==ECard::New && !bMarkerSent && T>=SendAt)
        {
            const double U=(T-SendAt)/Flight;
            if(bGoal && U<1.)
            {
                auto Along=[&](double V)
                {
                    V=FMath::Clamp(V,0.,1.);
                    const float E=V<.5?4.*V*V*V:1.-FMath::Cube(-2.*V+2.)*.5;
                    FVector2f P=FMath::Lerp(Badge,MarkerGoal,E);
                    P.Y-=FMath::Sin(E*UE_PI)*26.f*S;
                    return P;
                };
                for(int32 I=5;I>0;--I) Marker(Along(U-I*.035),S*(1.f-.09f*I),.26f-.04f*I);
                Marker(Along(U),S,1.f);
            }
            else { bMarkerSent=true; MarkerAge=0.; }
        }
    }

    void Marker(FVector2f At,float Scale,float Alpha) const
    {
        if(Alpha<=.004f || Scale<=.02f) return;
        Pen.Diamond(At,16.5f*Scale,Fade(Ink,.42f*Alpha),5.f*Scale);
        Pen.Diamond(At,12.f*Scale,Fade(Gold,Alpha));
        Pen.Diamond(At,4.6f*Scale,Fade(Ink,.88f*Alpha));
    }

    // Split "Alt+Ctrl  Descend" into drawn keys and an action.
    float PromptWidth(const FString& Prompt,TArray<FString>& Keys,FString& Action) const
    {
        int32 Gap=Prompt.Find(TEXT("  "));
        Keys.Reset();
        Action=Prompt.Mid(Gap+2).TrimStart();
        FString Part;
        for(const TCHAR C:Prompt.Left(Gap))
        {
            if(C=='/' || C=='+') { Keys.Add(Part); Part.Reset(); if(C=='+') Keys.Add(TEXT("+")); }
            else Part+=C;
        }
        Keys.Add(Part);
        const float S=Pen.S;
        float Total=0.f;
        for(const FString& K:Keys) Total+=(K==TEXT("+")?14.f*S:FMath::Max(28.f*S,Pen.Width(K.ToUpper(),Pen.Label(18.f,20))+15.f*S)+4.f*S);
        return Total+6.f*S+Pen.Width(Action,Pen.Label(24.f,14));
    }

    void ShowPrompts(FGuidePrompts Wanted)
    {
        const bool Same=Wanted==Prompts;
        if(Same && !Prompts.IsEmpty()) { PromptAlpha=FMath::FInterpConstantTo(PromptAlpha,1.f,Dt,7.f); PromptAge+=Dt; }
        else
        {
            PromptAlpha=FMath::FInterpConstantTo(PromptAlpha,0.f,Dt,11.f);
            if(PromptAlpha<=0.f) { Prompts=MoveTemp(Wanted); PromptAge=0.; }
        }
        if(Prompts.IsEmpty() || PromptAlpha<=0.f) return;
        const float S=Pen.S,Y=Pen.H*.765f+9.f*S*(1.f-OutCubic(PromptAlpha)),Between=34.f*S;
        TArray<FString> Keys;
        FString Action;
        float Total=0.f;
        for(const FString& P:Prompts) Total+=PromptWidth(P,Keys,Action)+Between;
        Total-=Between;
        Pen.Band(Pen.W*.5f,Y,Total*.62f+170.f*S,46.f*S,.30f*PromptAlpha);
        float X=(Pen.W-Total)*.5f;
        for(int32 I=0;I<Prompts.Num();++I)
        {
            const float Width=PromptWidth(Prompts[I],Keys,Action);
            const float Alpha=PromptAlpha*(I && !Equal(Prompts)?.86f:1.f);
            float KeyX=X;
            for(const FString& K:Keys)
            {
                if(K==TEXT("+"))
                {
                    Pen.Write(K,Pen.Label(20.f),KeyX+3.f*S,Y+7.f*S,Fade(White,Alpha),EAlign::Centre,.5f);
                    KeyX+=14.f*S;
                    continue;
                }
                const FString Cap=K.ToUpper();
                const FSlateFontInfo Font=Pen.Label(18.f,20);
                const float CapWidth=FMath::Max(28.f*S,Pen.Width(Cap,Font)+15.f*S);
                Pen.Box(KeyX-1.f*S,Y-14.f*S,CapWidth+2.f*S,30.f*S,5.f*S,Fade(Ink,.50f*Alpha));
                Pen.Box(KeyX,Y-14.f*S,CapWidth,27.f*S,4.f*S,Fade(White,.94f*Alpha));
                Pen.Write(Cap,Font,KeyX+CapWidth*.5f,Y+6.f*S,Fade(Ink,Alpha),EAlign::Centre,0.f);
                KeyX+=CapWidth+4.f*S;
            }
            Pen.Write(Action,Pen.Label(24.f,14),KeyX+6.f*S,Y+8.f*S,Fade(White,Alpha),EAlign::Left,.55f);
            X+=Width+Between;
        }
    }
    static bool Equal(const FGuidePrompts& List)
    {
        // A row of control keys has no main action.
        return List.Num()>0 && (List[0].Contains(TEXT("/")) || List.Num()==3);
    }

    void DrawCaption()
    {
        CaptionAge+=Dt;
        const double Left=CaptionUntil-Clock;
        if(Caption.IsEmpty() || Left<=0.) return;
        const float A=Ramp(CaptionAge,0.,.18)*Ramp(Left,0.,.30),S=Pen.S;
        const FSlateFontInfo Font=Pen.Body(24.f);
        TArray<FString> Words,Lines;
        Caption.ParseIntoArrayWS(Words);
        for(const FString& Word:Words)
        {
            if(Lines.IsEmpty() || Pen.Width(Lines.Last()+TEXT(" ")+Word,Font)>FMath::Min(Pen.W*.62f,900.f*S)) Lines.Add(Word);
            else Lines.Last()+=TEXT(" ")+Word;
        }
        float Widest=0.f;
        for(const FString& L:Lines) Widest=FMath::Max(Widest,Pen.Width(L,Font));
        float Y=Pen.H*.845f;
        Pen.Band(Pen.W*.5f,Y-8.f*S+(Lines.Num()-1)*15.f*S,Widest*.62f+170.f*S,(34.f+19.f*Lines.Num())*S,.24f*A);
        for(const FString& L:Lines) { Pen.Write(L,Font,Pen.W*.5f,Y,Fade(White,A),EAlign::Centre,.6f); Y+=31.f*S; }
    }

    void Say(const FString& Text,double Seconds)
    {
        Caption=Text; CaptionAge=0.; CaptionUntil=Clock+Seconds;
    }

    void DrawReadings(const TArray<FReading>& Rows) const
    {
        const float S=Pen.S,Pitch=25.f*S,Left=34.f*S;
        const FSlateFontInfo Font=Pen.Instrument(22.f),UnitFont=Pen.Body(20.f);
        const float Cell=Pen.Width(TEXT("0000000000"),Font)*.1f,Right=Left+Cell*11.2f;
        float Y=44.f*S;
        for(const FReading& R:Rows)
        {
            if(R.bNewGroup) Y+=12.f*S;
            Pen.Write(R.Name,Font,Left,Y,R.Color,EAlign::Left,.9f);
            Pen.Write(R.Value,Font,Right,Y,R.Color,EAlign::Right,.9f);
            Pen.Write(R.Unit,UnitFont,Right+8.f*S,Y,Fade(Units,.95f),EAlign::Left,.8f);
            Y+=Pitch;
        }
    }
};

FVector2f ASurveyHUD::OnScreen(const ASurveyPawn& Pilot,const FVector& World,bool& bAhead)
{
    const FVector Local=Pilot.Camera->GetComponentTransform().InverseTransformPositionNoScale(World);
    bAhead=Local.X>15.;
    if(bAhead)
    {
        const FVector P=Project(World,false);
        return FVector2f(P.X,P.Y);
    }
    // Behind the lens only the direction to turn is meaningful.
    FVector2f Turn(Local.Y,-Local.Z*.35);
    if(FMath::Abs(Turn.X)<1.f) Turn.X=1.f;
    return FVector2f(Canvas->ClipX,Canvas->ClipY)*.5f+Turn.GetSafeNormal()*(Canvas->ClipX*2.f);
}

void ASurveyHUD::DrawWaypoint(const ASurveyPawn& Pilot,const FGuideStep& Step)
{
    FMissionDisplay& M=*Mission;
    const FHudPen& Pen=M.Pen;
    const float S=Pen.S,W=Pen.W,H=Pen.H;
    if(!Step.Target.IsSet()) { M.DrawCard({W*.5f,H*.4f},false); M.bMarkerShown=false; M.MarkerKey.Reset(); return; }
    const FVector P=Pilot.GetActorLocation();
    const FVector Up=Pilot.Station.Attached()?SurveyOrbit::FrameM(Pilot.Station.PhaseRad,GetWorld()).GetUnitAxis(EAxis::Z):
        SurveySystem::IsLandable(Pilot.BodyFrame)?SurveySystem::LocalCm(Pilot.BodyFrame,Step.Target.GetValue(),GetWorld()).GetSafeNormal():FVector::UpVector;
    const double Range=FVector::Dist(P,Step.Target.GetValue())*.01;
    // Float over distant places and settle onto the object itself at arm's length.
    const FVector Point=Step.Target.GetValue()+Up*Step.Rise*FMath::SmoothStep(3.,16.,Range);
    bool Ahead=false;
    const FVector2f Raw=OnScreen(Pilot,Point,Ahead),Middle(W*.5f,H*.46f);
    const bool Data=Pilot.bFlying;
    const FBox2f Safe(FVector2f(W*(Data?.17f:.055f),H*.10f),FVector2f(W*.945f,H*.70f));
    FVector2f Goal=Raw,Direction=(Raw-Middle).GetSafeNormal();
    const bool Outside=!Ahead || !Safe.IsInside(Raw);
    if(Outside)
    {
        const FVector2f D=Raw-Middle;
        float Scale=1.f;
        if(D.X>0.f) Scale=FMath::Min(Scale,(Safe.Max.X-Middle.X)/D.X); else if(D.X<0.f) Scale=FMath::Min(Scale,(Safe.Min.X-Middle.X)/D.X);
        if(D.Y>0.f) Scale=FMath::Min(Scale,(Safe.Max.Y-Middle.Y)/D.Y); else if(D.Y<0.f) Scale=FMath::Min(Scale,(Safe.Min.Y-Middle.Y)/D.Y);
        Goal=Middle+D*Scale;
    }
    // Keep clear of the instruction while it is on screen.
    const bool Beneath=M.Card!=FMissionDisplay::ECard::None && Goal.Y<H*.245f && FMath::Abs(Goal.X-W*.5f)<M.CardHalf+90.f*S;
    if(Beneath) Goal.Y=H*.245f;
    // A change of target or edge state glides from where the marker was last drawn.
    const bool NewTarget=Step.Place!=M.MarkerKey;
    if(NewTarget) { M.MarkerKey=Step.Place; if(M.bMarkerShown) M.MarkerAge=0.; }
    if(M.bMarkerShown && (NewTarget || Outside!=M.bMarkerClamped || Beneath!=M.bMarkerBeneath)) M.MarkerShift=M.MarkerShown-Goal;
    M.bMarkerClamped=Outside;
    M.bMarkerBeneath=Beneath;
    M.MarkerShift*=FMath::Exp(-9.*M.Dt);
    const FVector2f At=Goal+M.MarkerShift;
    M.MarkerShown=At;
    // The marker belongs to the instruction on screen. It waits for a new one to be read out.
    const bool Held=!Step.Objective.IsEmpty() && (M.HoldingMarker() || M.Announced!=Step.Objective);
    M.DrawCard(At,true);
    if(Held) { M.bMarkerShown=false; return; }
    M.bMarkerShown=true;
    M.MarkerAge+=M.Dt;

    const double Age=M.MarkerAge;
    const bool Busy=M.PromptAlpha>.5f && Range<3.2 && !Pilot.bFlying;
    const float Alpha=(Busy?.32f:1.f)*FMath::SmoothStep(.5f,1.4f,float(Range));
    if(Alpha<=.01f) return;
    for(int32 I=0;I<2;++I)
    {
        const double T=(Age-I*.34)/.85;
        if(T>0. && T<1.) Pen.Arc(At,(14.f+38.f*OutCubic(T))*S,2.4f*S*(1.-T)+.4f,0.f,1.f,Fade(Gold,Alpha*(1.-T)));
    }
    const float Beat=1.f+.13f*FMath::Square(FMath::Max(0.,FMath::Sin(Age*UE_PI/1.6)))*(Outside?1.f:.35f);
    M.Marker(At,1.12f*S*Beat,Alpha);
    if(Outside)
    {
        const FVector2f Side(-Direction.Y,Direction.X),Tip=At+Direction*(30.f+3.f*FMath::Sin(Age*5.))*S,Base=Tip-Direction*9.f*S;
        const FVector2f Back[]={Tip+Direction*2.5f*S,Base+Side*10.5f*S-Direction*1.5f*S,Base-Side*10.5f*S-Direction*1.5f*S};
        const FVector2f Arrow[]={Tip,Base+Side*8.f*S,Base-Side*8.f*S};
        Pen.Shape(Back,Fade(Ink,.45f*Alpha),3.f*S);
        Pen.Shape(Arrow,Fade(Gold,Alpha));
    }
    // Range is always legible. The name shows on arrival, at the screen edge, and when looked at.
    const bool Looked=FVector2f::Distance(At,Middle)<H*.13f;
    const bool Stated=M.Card!=FMissionDisplay::ECard::None && M.CardText.Contains(Step.Place);
    M.NameAlpha=FMath::FInterpTo(M.NameAlpha,!Stated && (Age<7. || Looked || Outside)?1.f:0.f,M.Dt,7.f);
    const bool RightEdge=At.X>W*.88f,LeftEdge=At.X<W*(Data?.21f:.12f);
    const EAlign Align=RightEdge?EAlign::Right:LeftEdge?EAlign::Left:EAlign::Centre;
    const float TextX=At.X+(RightEdge?14.f*S:LeftEdge?-14.f*S:0.f);
    // From the seat, the instrument panel starts just under the horizon. Stack both lines over the marker there,
    // and always on the side away from an arrow that points off the top or bottom of the screen.
    const bool OffTop=Outside && Direction.Y<-.5f,OffBottom=Outside && Direction.Y>.5f;
    const bool Over=!OffTop && (OffBottom || (Data && !Pilot.bLocalChase));
    const float RangeY=Over?-24.f:39.f,NameY=Over?-48.f:OffTop?63.f:-25.f;
    if(Range>=2.5) Pen.Write(Distance(Range),Pen.Label(22.f,16),TextX,At.Y+RangeY*S,Fade(White,Alpha),Align,.8f);
    Pen.Write(Step.Place,Pen.Label(20.f,22),TextX,At.Y+NameY*S,Fade(White,Alpha*M.NameAlpha),Align,.8f);
}

void ASurveyHUD::DrawFlightMarks(const ASurveyPawn& Pilot,const FGuideStep& Step)
{
    const FHudPen& Pen=Mission->Pen;
    const float S=Pen.S;
    if(Step.bGate && Step.Target.IsSet())
    {
        const FVector Gate=Step.Target.GetValue(),Up=Pilot.Camera->GetUpVector(),Right=Pilot.Camera->GetRightVector();
        bool A,B;
        for(int I=0;I<40;++I)
        {
            auto Rim=[&](int N,bool& Seen){const double T=N*UE_DOUBLE_TWO_PI/40.;return OnScreen(Pilot,Gate+3400.*(Up*FMath::Sin(T)+Right*FMath::Cos(T)),Seen);};
            const FVector2f P=Rim(I,A),Q=Rim(I+1,B);
            if(A && B) Pen.Line(P,Q,2.4f*S,Fade(Gold,.85f));
        }
    }
    // Flight path marker: where the hull is actually going.
    const FVector V=Pilot.Station.Attached()?SurveyOrbit::FrameM(Pilot.Station.PhaseRad,GetWorld()).TransformVectorNoScale(Pilot.Station.RelativeStationMS()):Pilot.SystemFlight.VelocityMS;
    if(V.Size()<(Pilot.Station.Attached()?.12:4.) || V.GetSafeNormal().Dot(Pilot.Camera->GetForwardVector())<.2) return;
    bool Ahead;
    const FVector2f P=OnScreen(Pilot,Pilot.Camera->GetComponentLocation()+V.GetSafeNormal()*50000.,Ahead);
    if(!Ahead || P.X<20.f || P.Y<20.f || P.X>Pen.W-20.f || P.Y>Pen.H-20.f) return;
    for(const bool Shadow:{true,false})
    {
        const FLinearColor C=Shadow?Fade(Ink,.45f):Fade(Digits,.92f);
        const float T=(Shadow?3.6f:1.7f)*S;
        Pen.Arc(P,6.f*S,T,0.f,1.f,C);
        Pen.Line(P+FVector2f(-17.f,0.f)*S,P+FVector2f(-6.f,0.f)*S,T,C);
        Pen.Line(P+FVector2f(6.f,0.f)*S,P+FVector2f(17.f,0.f)*S,T,C);
        Pen.Line(P+FVector2f(0.f,-13.f)*S,P+FVector2f(0.f,-6.f)*S,T,C);
    }
}

void ASurveyHUD::DrawSampler(const ASurveyPawn& Pilot)
{
    if(Pilot.bRiding || Pilot.bFlying || Pilot.Station.Attached()) return;
    const FHudPen& Pen=Mission->Pen;
    const float S=Pen.S;
    if(Pilot.ScanUntil>GetWorld()->GetTimeSeconds())
    {
        bool Ahead;
        const FVector2f P=OnScreen(Pilot,Pilot.ScanPoint,Ahead);
        if(Ahead)
        {
            const double Wave=FMath::Frac(Mission->Clock/1.5);
            Pen.Arc(P,(8.f+26.f*Wave)*S,2.f*S,0.f,1.f,Fade(White,.8f*(1.-Wave)));
            Pen.Arc(P,6.f*S,2.f*S,0.f,1.f,White);
        }
    }
    FSurveyFix Fix;
    EFieldExposure Kind;
    if(Pilot.AcquireTime<=0. && !Pilot.TargetSample(Fix,Kind)) return;
    const FVector2f C(Pen.W*.5f,Pen.H*.5f);
    for(const bool Shadow:{true,false})
        for(int32 I=0;I<4;++I)
        {
            const FVector2f D(I==0?1.f:I==1?-1.f:0.f,I==2?1.f:I==3?-1.f:0.f);
            Pen.Line(C+D*5.f*S,C+D*12.f*S,(Shadow?4.f:2.f)*S,Shadow?Fade(Ink,.45f):White);
        }
    if(Pilot.AcquireTime>0.)
    {
        Pen.Arc(C,23.f*S,6.f*S,0.f,1.f,Fade(Ink,.45f));
        Pen.Arc(C,23.f*S,3.2f*S,0.f,FMath::Clamp(Pilot.AcquireTime/1.10,0.,1.),Gold);
    }
}

void ASurveyHUD::DrawDocking(const ASurveyPawn& Pilot)
{
    const auto& Visit=Pilot.Station;
    if(Visit.Access!=EStationAccess::Approach) return;
    const FHudPen& Pen=Mission->Pen;
    const float S=Pen.S;
    const FVector2f C(Pen.W*.5f,Pen.H*.5f);
    for(const float X:{-1.f,1.f}) Pen.Line(C+FVector2f(X*4.f,0.f)*S,C+FVector2f(X*11.f,0.f)*S,1.7f*S,Fade(Digits,.9f));
    Pen.Line(C+FVector2f(0.f,4.f)*S,C+FVector2f(0.f,10.f)*S,1.7f*S,Fade(Digits,.9f));
    if(Visit.bDeparting) return;
    bool Ahead;
    const FVector2f P=OnScreen(Pilot,SurveyOrbit::FrameM(Visit.PhaseRad,GetWorld()).TransformPosition(SurveyOrbit::BerthGuideM())*100.,Ahead);
    if(!Ahead) return;
    const FLinearColor Guide=Visit.CanCouple()?Tone(120,255,150):White;
    const float Size=FMath::Lerp(24.f,40.f,FMath::Clamp(1.f-float(Visit.ShipM.Size())/40.f,0.f,1.f))*S,Arm=9.f*S;
    for(const float X:{-1.f,1.f}) for(const float Y:{-1.f,1.f})
    {
        const FVector2f Corner=P+FVector2f(X,Y)*Size;
        Pen.Line(Corner,Corner-FVector2f(X*Arm,0.f),2.f*S,Guide);
        Pen.Line(Corner,Corner-FVector2f(0.f,Y*Arm),2.f*S,Guide);
    }
}

void ASurveyHUD::DrawFlightData(const ASurveyPawn& Pilot)
{
    TArray<FReading> Rows;
    auto Add=[&Rows](const TCHAR* Name,FString Value,const TCHAR* Unit=TEXT(""),FLinearColor Color=Digits,bool Group=false)
    {
        Rows.Add({Name,MoveTemp(Value),Unit,Color,Group});
    };
    const auto* PC=GetOwningPlayerController();
    const auto& Visit=Pilot.Station;
    const bool Environment=PC && PC->IsInputKeyDown(EKeys::V);
    if(Pilot.bFlying && Visit.Access!=EStationAccess::Berthed)
    {
        const bool Docking=Visit.Attached(),Transit=Pilot.SystemFlight.InTransfer();
        const FVector V=Docking?Visit.RelativeMS:Pilot.SystemFlight.VelocityMS;
        const double Speed=V.Size();
        const auto Drive=Pilot.SystemFlight.Drive;
        if(Drive==ESurveyDrive::Cruise) Add(TEXT("THR"),TEXT("CRUISE"),TEXT(""),Caution);
        else if(Drive==ESurveyDrive::Braking) Add(TEXT("THR"),TEXT("BRAKE"),TEXT(""),Caution);
        else if(Pilot.PilotLog.bBoost) Add(TEXT("THR"),TEXT("BOOST"),TEXT(""),Warning);
        else Add(TEXT("THR"),FString::FromInt(FMath::RoundToInt(Pilot.PilotLog.Throttle*100.)),TEXT("%"));
        const double Propellant=Pilot.Ship->PropellantKg;
        if(Environment || Propellant<.2*SurveyLaunch::TankKg)
            Add(TEXT("PROP"),FString::FromInt(FMath::RoundToInt(Propellant)),TEXT("kg"),Propellant<.1*SurveyLaunch::TankKg?Warning:Digits);
        const auto& Hull=Pilot.Ship->Airframe;
        if(Environment || Hull.SkinK>720.) Add(TEXT("SKIN"),Fixed(Hull.SkinK,0),TEXT("K"),Hull.SkinK>1000.?Warning:Digits);
        if(Environment || FMath::Abs(Hull.NormalG)>3.) Add(TEXT("LOAD"),Fixed(Hull.NormalG,1),TEXT("g"),Hull.CrewReserve<.7?Caution:Digits);
        if(Hull.Spar<.92) Add(TEXT("FRAME"),Fixed(100.*Hull.Spar,0),TEXT("%"),Hull.Spar<.50?Warning:Caution);
        if(Docking)
        {
            const double Off=FVector2D(Visit.ShipM.Y,Visit.ShipM.Z).Size(),Near=Visit.ShipM.Size();
            Add(TEXT("SPD"),FString::Printf(TEXT("%.2f"),Speed),TEXT("m/s"),Near<18. && Speed>.65?Warning:Digits);
            Add(TEXT("CLS"),FString::Printf(TEXT("%+.2f"),Visit.ClosingMS()),TEXT("m/s"));
            Add(TEXT("RNG"),FString::Printf(TEXT("%.1f"),Near),TEXT("m"));
            Add(TEXT("OFFS"),FString::Printf(TEXT("%.1f"),Off),TEXT("m"),Near<23. && Off>.70?Caution:Digits,true);
            Add(TEXT("ANGL"),FString::Printf(TEXT("%.1f"),Visit.AlignmentDeg()),TEXT("°"),Near<23. && Visit.AlignmentDeg()>7.?Caution:Digits);
        }
        else if(Transit)
        {
            if(Speed>=1000.) Add(TEXT("SPD"),Fixed(Speed*.001,Speed<1.e6),TEXT("km/s"));
            else Add(TEXT("SPD"),FString::Printf(TEXT("%.0f"),Speed),TEXT("m/s"));
            if(SurveySystem::IsPlanet(Pilot.BodyFrame))
                Add(TEXT("ALT"),FString::Printf(TEXT("%.0f"),Pilot.Altitude()*1.e-5),TEXT("km"));
        }
        else
        {
            const auto Air=Pilot.WeatherHere();
            if(Air.DensityKgM3>1.e-5 && Air.PressurePa>0.)
            {
                const double TrueAir=(V-Air.Wind).Size(),Sound=FMath::Sqrt(1.33*Air.PressurePa/Air.DensityKgM3);
                Add(TEXT("IAS"),FString::Printf(TEXT("%.0f"),TrueAir*FMath::Sqrt(Air.DensityKgM3/1.225)*3.6),TEXT("km/h"));
                Add(TEXT("SPD"),FString::Printf(TEXT("%.0f"),Speed*3.6),TEXT("km/h"));
                Add(TEXT("MACH"),FString::Printf(TEXT("%.2f"),TrueAir/Sound));
            }
            else Add(TEXT("SPD"),FString::Printf(TEXT("%.0f"),Speed*3.6),TEXT("km/h"));
            const double Clear=Pilot.HullClearanceM(),Climb=Pilot.VerticalSpeed;
            const bool High=Clear>=100000.;
            Add(TEXT("ALT"),High?FString::Printf(TEXT("%.1f"),Clear*.001):Clear<20.?FString::Printf(TEXT("%.1f"),FMath::Max(0.,Clear)):
                FString::Printf(TEXT("%.0f"),Clear),High?TEXT("km"):TEXT("m"));
            // The gear accepts three metres per second.
            const bool Hard=Climb<-3. && Clear<-Climb*4.;
            Add(TEXT("VS"),Signed(FMath::Abs(Climb)<.05?0.:Climb,FMath::Abs(Climb)<99.95),TEXT("m/s"),Hard?Warning:Digits);
        }
        bool Group=true;
        auto System=[&](const TCHAR* Name,FString Value,const TCHAR* Unit,FLinearColor Color){Add(Name,MoveTemp(Value),Unit,Color,Group);Group=false;};
        const double Gear=Pilot.Ship->Hardware.Gear;
        if(Gear>.005) System(TEXT("GEAR"),Gear>.995?TEXT("DOWN"):FString::FromInt(FMath::RoundToInt(Gear*100.)),Gear>.995?TEXT(""):TEXT("%"),Gear>.995?Digits:Caution);
        if(PC && !Transit && PC->IsInputKeyDown(EKeys::X)) System(TEXT("BRK"),TEXT("ON"),TEXT(""),Caution);
        if(PC && (PC->IsInputKeyDown(EKeys::LeftAlt) || PC->IsInputKeyDown(EKeys::RightAlt))) System(TEXT("FINE"),TEXT("ON"),TEXT(""),Caution);
        if(Pilot.PilotLog.bAssistOff) System(TEXT("ASST"),TEXT("OFF"),TEXT(""),Caution);
        if(!Docking && Pilot.SystemFlight.bCoursePlotted)
        {
            const FVector Goal=Pilot.LandingPointM(),Here=Pilot.GetActorLocation()*.01;
            const double Closing=SurveySystem::ClosingSpeed(Here,V,Goal),Left=FVector::Dist(Here,Goal)/FMath::Max(1.,Closing);
            if(Closing>20. && Left<5999.) Add(TEXT("ETA"),FString::Printf(TEXT("%d:%02d"),int32(Left)/60,int32(Left)%60),TEXT(""),Digits,true);
        }
    }
    if(Visit.OnFoot() && (Visit.Access!=EStationAccess::Interior || Visit.InLock()))
        Add(TEXT("LOCK"),FString::Printf(TEXT("%.1f"),Visit.LockPressurePa()*.001),TEXT("kPa"),Visit.Cycling()?Caution:Digits);
    if(Environment && !Visit.Attached())
    {
        const auto Air=Pilot.WeatherHere();
        const bool OnFoot=!Pilot.bFlying && !Pilot.bRiding;
        const bool Group=!Rows.IsEmpty();
        if(Air.PressurePa>0.)
        {
            Add(TEXT("PRES"),FString::Printf(TEXT("%.3g"),Air.PressurePa*.001),TEXT("kPa"),Digits,Group);
            Add(TEXT("TEMP"),FString::Printf(TEXT("%.0f"),Air.AirK-273.15),TEXT("°C"));
            Add(TEXT("WIND"),FString::Printf(TEXT("%.1f"),Air.Wind.Size()),TEXT("m/s"));
            if(OnFoot)
            {
                const double Sight=Pilot.VisibilityM();
                Add(TEXT("VIS"),Fixed(Sight>=1000.?FMath::Min(Sight*.001,999.):Sight,Sight>=1000.),
                    Sight>=1000.?TEXT("km"):TEXT("m"),Sight<90.?Caution:Digits);
                Add(TEXT("GRND"),FString::Printf(TEXT("%.0f"),Air.GroundK-273.15),TEXT("°C"));
            }
            else Add(TEXT("DENS"),FString::Printf(TEXT("%.3g"),Air.DensityKgM3),TEXT("kg/m³"));
        }
        else Add(TEXT("PRES"),TEXT("0"),TEXT("kPa"),Digits,Group);
        if(Air.GravityMS2>0.) Add(TEXT("GRAV"),FString::Printf(TEXT("%.2f"),Air.GravityMS2),TEXT("m/s²"));
        if(const auto* Desk=Pilot.NearbyDesk()) Add(TEXT("LOCK"),FString::Printf(TEXT("%.1f"),Desk->LockerPressure()*.001),TEXT("kPa"),Digits,true);
    }
    Mission->DrawReadings(Rows);
}

void ASurveyHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* Pilot=Cast<ASurveyPawn>(GetOwningPawn());
    if(!Pilot || !Canvas || !Pilot->Ship || Pilot->NavigationPanel.IsValid() || !Pilot->bSurveyStarted) return;
    if(!Mission) Mission=MakeShared<FMissionDisplay>();
    FMissionDisplay& M=*Mission;
    M.Pen.Begin(*Canvas);
    if(Pilot->bFlying && !Pilot->bLocalChase && !Pilot->PortDuty.DispatchOpen() && Pilot->Ship->Airframe.CrewReserve<.48)
    {
        const float Loss=1.f-float(Pilot->Ship->Airframe.CrewReserve/.48);
        M.Pen.Box(0.f,0.f,M.Pen.W,M.Pen.H,0.f,FLinearColor(0.f,0.f,0.f,Loss*.82f));
    }
    if(Pilot->PowerWatch.Open()) {DrawPowerWatch(*Pilot,M.Pen);return;}
    if(Pilot->FlightOps && Pilot->PortDuty.DispatchOpen())
    {
        if(auto* PC=GetOwningPlayerController()) Pilot->FlightOps->Draw(Pilot->PortDuty,M.Pen,*PC);
        return;
    }
    if(Pilot->FlightOps && !Pilot->bFlying && Pilot->FlightOps->AtTern(Pilot->GetActorLocation()))
        M.Pen.Write(TEXT("F  Take a port flight"),M.Pen.Label(20),M.Pen.W*.50f,M.Pen.H*.70f,White,EAlign::Centre);
    if(Pilot->bOrbitMap && Pilot->bFlying) { DrawOrbitMap(*Pilot,M.Pen); return; }
    M.Clock=GetWorld()->GetTimeSeconds();
    M.Dt=FMath::Min(GetWorld()->GetDeltaSeconds(),.1f);

    const FGuideStep Step=Pilot->CurrentGuide();
    const int32 Job=Pilot->PilotLog.Assignment;
    FString Survey;
    if(!M.bArrived && Job>=0)
    {
        static const TCHAR* const Names[]={TEXT("Dispatch.Meridian"),TEXT("Dispatch.Ferrum"),TEXT("Dispatch.Rime"),TEXT("Dispatch.Cinder"),TEXT("Dispatch.Archive")};
        Survey=ASurveyPawn::LogText(Names[Job]).ToString();
        int32 Dash=Survey.Find(TEXT(" - "));
        if(Dash!=INDEX_NONE) Survey=Survey.Mid(Dash+3);
    }
    M.Follow(*Pilot,Step,Pilot->PlaceName(),Pilot->LocalSolarTime(),Survey);

    DrawFlightData(*Pilot);
    if(Pilot->bFlying) { DrawFlightMarks(*Pilot,Step); DrawDocking(*Pilot); }
    DrawWaypoint(*Pilot,Step);
    DrawSampler(*Pilot);
    M.DrawArrival();

    // One row of keys: what the player can do here, or a control they have not used yet.
    FGuidePrompts Prompts=Pilot->CurrentPrompts(Step);
    const bool Walking=!Pilot->bFlying && !Pilot->bRiding && Pilot->Crew.Place==ECrewPlace::Ground && !Pilot->Station.Attached();
    auto Text=[](const TCHAR* Key){return ASurveyPawn::LogText(Key).ToString();};
    if(Pilot->bFlying && !Pilot->bGroundWarning && !Pilot->PilotLog.bPropulsionDisabled &&
        !Pilot->Station.Attached() && !Pilot->SystemFlight.InTransfer() && M.SteeringTip<7. && Pilot->HullClearanceM()>6.)
    {
        M.SteeringTip+=M.Dt;
        Prompts={Text(TEXT("Fly.Pitch")),Text(TEXT("Fly.Roll")),Text(TEXT("Fly.Yaw"))};
    }
    else if(Prompts.IsEmpty() && Walking && M.ArrivalAge>2.2)
    {
        const bool Moved=FVector::DistSquared(Pilot->GetActorLocation(),M.TipStart)>FMath::Square(500.);
        M.TipAge+=M.Dt;
        if(M.Tip==0)
        {
            Prompts={Text(TEXT("Tip.Walk")),Text(TEXT("Tip.Run"))};
            if(Moved && M.TipAge>2.5) { M.Tip=1; M.TipAge=0.; }
        }
        else if(M.Tip==1 && M.TipAge>4.)
        {
            Prompts={Text(Job<0 && Pilot->FiledCount()<4?TEXT("Tip.Choose"):TEXT("Tip.Log")),Text(TEXT("Tip.View"))};
            if(M.TipAge>10.) M.Tip=2;
        }
        const auto* Site=Pilot->CurrentDistrict();
        if(Pilot->BodyFrame==ESurveyBody::Ferrum && Site && !Pilot->bReadVisibility && !Pilot->RoadAdvisory().IsEmpty())
            Prompts={Text(TEXT("Tip.Visibility"))};
    }
    // Choosing a course by hand drops the survey. Say once how to pick it up again.
    M.FreeAge=Job<0 && !Pilot->PilotLog.CircuitLeg?M.FreeAge+M.Dt:0.;
    if(Prompts.IsEmpty() && Job<0 && M.FreeAge>3. && M.FreeAge<13. && !(Pilot->bAtlasSubmitted && Pilot->FiledCount()==4))
        Prompts={Text(TEXT("Tip.Choose"))};
    M.ShowPrompts(MoveTemp(Prompts));

    // Captions carry findings and failures. Steps that the objective card already announces stay off screen.
    if(Pilot->NoticeUntil>M.NoticeSeen)
    {
        M.NoticeSeen=Pilot->NoticeUntil;
        const FString& N=Pilot->Notice;
        const auto Body=Pilot->BodyFrame;
        bool Repeats=N==ASurveyPawn::ExpeditionText(TEXT("Notice.Accept")).ToString() || N==ASurveyPawn::ExpeditionText(TEXT("Notice.Sample")).ToString() ||
            (N==TEXT("Checkpoint restored") && M.ArrivalAge<1.);
        if(uint8(Body)>0 && SurveySystem::IsLandable(Body))
            Repeats|=N==ASurveyFieldDistrict::Copy(Body,TEXT("Route")).ToString() || N==ASurveyFieldDistrict::Copy(Body,TEXT("Return")).ToString();
        if(!Repeats) M.Say(N,FMath::Max(3.2,1.4+N.Len()*.055));
    }
    const FString Advisory=Pilot->bReadVisibility || Pilot->MineDust.Extinction(105.,14.,1.75)>.065?Pilot->RoadAdvisory():FString();
    if(Advisory!=M.Advisory) { M.Advisory=Advisory; if(!Advisory.IsEmpty()) M.Say(Advisory,7.); }
    M.DrawCaption();
}
