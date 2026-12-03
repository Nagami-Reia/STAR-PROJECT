#include "SurveyCruise.h"

namespace SurveyCruise
{
namespace
{
    constexpr double TransitSeconds = 142.;
    constexpr double MinimumSpeedMS = 3.e6;
    double Ceiling(double RangeM) { return FMath::Max(MinimumSpeedMS,RangeM/TransitSeconds); }
}

double PlannedSeconds(double RangeM) { return RangeM/Ceiling(RangeM)+24.; }

double LeadSeconds(double DepartureRangeM,double RemainingM)
{
    return FMath::Min(PlannedSeconds(DepartureRangeM),RemainingM/Ceiling(DepartureRangeM));
}

bool Step(SurveyEphemeris::FState& Ship,double DepartureRangeM,const SurveyEphemeris::FState& Target,
    const FVector& PredictedM,ESurveyBody DestinationBody,double Seconds,double Dt)
{
    using namespace SurveyEphemeris;
    const FVector ToTarget=Target.PositionM-Ship.PositionM;
    const double Range=ToTarget.Size();
    const FVector Relative=Ship.VelocityMS-Target.VelocityMS;
    if (Range<=5. && Relative.SizeSquared()<=25.)
    {
        Ship={Target.PositionM+Target.VelocityMS*Dt,Target.VelocityMS};
        return true;
    }
    const double Cap=Ceiling(DepartureRangeM);
    const double Acceleration=FMath::Max(550000.,Cap/5.);
    double Speed=FMath::Min3(Cap,.68*Range,FMath::Sqrt(.80*Acceleration*Range));
    FVector Direction=(PredictedM-Ship.PositionM).GetSafeNormal();
    FVector Carrier=Target.VelocityMS;
    const ESurveyBody Near=SurveyEphemeris::ReferenceAt(Ship.PositionM,Seconds);
    if (SurveySystem::IsPlanet(Near))
    {
        const auto Centre=Planet(Near,Seconds);
        const FVector Radial=Ship.PositionM-Centre.PositionM;
        const FVector Up=Radial.GetSafeNormal(), TargetRadial=Target.PositionM-Centre.PositionM;
        const double Radius=Body(Near).RadiusM;
        const double Height=Radial.Size()-Radius;
        const FVector Omega=Body(Near).Pole*(2.*UE_DOUBLE_PI/Body(Near).PeriodS);
        Carrier=Centre.VelocityMS+FVector::CrossProduct(Omega,Radial);
        double GuidanceRange=Range,ClearRadius=Radius+SurveySystem::ArrivalClearanceM*.5;
        if(Near==DestinationBody)
        {
            Carrier=Target.VelocityMS;
            const FVector TargetUp=TargetRadial.GetSafeNormal();
            const double Arc=Radius*FMath::Atan2(FVector::CrossProduct(Up,TargetUp).Size(),Up.Dot(TargetUp));
            const FVector Guide=ToTarget+TargetUp*FMath::Min(.45*Arc,80000.);
            Direction=Guide.GetSafeNormal();
            GuidanceRange=Guide.Size();
            ClearRadius=FMath::Min(ClearRadius,TargetRadial.Size()-150.);
        }
        Speed=FMath::Min(Speed,FMath::Max(1800.,Height*1.15));
        const double Along=FMath::Clamp(-Radial.Dot(Direction),0.,GuidanceRange);
        if (Along>0. && (Radial+Direction*Along).SizeSquared()<ClearRadius*ClearRadius)
        {
            FVector Tangent=FVector::VectorPlaneProject(Direction,Up).GetSafeNormal();
            if (Tangent.IsNearlyZero()) { FVector Other; Up.FindBestAxisVectors(Tangent,Other); }
            Direction=(Tangent+Up*FMath::Clamp((Radius*.08-Height)/(Radius*.08),0.,1.)).GetSafeNormal();
        }
        // Climb out of the departure world's neighbourhood before turning back across its horizon.
        if(Near!=DestinationBody && Direction.Dot(Up)<.60)
        {
            FVector Tangent=FVector::VectorPlaneProject(Direction,Up).GetSafeNormal();
            if(Tangent.IsNearlyZero()) { FVector Other; Up.FindBestAxisVectors(Tangent,Other); }
            Direction=(Tangent+Up*.75).GetSafeNormal();
        }
    }
    const FVector Before=Ship.VelocityMS;
    Ship.VelocityMS+=(Carrier+Direction*Speed-Before).GetClampedToMaxSize(Acceleration*Dt);
    Ship.PositionM+=(Before+Ship.VelocityMS)*(.5*Dt);
    return false;
}

void Brake(SurveyEphemeris::FState& Ship,const FVector& RestVelocity,double Acceleration,double Dt)
{
    const FVector Before=Ship.VelocityMS;
    Ship.VelocityMS+=(RestVelocity-Before).GetClampedToMaxSize(Acceleration*Dt);
    Ship.PositionM+=(Before+Ship.VelocityMS)*(.5*Dt);
}
}
