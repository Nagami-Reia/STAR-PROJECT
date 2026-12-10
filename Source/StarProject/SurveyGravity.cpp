#include "SurveyGravity.h"
#include "SurveyMode.h"
#include "SurveyVessel.h"
#include "SurveyOrbitSystem.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyOrbitalStation.h"
#include "MeridianStationMesh.h"
#include "MeridianBerth.h"
#include "StationCity.h"
#include <array>

namespace
{
double AtmosphereTopKm(int Profile)
{
    static const auto Heights=[] {
        std::array<double,SurveyAtmosphere::PlanetCount> Result{};
        for(int I=0;I<SurveyAtmosphere::PlanetCount;++I)
            Result[I]=SurveyAtmosphere::SampleOptics(SurveyAtmosphere::GetPlanet(I),0.,0.).TopKm();
        return Result;
    }();
    return Heights[Profile];
}

bool InRoom(FVector Point,FVector Min,FVector Max)
{
    return FBox(Min,Max).IsInsideOrOn(Point);
}
}

void FSurveyGravity::MoveOnDeck(double& EyeZ,double& Speed,double FloorEyeZ,double CeilingEyeZ,bool Jump,double Dt)
{
    EyeZ=FMath::Clamp(EyeZ,FloorEyeZ,CeilingEyeZ);
    if(Jump && EyeZ<=FloorEyeZ+.01 && Speed<=0.)Speed=450.;
    if(Speed>0.) {
        const double Discriminant=Speed*Speed-2.*Standard*(CeilingEyeZ-EyeZ);
        if(Discriminant>=0.) {
            const double HitTime=(Speed-FMath::Sqrt(Discriminant))/Standard;
            if(HitTime<=Dt) { EyeZ=CeilingEyeZ;Speed=0.;Dt-=HitTime; }
        }
    }
    EyeZ+=(Speed-.5*Standard*Dt)*Dt;
    Speed-=Standard*Dt;
    if(EyeZ<=FloorEyeZ) { EyeZ=FloorEyeZ;Speed=0.; }
}

FVector ASurveyOrbitalStation::WheelVelocityAt(FVector WorldEye) const
{
    const auto Wheel=WheelFrame();
    return (-MeridianHabitat::Rate()*Wheel.GetUnitAxis(EAxis::X))^(WorldEye-Wheel.GetLocation());
}

