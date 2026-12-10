#include "SurveyMode.h"
#include "SurveyOrbitalStation.h"
#include "MeridianBerth.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"

void ASurveyHUD::DrawBerthing(const ASurveyPawn& P)
{
    using namespace MeridianBerth;
    if(!P.OrbitalStation || P.QuantumHasControl())return;
    const auto& Fixed=P.OrbitalStation->GetActorTransform();
    const auto& Hull=P.Ship->GetActorTransform();
    const int Port=P.ClampedPort!=INDEX_NONE?P.ClampedPort:P.AutoPort!=INDEX_NONE?P.AutoPort:P.ApproachPort();
    const FLinearColor Mint(.42,.94,.81),Amber(1.,.71,.34),White(.88,.94,.95),Muted(.47,.62,.68);
    const float W=Canvas->ClipX,H=Canvas->ClipY,S=FMath::Clamp(FMath::Min(W/1120.f,H/680.f),.61f,1.35f);
    if(Port==INDEX_NONE || P.IsShipLanded()) {
        const FVector Target=Fixed.TransformPosition(ShipCentre(0)+FVector(0,3200,0));
        const double M=FVector::Dist(Target,Hull.GetLocation())*.01;
        if(P.IsShipLanded() || M>5000. || !GetOwningPlayerController())return;
        FVector2D At;
        if(GetOwningPlayerController()->ProjectWorldLocationToScreen(Target,At) &&
            At.X>5 && At.X<W-160*S && At.Y>20 && At.Y<H-30) {
            DrawLine(At.X-5*S,At.Y,At.X+5*S,At.Y,Mint);DrawLine(At.X,At.Y-5*S,At.X,At.Y+5*S,Mint);
            DrawText(FString::Printf(TEXT("AXIAL PORTS  %.0f m"),M),Mint,At.X+9*S,At.Y-8*S,GEngine->GetSmallFont(),S);
        }
        return;
    }
    const auto A=Measure(Port,Fixed,Hull,P.HullVelocity);
    const bool Docked=P.ClampedPort!=INDEX_NONE;
    const float X=W-350*S,Y=25*S;
    auto Caption=[&](const FString& Msg,float U,float V,FLinearColor Color) {
        DrawText(Msg,Color,X+U*S,Y+V*S,GEngine->GetSmallFont(),S);
    };
    auto Stroke=[&](float U,float V,float U2,float V2,FLinearColor Color,float Width=1.f) {
        DrawLine(X+U*S,Y+V*S,X+U2*S,Y+V2*S,Color,Width*S);
    };
    DrawRect({.012,.032,.045,.94},X,Y,336*S,(Docked?86:192)*S);
    Stroke(0,0,336,0,Mint,2);
    if(P.bDockKeyPending && !P.bDockKeyConsumed)Stroke(0,0,336*FMath::Min(1.,P.DockKeyTime/.8),0,Amber,4);
    Caption(PortName(Port),12,8,Mint);
    if(Docked) {
        Caption(P.bReleasing?TEXT("RELEASING  /  RETRACTING COLLAR"):
            !P.bHatchOpen?TEXT("HARD DOCK  /  H  OPEN HATCH"):
            P.OrbitalStation->BridgeWalkable(Port)?TEXT("HARD DOCK  /  PASSAGE OPEN"):TEXT("HARD DOCK  /  SEALING GANGWAY"),12,31,White);
        Caption(TEXT("X  Leave seat     Hold N  Undock"),12,57,Amber);return;
    }
    const bool Aligned=A.AxesReady();
    const bool TooFast=A.Velocity.Size()>22.;
    // Looking sideways at the station from the port hatch, nose is screen RIGHT and up is UP.
    constexpr float CX=58,CY=81,R=38;
    Stroke(CX-R,CY,CX+R,CY,Muted);Stroke(CX,CY-R,CX,CY+R,Muted);
    for(float U:{-1.f,1.f})for(float V:{-1.f,1.f}) {
        Stroke(CX+U*8,CY+V*8,CX+U*3,CY+V*8,Mint);Stroke(CX+U*8,CY+V*8,CX+U*8,CY+V*3,Mint);
    }
    const double Scale=R/FMath::Clamp(.7+.12*FMath::Abs(A.Error.Y),.7,20.);
    const float DX=CX+FMath::Clamp(-A.Error.X*Scale,-double(R),double(R));
    const float DY=CY+FMath::Clamp(A.Error.Z*Scale,-double(R),double(R));
    Stroke(DX-5,DY,DX,DY-5,Aligned?Mint:Amber,2);Stroke(DX,DY-5,DX+5,DY,Aligned?Mint:Amber,2);
    Stroke(DX+5,DY,DX,DY+5,Aligned?Mint:Amber,2);Stroke(DX,DY+5,DX-5,DY,Aligned?Mint:Amber,2);
    Caption(TEXT("HATCH VIEW"),17,127,Muted);
    Caption(FString::Printf(TEXT("Gap %.2f m    In %+.2f m/s"),A.Error.Y,-A.Velocity.Y),110,33,White);
    Caption(FString::Printf(TEXT("%s %.2f m   %s %.2f m"),A.Error.X>0?TEXT("S aft"):TEXT("W fwd"),FMath::Abs(A.Error.X),
        A.Error.Z>0?TEXT("Ctrl down"):TEXT("Space up"),FMath::Abs(A.Error.Z)),110,54,Aligned?Mint:Amber);
    Caption(FString::Printf(TEXT("Yaw %+.1f   Pitch %+.1f"),A.Attitude.Yaw,A.Attitude.Pitch),110,76,White);
    Caption(FString::Printf(TEXT("Roll %+.1f   Drift %.2f m/s"),A.Attitude.Roll,FVector2D(A.Velocity.X,A.Velocity.Z).Size()),110,97,White);
    Caption(P.AutoPort!=INDEX_NONE?(P.bOnFinal?TEXT("AUTO / FINAL APPROACH"):TEXT("AUTO / ALIGNING")):
        TooFast?TEXT("SLOW TO 22 m/s BEFORE AUTO DOCK"):
        P.bHatchOpen || P.bWingsExtended?TEXT("K  Stow wings    H  Close hatch"):
        Aligned?TEXT("ALIGNED / CLOSE BELOW 0.75 m/s"):TEXT("Mouse  Yaw / pitch    Q / E  Roll"),12,148,
        Aligned && !TooFast && !P.bHatchOpen && !P.bWingsExtended?Mint:Amber);
    Caption(P.AutoPort!=INDEX_NONE?TEXT("Flight input or hold N to cancel"):TEXT("Alt  Fine thrust    A  Close    Hold N  Auto"),12,170,White);
}
