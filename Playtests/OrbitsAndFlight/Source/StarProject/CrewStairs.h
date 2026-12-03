#pragma once

#include "CoreMinimal.h"
#include "BoardingExtension.h"

namespace CrewStairs
{
inline const FVector Landing(87.5,166.,-29.);

// The helmet leans forward with the right arm. Leave room for the full near
// plane between the eyes and the moving leaf on the top landing.
inline FVector LandingEyeOffset(FVector Offset,double Progress,double Hatch=0.)
{
    const double Weight=FMath::SmoothStep(.72,.94,Progress)*(1.-FMath::SmoothStep(.82,.99,Hatch));
    return FMath::Lerp(Offset,Offset.GetClampedToMaxSize(11.),Weight);
}

inline double HandleGaze(double Reach,double Elapsed,double Travel)
{
    // Look back into the doorway while the arm finishes the swing.
    return .82*Reach*FMath::SmoothStep(0.,.30,Elapsed)*(1.-FMath::SmoothStep(.55,.98,Travel));
}

inline FVector LandingBoom(FVector Offset,double Progress)
{
    // Approach from behind the hinge-side jamb before the door swings out.
    // Keep the boom length and leave deliberate views along the hull free.
    const double Bearing=FMath::Atan2(Offset.X,Offset.Y);
    if(Bearing>=-.10 || Bearing<=-1.56)return Offset;
    const double Weight=FMath::SmoothStep(.48,.94,Progress)*(1.-FMath::SmoothStep(1.16,1.56,-Bearing));
    const double Angle=FMath::Lerp(Bearing,-.10,Weight);
    const double Radius=Offset.Size2D();
    return FVector(Radius*FMath::Sin(Angle),Radius*FMath::Cos(Angle),Offset.Z);
}

inline FVector StairUp(double Progress,const FCrewStairExtension& Flight,FVector Radial,FVector HullUp)
{
    return Flight.Risers && Progress<.20?FMath::Lerp(Radial,HullUp,FMath::SmoothStep(0.,.20,Progress)).GetSafeNormal():HullUp;
}
inline double DoorSidestep(double Hatch)
{
    return FMath::SmoothStep(0.,.42,Hatch)*(1.-FMath::SmoothStep(.43,.92,Hatch));
}

// Move the right boot out of the doorway first. On the return the left boot leads.
inline double DoorFootTravel(double Hatch,int Foot)
{
    const double Travel=Hatch<=.43?Hatch/.42:(.92-Hatch)/.49;
    return Foot==1?FMath::SmoothStep(0.,.48,Travel):FMath::SmoothStep(.52,1.,Travel);
}

// Leave the supporting boot on the last tread until the other has landed.
inline double LandingStride(double Phase,bool Lead)
{
    return Lead?FMath::Clamp(Phase/.64,0.,1.):FMath::Clamp((Phase-.64)/.36,0.,1.);
}

// At an ordinary tread boundary both boots are down. The last stride also
// has a double support instant when the leading boot reaches the landing.
inline double RestOnStairs(double Progress,const FCrewStairExtension& Flight,double Dt)
{
    const double Phase=8.*FMath::Abs(Progress);
    const int Last=Progress<0.?Flight.Risers:8;
    double Stop=FMath::Clamp(FMath::RoundToDouble(Phase),0.,double(Last));
    const double LandingSupport=Last-1.+.64;
    if(Last>0 && FMath::Abs(Phase-LandingSupport)<FMath::Abs(Phase-Stop)) Stop=LandingSupport;
    const double Target=(Progress<0.?-Stop:Stop)/8.;
    return FMath::FInterpConstantTo(Progress,Target,Dt,1./3.5);
}

inline FVector DoorBootFacing(FVector Facing,double Step)
{
    const double Turn=FMath::Atan2(Facing.Y,-Facing.X);
    return Facing.RotateAngleAxis(FMath::RadiansToDegrees(Turn)*Step,FVector::UpVector);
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
    const bool Lead=(Next&1)==Foot;
    const double Fraction=Phase-(Next-1);
    const double T=Next==8?LandingStride(Fraction,Lead):Fraction;
    if(Lead)
    {
        const FVector From=Tread(Previous),To=Tread(Next);
        P=FMath::Lerp(From,To,FMath::SmoothStep(.24,.93,T));
        P.Z=FMath::Lerp(From.Z,To.Z,FMath::SmoothStep(0.,.49,T))+11.*FMath::Square(FMath::Sin(UE_PI*T));
    }
    else if(Next==8)
    {
        const double Finish=FMath::SmoothStep(0.,1.,T);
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
    const bool Lead=(Next&1)==Foot;
    const double Fraction=Step-(Next-1);
    const double T=Next==Flight.Risers?LandingStride(Fraction,Lead):Fraction;
    FVector P=Flight.Tread(Next-1);
    if(Lead)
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

inline FVector EntryFootOffset(FVector EntryFeet,double Progress,int Foot,const FCrewStairExtension& Flight)
{
    // The pelvis moves onto the stair before the trailing boot lifts. Release
    // each boot's initial offset during that boot's first swing.
    if(Flight.Risers || GroundEntry(EntryFeet)!=0.)return ApproachOffset(EntryFeet,Progress,Flight);
    const double Phase=Progress*8.-(Foot==1?0.:1.);
    return (EntryFeet-Tread(0))*(1.-FMath::SmoothStep(.05,.88,Phase));
}

inline FVector ExtensionRail(double Progress,const FCrewStairExtension& Flight)
{
    return FMath::Lerp(Flight.Rail(0),Flight.Rail(Flight.Risers),FMath::Clamp(-Progress*8./FMath::Max(1,Flight.Risers),0.,1.));
}

// Test the physical grating top, independently of the animation's requested boot point.
// The mesh spans the full 94 cm across the stair. The walking line is offset towards the rail.
inline bool TreadContact(FVector Probe,const FCrewStairExtension& Flight,FVector& Point)
{
    for(int Index=1;Index<=7;++Index)
    {
        const FVector Step=Tread(Index);
        if(FMath::Abs(Probe.X-87.5)<=47. && FMath::Abs(Probe.Y-Step.Y)<=18.25 &&
            FMath::Abs(Probe.Z-Step.Z)<60.)
        {
            Point=FVector(Probe.X,Probe.Y,Step.Z);
            return true;
        }
    }
    for(int Index=1;Index<=Flight.Risers;++Index)
    {
        const FVector Delta=Probe-Flight.Tread(Index);
        const double Height=Delta.Dot(Flight.Up);
        if(FMath::Abs(Delta.Dot(Flight.Across))<=46.5 && FMath::Abs(Delta.Dot(Flight.Outward))<=13.8 &&
            FMath::Abs(Height)<60.)
        {
            Point=Probe-Flight.Up*Height;
            return true;
        }
    }
    return false;
}

inline bool PlantedOnStair(double Progress,int Foot,double Hatch,const FCrewStairExtension& Flight)
{
    if(Progress>=1.)
    {
        const double Travel=DoorFootTravel(Hatch,Foot);
        return Travel<=0. || Travel>=1.;
    }
    const double Phase=FMath::Abs(Progress)*8.;
    const int Last=Progress<0.?Flight.Risers:8;
    const int Next=FMath::Min(FMath::FloorToInt(Phase)+1,Last);
    const bool Lead=(Next&1)==Foot;
    const double Fraction=Phase-(Next-1);
    if(Next!=Last)return !Lead || Fraction<=UE_SMALL_NUMBER;
    const double Swing=LandingStride(Fraction,Lead);
    return Swing<=UE_SMALL_NUMBER || Swing>=1.-UE_SMALL_NUMBER;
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

inline FVector ClearApronRail(FVector Lens)
{
    const FVector Rail=RailCentre(Lens.Y);
    const double Height=Lens.Z-Rail.Z;
    if(Height<=-96. || Height>=40.)return Lens;
    const double Near=1.-FMath::SmoothStep(29.,97.,FVector::Dist2D(Lens,Rail));
    Lens.Z+=(40.-Height)*Near*FMath::SmoothStep(-96.,-32.,Height);
    return Lens;
}
}