FSurveyGravity ASurveyOrbitalStation::GravityAt(FVector WorldEye) const
{
    using namespace MeridianStation;
    using namespace MeridianHabitat;
    const FTransform& Fixed=GetActorTransform();
    if(FVector::DistSquared(WorldEye,Fixed.GetLocation())>FMath::Square(210000.))return {};

    const auto Lift=CarFrame();
    const FVector Car=Lift.InverseTransformPosition(WorldEye)*.01;
    if(InRoom(Car,{-1.97,-2.38,0.},{CarFront,2.38,2.95}))
        return {ESurveyGravity::Lift,Lift.GetUnitAxis(EAxis::Z),FSurveyGravity::Standard,0};
    if(City && City->Ready()) {
        const auto Train=City->TrainFrame();
        if(InRoom(Train.InverseTransformPosition(WorldEye)*.01,{-2.12,-6.76,0.},{2.12,6.76,3.}))
            return {ESurveyGravity::Train,Train.GetUnitAxis(EAxis::Z),FSurveyGravity::Standard,MeridianCity::PassengerRegion};
    }
    // Fixed-frame volumes follow the open apron, receiving room, lift landing and central concourse.
    const FVector LocalFixed=Fixed.InverseTransformPosition(WorldEye)*.01;
    const FVector Hub=LocalFixed-FVector(0,0,MeridianBerth::HubFloor);
    bool InHub=InRoom(Hub,{275.,115.86,-.03},{315.14,MeridianBerth::LobbyFaceY+.12,4.12});
    for(int I=0;I<MeridianBerth::PortCount;++I) {
        const double X=MeridianBerth::PortX(I);
        InHub|=InRoom(Hub,{X-1.57,MeridianBerth::LobbyFaceY-.2,-.03},{X+1.57,MeridianBerth::CollarY,3.});
        if(BerthedPort==I && BridgeOut[I]>.99)
            InHub|=InRoom(Hub,{X-.85,MeridianBerth::CollarY-.1,-.03},{X+.85,MeridianBerth::CollarY+2.56,2.7});
    }
    const FVector DockEye=LocalFixed-FVector(PadCenterX,0.,DeckZ);
    if(InHub || InRoom(DockEye,{-DeckHalfWidth,52.,0.},{DeckHalfWidth,410.,8.}) ||
       InRoom(DockEye,{-ReceivingHalfWidth,ReceivingRearY,0.},{ReceivingHalfWidth,ReceivingDoorY,5.1}) ||
       InRoom(DockEye,{-11.8,48.68,0.},{-7.4,53.92,3.3}) ||
       InRoom(DockEye,{7.4,42.30,0.},{12.6,46.10,3.6}) ||
       InRoom(DockEye,{12.5,34.2,0.},{55.85,66.6,15.6}))
        return {ESurveyGravity::Dock,Fixed.GetUnitAxis(EAxis::Z),FSurveyGravity::Standard};

    const auto Wheel=WheelFrame();
    const FVector Local=Wheel.InverseTransformPosition(WorldEye);
    const FVector Radial(0,Local.Y,Local.Z);
    const double Radius=Radial.Size();
    const int Sector=Local.Y>=0.?HabitatA:HabitatB;
    const double Arc=FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(Local.Z),FMath::Abs(Local.Y)));
    const bool Promenade=Arc<=HalfArc && FMath::Abs(Local.X)<=WindowX*100. &&
        Radius>=(FloorRadius-Ceiling)*100. && Radius<=FloorRadius*100.;
    const FVector Platform=MeridianCity::RailFrame(Sector-1).InverseTransformPosition(Local)*.01;
    const FVector Yard=MeridianCity::YardFrame().InverseTransformPosition(Local)*.01;
    if(Promenade || InRoom(Platform,{-12.,-2.32,-.02},{-2.12,2.32,3.8}) ||
       InRoom(Yard,{104.,-2.06,-.02},{180.1,2.06,4.6}) ||
       InRoom(Yard,{110.5,-35.,-.02},{115.5,1.,5.}) ||
       InRoom(Yard,{107.,-36.5,-.02},{119.,-29.5,5.}) ||
       InRoom(Yard,{174.,-1.5,-.02},{180.,17.5,5.}))
        return {ESurveyGravity::Habitat,Wheel.TransformVectorNoScale(-Radial.GetSafeNormal()),
            FMath::Square(Rate())*Radius,Sector};
    return {};
}

FSurveyGravity ASurveyPawn::GravityAt(FVector Eye) const
{
    if(bFlying && Ship && (Eye.Equals(GetActorLocation(),.01) ||
        Eye.Equals(Ship->GetActorTransform().TransformPosition(SurveyVessel::SeatEye),.01)))
        return {ESurveyGravity::Cabin,Ship->GetActorUpVector(),FSurveyGravity::Standard};
    return GravityAt(Eye,Ship?Ship->GetActorTransform():FTransform::Identity);
}

FSurveyGravity ASurveyPawn::GravityAt(FVector Eye,const FTransform& Hull) const
{
    if(Ship && SurveyVessel::ContainsEye(Hull.InverseTransformPosition(Eye)))
        return {ESurveyGravity::Cabin,Hull.GetUnitAxis(EAxis::Z),FSurveyGravity::Standard};
    if(OrbitalStation) {
        const auto Field=OrbitalStation->GravityAt(Eye);
        if(Field.Zone!=ESurveyGravity::Space)return Field;
    }
    const int I=OrbitSystem?OrbitSystem->NearestPlanet(Eye):INDEX_NONE;
    const int PlanetProfile=OrbitSystem?OrbitSystem->Orbits()[I].Profile:0;
    const auto& Planet=SurveyAtmosphere::GetPlanet(PlanetProfile);
    const FVector Offset=Eye-(OrbitSystem?OrbitSystem->Position(I,OrbitSystem->Seconds()):FVector::ZeroVector);
    const double HeightKm=Offset.Size()*1.e-5-(OrbitSystem?OrbitSystem->Orbits()[I].RadiusKm:Planet.RadiusKm);
    if(HeightKm>=AtmosphereTopKm(PlanetProfile))return {};
    return {ESurveyGravity::Planet,Offset.GetSafeNormal(),100.*SurveyAtmosphere::GravityAtAltitude(Planet,HeightKm*1000.)};
}
