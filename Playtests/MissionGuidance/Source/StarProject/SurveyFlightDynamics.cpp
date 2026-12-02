#include "SurveyFlightDynamics.h"
#include "SurveyJournal.h"
#include "GameFramework/PlayerController.h"

namespace SurveyFlight
{
namespace
{
constexpr double WingAreaM2=28.;
constexpr double MainAcceleration=19., BoostAcceleration=42., LiftAcceleration=16.;

// Forces are resolved in wind axes. Integrate normal acceleration as a turn of the
// airflow vector so a stalled wing cannot add kinetic energy through a large timestep.
FVector Aerodynamics(FQuat Hull,FVector WindVelocity,const SurveyWeather::FReading& Air,
    double Gear,bool SpeedBrake,double Dt,FVector& AngularAcceleration)
{
    const double Speed=WindVelocity.Size();
    if(Speed<.01 || Air.DensityKgM3<=0. || Dt<=0.) return FVector::ZeroVector;
    const FVector Flow=WindVelocity/Speed;
    const FVector Local=Hull.UnrotateVector(Flow);
    const double Alpha=FMath::Atan2(-Local.Z,FMath::Abs(Local.X));
    const double Sideslip=FMath::Asin(FMath::Clamp(Local.Y,-1.,1.));
    const double ForwardFlow=FMath::Max(0.,Local.X);
    const double Stall=FMath::SmoothStep(FMath::DegreesToRadians(13.),FMath::DegreesToRadians(26.),FMath::Abs(Alpha));
    const double CL=ForwardFlow*FMath::Lerp(4.7*Alpha,.82*FMath::Sin(2.*Alpha),Stall);
    const double CY=ForwardFlow*FMath::Clamp(-1.7*Sideslip,-.85,.85);
    const double Q=.5*Air.DensityKgM3*Speed*Speed;
    // Tail surfaces restore pitch and yaw toward the air stream, independently of pilot damping.
    AngularAcceleration=Hull.RotateVector(FVector(0.,-2.2*Local.Z,2.8*Local.Y))*(ForwardFlow*Q/(Q+2200.));
    const double Sound=FMath::Sqrt(1.33*Air.PressurePa/FMath::Max(.000001,Air.DensityKgM3));
    const double Mach=Speed/FMath::Max(1.,Sound);
    const double WaveDrag=.013*FMath::Exp(-FMath::Square((Mach-1.07)/.32));
    const double DragArea=WingAreaM2*(.023+WaveDrag+.075*CL*CL)+1.65*Gear+
        18.*Local.Z*Local.Z+9.*Local.Y*Local.Y+(Local.X<0.?2.4:0.)+(SpeedBrake?6.5:0.);
    const FVector LiftDirection=FVector::VectorPlaneProject(Hull.GetUpVector(),Flow).GetSafeNormal();
    const FVector SideDirection=FVector::VectorPlaneProject(Hull.GetRightVector(),Flow).GetSafeNormal();
    const FVector Normal=(LiftDirection*CL+SideDirection*CY)*(Q*WingAreaM2/MassKg);
    const double Angle=FMath::Atan(Normal.Size()*Dt/Speed);
    const FVector Deflected=Flow*FMath::Cos(Angle)+Normal.GetSafeNormal()*FMath::Sin(Angle);
    const double NewSpeed=Speed/(1.+.5*Air.DensityKgM3*DragArea*Speed*Dt/MassKg);
    return (Deflected*NewSpeed-WindVelocity)/Dt;
}
}

void MoveThrottle(double& Throttle,bool& Boost,bool Increase,bool Decrease,double Dt)
{
    if(Decrease)
    {
        Boost=false;
        Throttle=FMath::Max(0.,Throttle-.82*Dt);
    }
    else if(Increase)
    {
        Throttle=FMath::Min(1.,Throttle+.74*Dt);
        Boost=Throttle>=1.;
    }
    else if(Throttle<1.) Boost=false;
}

FControls Read(APlayerController& PC,FSurveyPilotLog& Pilot,FVector2D Look,double Dt,bool Input)
{
    auto Down=[&](FKey Key){return Input && PC.IsInputKeyDown(Key);};
    auto Axis=[&](FKey Positive,FKey Negative){return int(Down(Positive))-int(Down(Negative));};
    FControls C;
    C.Precision=Down(EKeys::LeftAlt) || Down(EKeys::RightAlt);
    const bool Ctrl=Down(EKeys::LeftControl) || Down(EKeys::RightControl);
    const bool Shift=Down(EKeys::LeftShift) || Down(EKeys::RightShift);
    MoveThrottle(Pilot.Throttle,Pilot.bBoost,Shift && !C.Precision,Ctrl,Dt);
    C.Throttle=Pilot.Throttle;
    C.Boost=Pilot.bBoost && C.Throttle>=1.;
    C.Brake=Down(EKeys::X);
    C.SpeedBrake=Ctrl && !C.Precision;
    C.DampRates=!Pilot.bAssistOff;
    const int Pitch=Axis(EKeys::S,EKeys::W);
    const int Roll=Axis(EKeys::D,EKeys::A);
    const double MouseRate=FMath::Max(.001,Dt)*75.;
    C.Stick=FVector(C.Precision?0:Roll,
        FMath::Clamp((C.Precision?0:Pitch)+Look.Y/MouseRate,-1.,1.),
        FMath::Clamp(Axis(EKeys::E,EKeys::Q)+Look.X/MouseRate,-1.,1.));
    C.Translation=FVector(C.Precision?-Pitch:0,C.Precision?Roll:0,int(Down(EKeys::SpaceBar))-int(C.Precision && Ctrl));
    return C;
}

SurveyWeather::FReading StandardAir(ESurveyBody Body,FVector PositionM)
{
    SurveyWeather::FReading Reading;
    if(!SurveySystem::IsPlanet(Body)) return Reading;
    const FVector Radius=PositionM-SurveySystem::CentreM(Body);
    const FVector Up=Radius.GetSafeNormal();
    const auto& Planet=SurveyAtmosphere::GetPlanet(uint8(Body));
    const auto Air=SurveyAtmosphere::Sample(Planet,Radius.Size()-Planet.RadiusKm*1000.,FMath::Asin(Up.Z));
    const FVector East=SurveyWeather::EastAt(Up);
    Reading.Wind=East*Air.EastWindMS+Up.Cross(East)*Air.NorthWindMS;
    Reading.PressurePa=Air.PressurePa;
    Reading.DensityKgM3=Air.DensityKgM3;
    Reading.AirK=Air.TemperatureK;
    Reading.GravityMS2=Air.GravityMS2;
    return Reading;
}

FVector SystemGravity(FVector PositionM)
{
    FVector Acceleration=FVector::ZeroVector;
    for(int I=0;I<SurveySystem::LandableBodies;++I)
    {
        const auto Body=static_cast<ESurveyBody>(I);
        const auto& Planet=SurveyAtmosphere::GetPlanet(I);
        const FVector Radial=PositionM-SurveySystem::CentreM(Body);
        const double Height=FMath::Max(0.,Radial.Size()-Planet.RadiusKm*1000.);
        Acceleration-=Radial.GetSafeNormal()*SurveyAtmosphere::GravityAtAltitude(Planet,Height);
    }
    return Acceleration;
}

FLoads Loads(FQuat Hull,FVector Velocity,FVector Gravity,const SurveyWeather::FReading& Air,
    const FControls& C,double Gear,bool Armed,double Dt)
{
    FLoads Out;
    Out.Acceleration=Gravity+Aerodynamics(Hull,Velocity-Air.Wind,Air,Gear,C.Brake || C.SpeedBrake,Dt,
        Out.AerodynamicAngularAcceleration);
    if(!Armed) return Out;
    if(C.Precision)
    {
        // The docking jets can deliberately hold station at walking speed.
        const FVector Target=Hull.RotateVector(C.Translation.GetClampedToMaxSize(1.))*3.;
        const FVector Thrusters=((Target-Velocity)*2.6-Gravity).GetClampedToMaxSize(14.);
        Out.Acceleration+=Thrusters;
        Out.Main=FMath::Clamp(Thrusters.Dot(Hull.GetForwardVector())/BoostAcceleration,0.,1.);
        Out.Lift=FMath::Clamp(Thrusters.Dot(Hull.GetUpVector())/LiftAcceleration,0.,1.);
        return Out;
    }
    const double Main=C.Brake?0.:C.Throttle*(C.Boost?BoostAcceleration:MainAcceleration);
    const double Lift=C.Translation.Z*LiftAcceleration;
    Out.Acceleration+=Hull.GetForwardVector()*Main+Hull.GetUpVector()*Lift;
    if(C.Brake || (C.SpeedBrake && C.Throttle<=.001))
        Out.Acceleration-=Velocity.GetClampedToMaxSize(C.Brake?14.:6.);
    Out.Main=Main/BoostAcceleration;
    Out.Lift=FMath::Clamp(Lift/LiftAcceleration,0.,1.);
    return Out;
}

FVector AngularAcceleration(FQuat Hull,FVector Spin,const FControls& C,bool Supported)
{
    const FVector Command(Supported?0.:-C.Stick.X*100.,Supported?0.:-C.Stick.Y*58.,C.Stick.Z*37.);
    const FVector Rate=Hull.UnrotateVector(Spin);
    const FVector Target=Command*(UE_PI/180.);
    FVector Error=Target-Rate;
    if(!C.DampRates && !Supported)
        for(int I=0;I<3;++I) if(FMath::Abs(C.Stick[I])<.001) Error[I]=0.;
    const FVector Limit(5.1,3.7,2.8);
    const FVector Local=(Error*5.).BoundToBox(-Limit,Limit);
    return Hull.RotateVector(Local);
}
}
