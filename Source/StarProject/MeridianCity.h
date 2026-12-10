#pragma once
#include "MeridianHabitat.h"

class UProceduralMeshComponent;
namespace MeridianCity
{
    enum class EModule : uint8 { Central, Court, Park, Platform, Train, Leaf, Market, Yard, Hull, Guideway, Hoist };
    enum class ERailPhase : uint8 { Open, Closing, Running, Opening };
    enum class ELight : uint8 { Lantern, Garden, Stall, Terrace };
    // Leave the X=101 m pedestrian lane clear between the garden and station.
    constexpr double PlanterX=98.55;
    // The service cabinet shares a line with the low bed, clear of the X=92 m return path.
    constexpr double IrrigationX=94.95;
    struct FLight {
        EModule Site;
        ELight Kind;
        FVector At; // centre of the diffuser, in local deck metres
        float Lumens,Radius,Width;
    };
    inline const FLight LivingLights[]={
        {EModule::Court,ELight::Lantern,{60.,-5.4,3.48f},425,13,1.10f},
        {EModule::Court,ELight::Lantern,{73.,-5.4,3.48f},425,13,1.10f},
        {EModule::Court,ELight::Lantern,{65.,8.,3.54f},530,15,1.22f},
        {EModule::Court,ELight::Lantern,{77.,12.,3.50f},420,11,1.10f},
        {EModule::Court,ELight::Lantern,{56.8,6.8,3.64f},490,13,1.24f},
        {EModule::Court,ELight::Lantern,{64.,-1.6,3.64f},510,14,1.24f},
        {EModule::Court,ELight::Lantern,{72.2,5.6,3.64f},470,13,1.24f},
        {EModule::Park,ELight::Garden,{99.1,-12.4,1.75f},105,7,.76f},
        {EModule::Park,ELight::Garden,{94.,-2.3,3.25f},395,12,1.4f},
        {EModule::Park,ELight::Garden,{98.6,-15.8,2.87f},225,9,1.20f},
        {EModule::Park,ELight::Garden,{98.6,10.2,2.87f},225,9,1.20f},
        {EModule::Park,ELight::Garden,{99.10,4.96,2.53f},145,8,.83f},
        {EModule::Park,ELight::Garden,{98.4,12.6,1.75f},105,7,.76f},
        {EModule::Market,ELight::Stall,{88.8,-33.,2.78f},345,11,2.30f},
        {EModule::Market,ELight::Stall,{88.8,-21.5,2.78f},330,11,2.30f},
        {EModule::Market,ELight::Stall,{88.8,-10.,2.78f},390,12,2.30f},
        {EModule::Market,ELight::Stall,{88.8,1.5,2.78f},465,13,2.30f},
        {EModule::Market,ELight::Stall,{88.8,13.,2.78f},505,13,2.30f},
        {EModule::Market,ELight::Stall,{88.8,24.5,2.78f},345,11,2.30f},
        {EModule::Market,ELight::Terrace,{97.7,40.7,3.14f},240,11,1.33f},
        {EModule::Market,ELight::Terrace,{100.45,43.15,3.46f},185,9,1.18f}
    };
    constexpr int PassengerRegion=3;
    constexpr double RailAzimuth=1.75, YardAzimuth=4.5, RailX=116., RideSeconds=58., GateSeconds=1.1, DwellSeconds=22.;
    inline FTransform RailFrame(double Fraction) {
        return MeridianHabitat::DeckFrame(RailX,RailAzimuth+180.*Fraction);
    }
    inline const TCHAR* StopName(int Stop) {return Stop==1?TEXT("Glass Garden"):TEXT("Kiln Market");}
    inline FName StopId(int Stop) {return Stop==1?FName(TEXT("GARDEN.A")):FName(TEXT("MARKET.B"));}
    inline FTransform YardFrame() {return MeridianHabitat::DeckFrame(0.,180.+YardAzimuth);}
    void BuildModule(UProceduralMeshComponent& Mesh,EModule Module);
}
