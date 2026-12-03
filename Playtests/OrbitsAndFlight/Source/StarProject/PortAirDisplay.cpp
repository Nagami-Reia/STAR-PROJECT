#include "PortFlightOperations.h"
#include "HudPen.h"
#include "GameFramework/PlayerController.h"

void APortFlightOperations::DrawAir(const FPortFlightLog& F,FHudPen& P,APlayerController& PC) const
{
    using Align=FHudPen::EAlign;
    const auto& A=F.Air;
    const float S=P.S,X=51*S,Y=22*S,H=P.H;
    const FLinearColor Green=FLinearColor::FromSRGBColor(FColor(169,238,203));
    const FLinearColor White=FLinearColor::FromSRGBColor(FColor(241,243,229));
    const FLinearColor Amber=FLinearColor::FromSRGBColor(FColor(255,182,103));
    const FLinearColor Red=FLinearColor::FromSRGBColor(FColor(255,142,100));
    auto Word=[&](const FString& T,float Size,float AtX,float AtY,FLinearColor C,FHudPen::EAlign Where=FHudPen::EAlign::Left)
    {P.Write(T,P.Instrument(Size),AtX,AtY,C,Where,.75f);};
    P.Band(X+101*S,Y+35*S,163*S,48*S,.47f);
    P.Write(PortFlight::LegName(F.Contract,F.Leg),P.Label(29),X,Y+19*S,White);
    Word(FString::Printf(TEXT("HULL %d%%     %3.0f m/s"),FMath::RoundToInt(F.Integrity*100.),F.VelocityMS.Size()),19,X,Y+48*S,Green);
    Word(F.bRouteAssist?TEXT("G  TAKE CONTROL"):F.bMouseAim?TEXT("MOUSE STEERING"):TEXT("DIRECT STEERING"),15,X,Y+71*S,White);
    const bool Radar=A.Selected==EAirStore::ActiveRadar;
    const FString Gun=FString::Printf(TEXT("GUN  %03d%s"),A.Stores.Rounds,A.Heat>.9?TEXT("   HOT"):TEXT(""));
    const FString Secondary=FString::Printf(TEXT("%s %d     %s %d"),Radar?TEXT(">1 ARH"):TEXT(" 1 ARH"),A.Stores.Radar,
        Radar?TEXT(" 2 IR"):TEXT(">2 IR"),A.Stores.Infrared);
    const FString Defensive=FString::Printf(TEXT("V  CHAFF %d     H  FLARE %d"),A.Stores.Chaff,A.Stores.Flares);
    P.Band(X+128*S,H-104*S,184*S,52*S,.53f);
    Word(Gun,23,X,H-135*S,A.Heat>.9?Amber:White);
    Word(Secondary,23,X,H-104*S,Green);
    Word(Defensive,17,X,H-76*S,White);
    const FVector Fore=FRotator(F.Pitch,F.Yaw,F.Bank).Vector();
    const FTransform Frame=GetActorTransform();
    FVector2D Sight,Contact;
    const bool Mark=PC.ProjectWorldLocationToScreen(Frame.TransformPosition((F.PositionM+Fore*FMath::Max(RangeM,60.))*100.),Sight);
    if(Mark)
    {
        const FVector2f C(Sight.X,Sight.Y);
        P.Arc(C,12*S,1.7*S,0.,1.,Green);
        P.Line(C+FVector2f(-19,0)*S,C+FVector2f(-7,0)*S,1.9*S,Green);
        P.Line(C+FVector2f(7,0)*S,C+FVector2f(19,0)*S,1.9*S,Green);
        P.Line(C+FVector2f(0,-18)*S,C+FVector2f(0,-7)*S,1.9*S,Green);
    }
    const bool Projected=PC.ProjectWorldLocationToScreen(Frame.TransformPosition(ContactM*100.),Contact);
    if(Projected && A.Condition>0)
    {
        const float R=23*S;
        const float Top=Y+81*S+R;
        const float CX=FMath::Clamp(float(Contact.X),50*S,P.W-150*S);
        const float CY=FMath::Clamp(float(Contact.Y),Top,H-160*S);
        const FVector2f C(CX,CY);
        for(int32 I=0;I<4;++I)
        {
            const FVector2f D((I&1)?1.f:-1.f,(I&2)?1.f:-1.f),K=C+D*R;
            P.Line(K,K-FVector2f(D.X*8*S,0),1.9*S,Red);P.Line(K,K-FVector2f(0,D.Y*8*S),1.9*S,Red);
        }
        Word(FString::Printf(TEXT("SABLE %02d"),F.Leg+1),16,CX+R+5*S,CY-3*S,Red);
        Word(FString::Printf(TEXT("%.0f m"),RangeM),15,CX+R+5*S,CY+17*S,White);
        if(HitFlash>0.)Word(TEXT("HIT"),16,CX,CY+R+20*S,White,Align::Centre);
    }
    const bool HaveCue=A.Ready(bContactInFrame,bSight);
    FString Cue=A.Condition==0?TEXT("CONTACT BREAKING AWAY"):Radar?
        (HaveCue?TEXT("RADAR TRACK"):bContactInFrame?TEXT("ACQUIRING"):TEXT("RADAR SEARCH")):
        (HaveCue?TEXT("IR TONE"):TEXT("IR SEARCH"));
    Word(Cue,19,P.W-X,H-109*S,HaveCue?Green:White,Align::Right);
    const FString Keys=TEXT("LMB  Cannon      1 / 2  Missile      RMB  Fire      Q  Wing view");
    const float HelpY=F.bChase?H-34*S:24*S;
    P.Band(P.W*.5f,HelpY,P.Width(Keys,P.Body(18))*.53f+24*S,19*S,.59f);
    P.Write(Keys,P.Body(18),P.W*.5f,HelpY+7*S,White,Align::Centre);
    if(A.Warning!=EAirWarning::Clear)
    {
        const bool R=A.Warning==EAirWarning::Radar;
        const FString Text=R?TEXT("MISSILE  /  RADAR     V  CHAFF"):TEXT("MISSILE  /  INFRARED     H  FLARE");
        const float Mid=P.W*.5f;
        P.Band(Mid,72*S,P.Width(Text,P.Instrument(25))*.56f,24*S,.72f);
        Word(Text,25,Mid,80*S,Amber,Align::Centre);
    }
}
