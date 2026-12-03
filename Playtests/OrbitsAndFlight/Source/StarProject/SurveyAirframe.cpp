#include "SurveyAirframe.h"

bool FSurveyAirframe::Valid() const
{
    return FMath::IsFinite(SkinK) && SkinK>=2. && SkinK<=2700. &&
        FMath::IsFinite(Spar) && FMath::IsWithinInclusive(Spar,0.,1.) &&
        FMath::IsFinite(CrewReserve) && FMath::IsWithinInclusive(CrewReserve,0.,1.);
}

void FSurveyAirframe::Step(double Density,double AirK,double Airspeed,double SolarWM2,double UpAcceleration,double Dt)
{
    if(Dt<=0.) return;
    constexpr double Capacity=24000.,Emissivity=.82,Sigma=5.670374419e-8;
    const double Rho=FMath::Max(0.,Density),V=FMath::Max(0.,Airspeed);
    const double Ambient=FMath::Max(2.7,AirK);
    const double Stagnation=Ambient+V*V/(2.*940.);
    // Blunt 1.1 m nose, Sutton-Graves cold-wall entry scaling and a finite hot-wall correction.
    const double ColdFlux=1.83e-4*FMath::Sqrt(Rho/1.1)*V*V*V;
    const double SkyFourth=FMath::Pow(FMath::Max(2.7,Ambient*.85),4.);
    const double h=6.*FMath::Sqrt(Rho);
    NormalG=UpAcceleration/9.80665;
    const double Limit=NormalG>=0.?4.4:2.4;
    const double Over=FMath::Max(0.,FMath::Abs(NormalG)/Limit-1.);
    for(double Left=Dt;Left>UE_DOUBLE_SMALL_NUMBER;)
    {
        const double Step=FMath::Min(Left,.5);
        Left-=Step;
        const double WallFraction=FMath::Clamp((Stagnation-SkinK)/FMath::Max(1.,Stagnation-Ambient),0.,1.);
        HeatFluxWM2=ColdFlux*WallFraction;
        const double Radiation=Emissivity*Sigma*(SkyFourth-FMath::Pow(SkinK,4.));
        const double Net=HeatFluxWM2+FMath::Max(0.,SolarWM2)*.18+Radiation+h*(Ambient-SkinK)+1.8*(291.-SkinK);
        SkinK=FMath::Clamp(SkinK+Net*Step/Capacity,2.7,2700.);
        const double HeatOver=FMath::Max(0.,SkinK-1120.)/700.;
        Spar=FMath::Max(0.,Spar-Step*(.035*Over*Over+.020*HeatOver));
    }
    // The fictional survey crew's endurance setting is directional and time-dependent.
    const double Burden=FMath::Max3(0.,(NormalG-3.8)/19.,(-NormalG-1.7)/13.);
    CrewReserve=FMath::Clamp(CrewReserve+Dt*(Burden>0.?-Burden:.062),0.,1.);
}

double FSurveyAirframe::ClosingSpeed(FVector CentreVelocityMS,FVector AngularRadS,FVector LeverM,FVector SurfaceVelocityMS,FVector Normal)
{
    const FVector Relative=CentreVelocityMS+FVector::CrossProduct(AngularRadS,LeverM)-SurfaceVelocityMS;
    return FMath::Max(0.,-Relative.Dot(Normal.GetSafeNormal()));
}

void FSurveyAirframe::Touchdown(double NormalMS,double MassKg,double Gear)
{
    const double Speed=FMath::Max(0.,NormalMS);
    ImpactKJ=.0005*FMath::Max(0.,MassKg)*Speed*Speed;
    const double Absorbed=FMath::Lerp(6100.,31000.,FMath::Clamp(Gear,0.,1.));
    // Crush work at the contact shoes is recovered elastically up to the suspension rating.
    Spar=FMath::Max(0.,Spar-FMath::Max(0.,ImpactKJ*1000.-Absorbed)/510000.);
}

void FSurveyAirframe::Service(double Seconds)
{
    Spar=FMath::Min(1.,Spar+.012*FMath::Max(0.,Seconds));
}

double FSurveyAirframe::ControlAuthority() const
{
    return (.44+.56*Spar)*(.22+.78*FMath::SmoothStep(.07,.73,CrewReserve));
}
