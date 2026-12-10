#include "SurveyFlightDynamics.h"
#include "Algo/BinarySearch.h"

namespace SurveyFlight
{
FVector Thrust(FVector& Velocity,FVector Input,double LimitMS,bool Boost,bool Precision,double Dt,FVector OpposedKeys)
{
    const double Thin=FMath::Clamp((LimitMS-290.)/710.,0.,1.);
    const FVector Target=Input.GetClampedToMaxSize(1.)*(Precision?250.:Boost?100.*LimitMS:4200.);
    const bool Accelerating=Boost && !Precision && Target.Dot(Velocity)>=0. && Target.SizeSquared()>Velocity.SizeSquared();
    const bool Fast=Velocity.SizeSquared()>FMath::Square(4200.+.01);
    const double Brake=Fast ? FMath::Lerp(19500.,6400.,Thin) : FMath::Lerp(42000.,21000.,Thin);
    const double Rate=Accelerating ? FMath::Lerp(5500.,33000.,Thin) : Brake;
    const FVector Share=(Target-Velocity).GetSafeNormal().GetAbs();
    FVector Travel=FVector::ZeroVector;
    for(int Axis=0;Axis<3;++Axis) {
        double& Speed=Velocity[Axis];
        if(Share[Axis]<=UE_DOUBLE_SMALL_NUMBER) { Travel[Axis]=Speed*Dt; continue; }
        double Remaining=Dt;
        if(Speed*Input[Axis]<0. || OpposedKeys[Axis]>0.) {
            // Fire the opposing thruster until this component stops, then accelerate in the new direction.
            const double CounterRate=2.*Brake*Share[Axis];
            const double BrakingTime=FMath::Min(Remaining,FMath::Abs(Speed)/CounterRate);
            Travel[Axis]=Slew(Speed,0.,CounterRate,BrakingTime);
            Remaining-=BrakingTime;
        }
        Travel[Axis]+=Slew(Speed,Target[Axis],Share[Axis]*Rate,Remaining);
    }
    return Travel;
}

double Roll(double& Rate,int Input,double Dt,bool OpposedKeys)
{
    return Slew(Rate,Input*90.,Input || OpposedKeys?405.:185.,Dt);
}

FQuantumAlignment FQuantumAlignment::Plan(const FQuat& Hull,const FVector& DepartureDirection)
{
    FQuantumAlignment Turn;
    Turn.Start=Hull;
    const FVector Local=Hull.UnrotateVector(DepartureDirection);
    const FVector Axis=FVector::ForwardVector^Local;
    const double Sine=Axis.Size();
    Turn.Angle=FMath::Atan2(Sine,Local.X);
    // An exact about-face has two equivalent directions. Yaw about the ship's own up axis.
    if(Sine>1.e-12) Turn.LocalAxis=Axis/Sine;
    const double Degrees=FMath::RadiansToDegrees(Turn.Angle);
    // Smoothstep peaks at 1.5 times its mean rate, with peak acceleration 6*angle/duration^2.
    constexpr double MaxRate=75., MaxAcceleration=180.; // degrees/s and degrees/s^2
    Turn.Duration=FMath::Max(1.5*Degrees/MaxRate,FMath::Sqrt(6.*Degrees/MaxAcceleration));
    return Turn;
}

double FQuantumAlignment::Progress(double Seconds) const
{
    return Duration>0. ? FMath::SmoothStep(0.,Duration,Seconds) : 1.;
}

FQuat FQuantumAlignment::Attitude(double Seconds) const
{
    return (Start*FQuat(LocalAxis,Angle*Progress(Seconds))).GetNormalized();
}

FQuantumArc FQuantumArc::Plan(FVector From,FVector Beacon,double PlanetRadius,double Release)
{
    FQuantumArc R;
    R.Start=From;
    const FVector Direct=(Beacon-From).GetSafeNormal();
    R.End=Beacon-Release*Direct;
    const FVector Segment=R.End-From;
    const FVector Closest=From+Segment*FMath::Clamp(-From.Dot(Segment)/FMath::Max(1.,Segment.SizeSquared()),0.,1.);
    const double Floor=FMath::Min(From.Size(),PlanetRadius+8.e5);
    if(Closest.Size()<Floor-1.)
    {
        R.Radial=From.GetSafeNormal();
        const FVector To=Beacon.GetSafeNormal();
        R.End=Beacon+To*Release;
        R.Tangent=FVector::VectorPlaneProject(To,R.Radial);
        const double TangentLength=R.Tangent.Size();
        if(TangentLength>1.e-14)
            R.Tangent/=TangentLength;
        else
        {
            FVector Spare;
            R.Radial.FindBestAxisVectors(R.Tangent,Spare);
        }
        R.Angle=FMath::Atan2((R.Radial^To).Size(),R.Radial.Dot(To));
        R.Crown=FMath::Min(PlanetRadius*.045,PlanetRadius*R.Angle*.08);

        R.CacheArcLengths();
    }
    const double Length=R.Angle>0. ? FVector2D(R.Angle*.5*(From.Size()+R.End.Size()),R.End.Size()-From.Size()).Size() : Segment.Size();
    R.Duration=FMath::Lerp(10.3,14.6,FMath::Clamp(Length/(PlanetRadius*PI),0.,1.));
    return R;
}

void FQuantumArc::ClearStation(FVector Center,double Radius,FVector StationAxis)
{
    // A planet-clear straight departure can still pass through the orbital
    // ring on the way down. Use the actual station envelope in world space.
    if(Angle>UE_DOUBLE_SMALL_NUMBER || Start.Equals(End))return;
    const FVector Delta=End-Start;
    const double T=(Center-Start).Dot(Delta)/Delta.SizeSquared();
    if(T<=0. || T>=1.)return;
    const FVector Away=Start+Delta*T-Center;
    if(Away.SizeSquared()>=Radius*Radius)return;
    const double Half=FMath::Sqrt((Radius*Radius-Away.SizeSquared())/Delta.SizeSquared());
    if(T-Half<=0. || T+Half>=1.)return;
    Entry=T-Half;Exit=T+Half;
    FVector Side=Away.GetSafeNormal();
    if(Side.IsNearlyZero())
    {
        const FVector Unit=Delta.GetSafeNormal();
        Side=FVector::VectorPlaneProject(StationAxis,Unit).GetSafeNormal();
        if(Side.IsNearlyZero()){FVector Spare;Unit.FindBestAxisVectors(Side,Spare);}
    }
    Bypass=Side*(Radius-Away.Size());
    CacheArcLengths();
}

FQuantumArc FQuantumArc::Planetary(FVector From,FVector To,FVector Center,double Radius,double Release)
{
    auto R=Plan(From-Center,To-Center,Radius,Release);
    R.Origin=Center;R.Start+=Center;R.End+=Center;
    return R;
}
FQuantumArc FQuantumArc::Transfer(FVector From,FVector To,FVector StartCenter,double StartRadius,
                                  FVector EndCenter,double EndRadius,FVector North,double StarRadius)
{
    FQuantumArc R;R.Start=From;R.End=To;R.Duration=240.;
    auto Add=[&](FVector P){
        const double D=R.TransferPoints.IsEmpty()?0.:FVector::Distance(R.TransferPoints.Last(),P);
        if(!R.TransferPoints.IsEmpty()&&D<.01)return;
        R.ArcLengths.Add(R.ArcLengths.IsEmpty()?0.:R.ArcLengths.Last()+D);R.TransferPoints.Add(P);
    };
    // Clear each world's limb in its own frame before crossing the planetary system.
    const FVector Exit=StartCenter+North*(StartRadius+3500.e5),Entry=EndCenter+North*(EndRadius+3500.e5);
    const bool NearStart=FVector::Distance(From,StartCenter)<StartRadius+15000.e5;
    const FVector Departure=NearStart?Exit:From;
    if(NearStart){
        const auto Out=Planetary(From,Exit,StartCenter,StartRadius,0.);
        for(int J=0;J<=96;++J)Add(Out.Position(J/96.));
    }else Add(From);
    for(int J=1;J<=128;++J){
        const double U=J/128.;
        Add(FMath::Lerp(Departure,Entry,U)+North*(3.*StarRadius*FMath::Sin(UE_DOUBLE_PI*U)));
    }
    const auto In=Planetary(Entry,To,EndCenter,EndRadius,0.);
    for(int J=1;J<=96;++J)Add(In.Position(J/96.));
    return R;
}
double FQuantumArc::NextCorner(double Fraction) const
{
    if(!IsTransfer())return 1.;
    const int I=Algo::UpperBound(ArcLengths,Fraction*ArcLengths.Last()+.1);
    return ArcLengths.IsValidIndex(I)?ArcLengths[I]/ArcLengths.Last():1.;
}

double FQuantumArc::BypassWeight(double U,double& Derivative) const
{
    Derivative=0.;
    if(Bypass.IsZero())return 0.;
    if(U>=Entry && U<=Exit)return 1.;
    const double Span=U<Entry?Entry:Exit-1.;
    const double T=(U<Entry?U:U-1.)/Span;
    Derivative=6.*T*(1.-T)/Span;
    return T*T*(3.-2.*T);
}

void FQuantumArc::CacheArcLengths()
{
    // Both a planetary arc and a station detour can vary in speed with the curve parameter.
    constexpr int32 Segments=128;
    ArcLengths.Reset(Segments+1);
    ArcLengths.Add(0.);
    FVector Previous=Start;
    for(int32 I=1;I<=Segments;++I)
    {
        const FVector Point=PointAtParameter(double(I)/Segments);
        ArcLengths.Add(ArcLengths.Last()+FVector::Dist(Previous,Point));
        Previous=Point;
    }
}

double FQuantumArc::LengthCm() const
{
    return ArcLengths.IsEmpty()?FVector::Dist(Start,End):ArcLengths.Last();
}

double FQuantumArc::ParameterAtDistance(double Fraction) const
{
    Fraction=FMath::Clamp(Fraction,0.,1.);
    if(ArcLengths.IsEmpty() || Fraction==0. || Fraction==1.) return Fraction;
    const double Distance=Fraction*ArcLengths.Last();
    const int32 Next=Algo::LowerBound(ArcLengths,Distance);
    const int32 Prev=Next-1;
    const double Within=(Distance-ArcLengths[Prev])/(ArcLengths[Next]-ArcLengths[Prev]);
    return (Prev+Within)/(ArcLengths.Num()-1);
}

FVector FQuantumArc::Position(double DistanceFraction) const
{
    if(IsTransfer()){
        const double D=FMath::Clamp(DistanceFraction,0.,1.)*ArcLengths.Last();
        const int I=FMath::Clamp(Algo::LowerBound(ArcLengths,D),1,ArcLengths.Num()-1);
        return FMath::Lerp(TransferPoints[I-1],TransferPoints[I],(D-ArcLengths[I-1])/(ArcLengths[I]-ArcLengths[I-1]));
    }
    return PointAtParameter(ParameterAtDistance(DistanceFraction));
}

FVector FQuantumArc::PointAtParameter(double U) const
{
    if(U<=0.) return Start;
    if(U>=1.) return End;
    if(Angle<=UE_DOUBLE_SMALL_NUMBER)
    {
        double Slope;
        return FMath::Lerp(Start,End,U)+Bypass*BypassWeight(U,Slope);
    }
    const double H=FMath::Lerp((Start-Origin).Size(),(End-Origin).Size(),U)+Crown*FMath::Square(FMath::Sin(UE_DOUBLE_PI*U));
    return Origin+H*(Radial*FMath::Cos(Angle*U)+Tangent*FMath::Sin(Angle*U));
}

FVector FQuantumArc::Direction(double DistanceFraction) const
{
    if(IsTransfer()){
        const int I=FMath::Clamp(Algo::UpperBound(ArcLengths,FMath::Clamp(DistanceFraction,0.,1.)*ArcLengths.Last()),1,ArcLengths.Num()-1);
        return (TransferPoints[I]-TransferPoints[I-1]).GetSafeNormal();
    }
    const double U=ParameterAtDistance(DistanceFraction);
    if(Angle<=UE_DOUBLE_SMALL_NUMBER)
    {
        double Slope;BypassWeight(U,Slope);
        return (End-Start+Bypass*Slope).GetSafeNormal();
    }
    const double A=Angle*U,C=FMath::Cos(A),S=FMath::Sin(A);
    const double H=FMath::Lerp((Start-Origin).Size(),(End-Origin).Size(),U)+Crown*FMath::Square(FMath::Sin(UE_DOUBLE_PI*U));
    const double Slope=(End-Origin).Size()-(Start-Origin).Size()+Crown*UE_DOUBLE_PI*FMath::Sin(2.*UE_DOUBLE_PI*U);
    return ((Radial*C+Tangent*S)*Slope+(Tangent*C-Radial*S)*(Angle*H)).GetSafeNormal();
}
}
