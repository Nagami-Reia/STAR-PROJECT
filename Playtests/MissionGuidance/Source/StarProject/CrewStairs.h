#pragma once

#include "CoreMinimal.h"
#include "BoardingExtension.h"

namespace CrewStairs
{
inline const FVector Landing(87.5,166.,-29.);
inline FVector StairUp(double Progress,const FCrewStairExtension& Flight,FVector Radial,FVector HullUp)
{
    return Flight.Risers && Progress<.20?FMath::Lerp(Radial,HullUp,FMath::SmoothStep(0.,.20,Progress)).GetSafeNormal():HullUp;
}
inline double DoorSidestep(double Hatch)
{
    return FMath::SmoothStep(0.,.42,Hatch)*(1.-FMath::SmoothStep(.43,.92,Hatch));
}
inline FVector Tread(int Index)
{
    if(Index<=0) return FVector(87.5,449.,-220.);
    if(Index>=8) return Landing;
    return FVector(Index==7?78.:66.5,410.-(236./6.)*(Index-1),-194.75+27.5*(Index-1));
}

inline FVector BootOnStairs(double Progress,int Foot,FVector LocalFacing=FVector(0.,-1.,0.))
{
    const double Phase=FMath::Clamp(Progress*8.,0.,8.);
    const int Next=FMath::Min(FMath::FloorToInt(Phase)+1,8);
    const int Previous=FMath::Max(0,Next-2);
    FVector P=Tread(Next-1);
    if((Next&1)==Foot)
    {
        const double T=Phase-(Next-1);
        const FVector From=Tread(Previous),To=Tread(Next);
        P=FMath::Lerp(From,To,FMath::SmoothStep(.24,.93,T));
        P.Z=FMath::Lerp(From.Z,To.Z,FMath::SmoothStep(0.,.49,T))+11.*FMath::Square(FMath::Sin(UE_PI*T));
    }
    if(Phase>=7. && (Next&1)!=Foot)
    {
        const double Finish=FMath::SmoothStep(7.2,8.,Phase);
        P=FMath::Lerp(P,Landing,Finish);
        P.Z+=4.*FMath::Sin(UE_PI*Finish);
    }
    // Centre the footprint on the tread when turning to face downhill as well as uphill.
    const FVector Along=LocalFacing.GetSafeNormal2D();
    const FVector Across=FVector::CrossProduct(FVector::UpVector,Along);
    return P+Across*(Foot?14.:-14.)-Along*6.45;
}


inline FVector BetweenTreads(double Progress)
{
    // A continuous pelvis trajectory, independent of the swing foot clearing each nosing.
    const double Phase=FMath::Clamp(Progress*8.,0.,8.);
    const int I=FMath::Min(FMath::FloorToInt(Phase),7);
    auto Mid=[](int N) {
        if(N<=0) return Tread(0);
        if(N>=8) return Landing;
        return .5*(Tread(N-1)+Tread(N));
    };
    return FMath::CubicInterp(Mid(I),.5*(Mid(I+1)-Mid(I-1)),
        Mid(I+1),.5*(Mid(I+2)-Mid(I)),Phase-I);
}

inline bool OnLanding(FVector Feet)
{
    return Feet.X>=43. && Feet.X<=166. && Feet.Y>=109. && Feet.Y<=202. && FMath::Abs(Feet.Z-Landing.Z)<31.;
}

inline double GroundEntry(FVector Feet)
{
    const FVector BottomOffset=(Feet-Tread(0)).GetAbs();
    // The rail supports a 35 cm first step; include the boot and transfer clearance.
    if(BottomOffset.X<=49. && BottomOffset.Y<=48. && BottomOffset.Z<=38.) return 0.;
    // A sloping rock can bury the lowest treads. Board where a suited boot can
    // actually step from that rock onto an exposed tread at the same height.
    for(int I=1;I<8;++I)
    {
        const FVector Offset=(Feet-Tread(I)).GetAbs();
        if(Offset.X<=47. && Offset.Y<=27. && Offset.Z<=29.)
            return (I+.5)/8.;
    }
    return -1.;
}

inline TOptional<double> ReachableStep(FVector Feet,const FCrewStairExtension& Flight)
{
    const double Main=GroundEntry(Feet);
    if(Main>=0.) return Main;
    for(int I=Flight.Risers;I>0;--I)
    {
        const FVector D=Feet-Flight.Tread(I);
        const double Depth=I==Flight.Risers?45.:16.;
        if(FMath::Abs(D.Dot(Flight.Across))<=43. && FMath::Abs(D.Dot(Flight.Outward))<=Depth && FMath::Abs(D.Dot(Flight.Up))<=27.)
            return double(-I)/8.;
    }
    return {};
}

inline FVector BetweenTreads(double Progress,const FCrewStairExtension& Flight)
{
    if(Progress>=0. || !Flight.Risers) return BetweenTreads(Progress);
    const double Step=FMath::Clamp(-8.*Progress,0.,double(Flight.Risers));
    if(Step<1.)
        return FMath::CubicInterp(Flight.Top,.25*(Tread(0)-Tread(1)),Flight.Tread(1),Flight.Tread(1)-Flight.Top,Step);
    return FMath::Lerp(Flight.Top,Flight.Bottom,Step/Flight.Risers);
}

inline FVector BootOnStairs(double Progress,int Foot,FVector Facing,const FCrewStairExtension& Flight)
{
    if(Progress>=0. || !Flight.Risers) return BootOnStairs(Progress,Foot,Facing);
    const double Step=FMath::Clamp(-8.*Progress,0.,double(Flight.Risers));
    const int Next=FMath::Min(FMath::FloorToInt(Step)+1,Flight.Risers);
    const double T=Step-(Next-1);
    FVector P=Flight.Tread(Next-1);
    if((Next&1)==Foot)
        P=FMath::Lerp(Flight.Tread(Next-2),Flight.Tread(Next),FMath::SmoothStep(.12,.91,T))+Flight.Up*(12.*FMath::Square(FMath::Sin(UE_PI*T)));
    else if(Next==Flight.Risers)
        P=FMath::Lerp(P,Flight.Bottom,FMath::SmoothStep(.20,.96,T))+Flight.Up*(5.*FMath::Sin(UE_PI*T));
    const FVector DownAlong=FVector::VectorPlaneProject(Facing,Flight.Up).GetSafeNormal();
    const FVector OnTread=FVector::CrossProduct(Flight.Up,DownAlong)*(Foot?14.:-14.)-DownAlong*6.45;
    const FVector Along=Facing.GetSafeNormal2D();
    const FVector OnHull=FVector::CrossProduct(FVector::UpVector,Along)*(Foot?14.:-14.)-Along*6.45;
    return P+FMath::Lerp(OnHull,OnTread,FMath::SmoothStep(0.,1.,Step));
}

inline FVector ApproachOffset(FVector EntryFeet,double Progress)
{
    double Entry=OnLanding(EntryFeet)?1.:GroundEntry(EntryFeet);
    if(Entry<0.) Entry=EntryFeet.Y<300.?1.:0.;
    const double Weight=1.-FMath::SmoothStep(0.,Entry>=.999?.24:.20,FMath::Abs(Progress-Entry));
    return (EntryFeet-BetweenTreads(Entry))*Weight;
}

inline FVector ApproachOffset(FVector EntryFeet,double Progress,const FCrewStairExtension& Flight)
{
    if(!Flight.Risers) return ApproachOffset(EntryFeet,Progress);
    const double Entry=OnLanding(EntryFeet)?1.:ReachableStep(EntryFeet,Flight).Get(EntryFeet.Y<300.?1.:0.);
    return (EntryFeet-BetweenTreads(Entry,Flight))*(1.-FMath::SmoothStep(0.,Entry>.999?.24:.20,FMath::Abs(Progress-Entry)));
}

inline FVector ExtensionRail(double Progress,const FCrewStairExtension& Flight)
{
    return FMath::Lerp(Flight.Rail(0),Flight.Rail(Flight.Risers),FMath::Clamp(-Progress*8./FMath::Max(1,Flight.Risers),0.,1.));
}

inline double StepDirection(FVector LocalMove) { return FMath::Clamp(-LocalMove.Y,-1.,1.); }

inline bool WithinHatch(FVector Feet)
{
    const FVector FromJamb=Feet-FVector(87.5,124.,-29.);
    return FromJamb.SizeSquared2D()<FMath::Square(93.) && FMath::Abs(FromJamb.Z)<37.;
}

inline bool WithinSeat(FVector Feet)
{
    // Reach either shoulder, the rear of the seat, or the edge of the cushion from the aisle.
    const FVector2D Offset((Feet.X-381.)/88.,(Feet.Y-12.)/102.);
    return Offset.SizeSquared()<=1. && FMath::Abs(Feet.Z+29.)<42.;
}

inline double RailWeight(double Progress)
{
    return FMath::SmoothStep(.055,.17,Progress)*(1.-FMath::SmoothStep(.67,.80,Progress));
}

inline constexpr double RailX=38.5;
inline FVector RailCentre(double Y)
{
    Y=FMath::Clamp(Y,235.,413.);
    return FVector(RailX,Y,55.25+(174.-Y)*(165./236.));
}
}
