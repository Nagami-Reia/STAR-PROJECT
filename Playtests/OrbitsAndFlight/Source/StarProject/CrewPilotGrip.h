#pragma once

#include "CoreMinimal.h"

// Grip sections are in the moving mesh's local centimetres, from FlightDeck.py.
namespace CrewPilotGrip
{
inline FVector Axis(int32 Side) { return Side ? FVector::ZAxisVector : FVector::YAxisVector; }
inline FVector Radial(int32 Side)
{
    return Side ? FVector(-.42,.9075,0.).GetSafeNormal() : FVector(-.60,0.,.80);
}
inline FVector FingerDirection(int32 Side)
{
    return Axis(Side).Cross(Radial(Side))*(Side ? -1. : 1.);
}

struct FSection { double Z,X,Rx,Ry; };
inline FSection Section(double Height)
{
    constexpr FSection Shape[]={
        {13.1,-1.1,3.3,3.2},{15.6,-1.4,3.3,3.29},{19.4,-1.8,3.4,3.29},
        {23.0,-2.4,3.6,3.29},{25.7,-2.9,3.8,3.29},{27.0,-3.4,3.7,3.1},
        {28.1,-3.6,3.85,3.25},{29.5,-4.0,4.2,3.5},{31.6,-4.1,4.9,4.3},{33.5,-4.6,4.0,3.9}};
    for(int32 I=1;I<UE_ARRAY_COUNT(Shape);++I)
    {
        if(Height>Shape[I].Z) continue;
        const auto& A=Shape[I-1]; const auto& B=Shape[I];
        const double T=FMath::Clamp((Height-A.Z)/(B.Z-A.Z),0.,1.);
        return {Height,FMath::Lerp(A.X,B.X,T),FMath::Lerp(A.Rx,B.Rx,T),FMath::Lerp(A.Ry,B.Ry,T)};
    }
    return Shape[UE_ARRAY_COUNT(Shape)-1];
}
inline FVector Centre(int32 Side,FVector P)
{
    return Side ? FVector(Section(P.Z).X,0.,P.Z) : FVector(.8,P.Y,22.5);
}
inline double Radius(int32 Side,FVector P,FVector RadialUnit)
{
    if(!Side) return 4.05;
    const FSection S=Section(P.Z);
    return 1./FMath::Sqrt(FMath::Square(RadialUnit.X/S.Rx)+FMath::Square(RadialUnit.Y/S.Ry));
}
inline double Clearance(int32 Side,FVector P)
{
    const FVector R=P-Centre(Side,P);
    return R.Size()-Radius(Side,P,R.GetSafeNormal(UE_SMALL_NUMBER,Radial(Side)));
}
inline FVector PalmContact(int32 Side)
{
    const FVector Slice(0.,0.,Side ? 22.8 : 22.5);
    const FVector Out=Radial(Side);
    return Centre(Side,Slice)+Out*Radius(Side,Slice,Out);
}

// Each segment passes tangentially around the material. Solve for its actual
// thickness, as a long rigid proximal phalanx cannot follow a circular arc.
inline FVector SegmentDirection(int32 Side,FVector P,double Length,double Shell,double Axial,bool Thumb)
{
    const FVector Up=Axis(Side),Out=(P-Centre(Side,P)).GetSafeNormal(UE_SMALL_NUMBER,Radial(Side));
    const FVector Tangent=Up.Cross(Out)*((Side!=0)^Thumb ? -1. : 1.);
    const double RadiusAtStart=Radius(Side,P,Out)+Shell;
    const double D=FMath::Max(UE_KINDA_SMALL_NUMBER,FVector::Dist(P,Centre(Side,P)));
    const double PlanarLength=Length*FMath::Sqrt(1.-Axial*Axial);
    const double NextRadius=FMath::Sqrt(RadiusAtStart*RadiusAtStart+FMath::Square(.45*PlanarLength));
    double Inward=FMath::Clamp((D*D+PlanarLength*PlanarLength-NextRadius*NextRadius)/(2.*D*PlanarLength),-.95,.98);
    if(D>=RadiusAtStart)
        Inward=FMath::Min(Inward,FMath::Sqrt(FMath::Max(0.,1.-FMath::Square(RadiusAtStart/D))));
    auto Aim=[&](double Angle)
    {
        return (Tangent*FMath::Sqrt(1.-Angle*Angle)-Out*Angle)*FMath::Sqrt(1.-Axial*Axial)+Up*Axial;
    };
    // The stick flares and is elliptical. Audit the chord, including between joints.
    const double StartClearance=Clearance(Side,P);
    auto Clears=[&](FVector Dir)
    {
        for(int K=1;K<=6;++K)
        {
            const double T=K/6.;
            if(Clearance(Side,P+Dir*(T*Length))+.002<FMath::Lerp(FMath::Min(Shell,StartClearance),Shell,T))return false;
        }
        return true;
    };
    if(!Clears(Aim(Inward)))
    {
        double Lo=-.96,Hi=Inward;
        for(int I=0;I<7;++I)
        {
            const double Middle=(Lo+Hi)*.5;
            if(Clears(Aim(Middle))) Lo=Middle; else Hi=Middle;
        }
        Inward=Lo;
    }
    return Aim(Inward);
}
}
