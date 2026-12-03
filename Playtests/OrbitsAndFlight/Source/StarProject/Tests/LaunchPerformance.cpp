#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyFlightDynamics.h"
#include "../SurveyAirframe.h"
#include "../SurveyJournal.h"
#include "../SurveyAtmosphereModel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLaunchPerformance,"StarProject.Flight.LaunchMassAndGroundEffect",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FLaunchPerformance::RunTest(const FString&)
{
    using namespace SurveyLaunch;
    using namespace SurveyFlight;
    TestEqual(TEXT("Full launch mass in kg"),Mass(TankKg),3200.);
    TestEqual(TEXT("Empty launch mass in kg"),Mass(0.),1750.);
    TestTrue(TEXT("Removing aft tank mass moves the balance 30.8 cm forward"),
        FMath::IsNearlyEqual(BalanceCm(0.)-BalanceCm(TankKg),30.8125,1.e-6));
    TestEqual(TEXT("Induced drag at one tenth of a span"),GroundDragFactor(.1*SpanM),.524);
    TestEqual(TEXT("Induced drag at one quarter of a span"),GroundDragFactor(.25*SpanM),.765);
    FControls C;
    C.Throttle=1.;
    const double Dt=.1;
    auto Wet=Loads(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector,{},C,0.,true,Dt);
    C.VehicleKg=Mass(0.);
    auto Dry=Loads(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector,{},C,0.,true,Dt);
    TestTrue(TEXT("The same main engine delivers the same force as the tank drains"),
        FMath::IsNearlyEqual(Wet.Jets.X*Mass(TankKg),Dry.Jets.X*Mass(0.),.001));
    double Tank=Wet.Jets.Size()*Mass(TankKg)*Dt/ExhaustMS*.25;
    const double Available=Tank;
    Wet.DrawPropellant(Tank,Mass(TankKg),Dt);
    TestTrue(TEXT("The last partial burn ends exactly at empty and conserves delivered impulse"),
        Tank==0. && FMath::IsNearlyEqual(Wet.Acceleration.X*Mass(TankKg)*Dt,Available*ExhaustMS,1.e-7));
    Dry.DrawPropellant(Tank,Mass(0.),Dt);
    TestTrue(TEXT("Cold engine in vacuum coasts"),Dry.Jets.IsZero() && Dry.Acceleration.IsNearlyZero());
    const double TorqueCost=FreeFlightAttitudeForceN(FQuat::Identity,FVector(1.,0.,0.),FullKg);
    double AttitudeTank=10.;
    SurveyFlight::FLoads Turning;
    const double Fraction=Turning.DrawPropellant(AttitudeTank,FullKg,1.,TorqueCost);
    TestTrue(TEXT("A pure roll burns propellant without translating the centre of mass"),
        Fraction==1. && Turning.Acceleration.IsZero() && FMath::IsNearlyEqual(10.-AttitudeTank,FullKg*9.2565/(3.2*ExhaustMS),1.e-7));
    SurveyFlight::FLoads Combined;Combined.Acceleration=Combined.Jets=FVector(2.,0.,0.);
    double LastDrop=(TorqueCost+2.*FullKg)*.20/ExhaustMS;
    const double LastShare=Combined.DrawPropellant(LastDrop,FullKg,1.,TorqueCost);
    TestTrue(TEXT("Rotation and translation share the last available impulse"),LastDrop==0. &&
        FMath::IsNearlyEqual(LastShare,.20,1.e-8) && FMath::IsNearlyEqual(Combined.Jets.X,.4,1.e-8));
    const auto& Cinder=SurveyAtmosphere::GetPlanet(3);
    const auto Air=SurveyAtmosphere::Sample(Cinder,0.);
    const double Speed=FMath::Sqrt(2.*Mass(TankKg)*Air.GravityMS2/(Air.DensityKgM3*28.));
    AddInfo(FString::Printf(TEXT("Cinder full-mass steady lift at CL=1: %.2f m/s, surface density %.6f kg/m3"),Speed,Air.DensityKgM3));
    TestTrue(TEXT("At full mass Cinder's wings need over 650 m/s at CL=1"),Speed>650. && Speed<705.);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAtmosphericAudio,"StarProject.Atmosphere.MachineSound",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FAtmosphericAudio::RunTest(const FString&)
{
    using namespace SurveyAtmosphere;
    const double Expected[]={262.,281.,228.,262.};
    double Gain[4];
    for(int I=0;I<4;++I)
    {
        const auto& Body=GetPlanet(I);
        const auto Air=Sample(Body,0.);
        const double Speed=SoundSpeedMS(Body,Air.TemperatureK);
        Gain[I]=SoundPressureGain(Air.DensityKgM3,Speed);
        TestTrue(FString(Body.Name)+TEXT(" local acoustic travel time for 100 metres"),
            FMath::IsNearlyEqual(100./Speed,100./Expected[I],.012));
        AddInfo(FString::Printf(TEXT("%s: sound %.1f m/s, delay at 100 m %.3f s, pressure gain %.5f"),
            Body.Name,Speed,100./Speed,Gain[I]));
    }
    TestTrue(TEXT("The same vibrating panel is nearly silent on Cinder"),Gain[3]<.004 && Gain[0]>.9);
    TestTrue(TEXT("A vacuum transmits no machinery pressure"),SoundPressureGain(0.,0.)==0.);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyHeatAndLoads,"StarProject.Flight.SkinCrewAndLandingEnergy",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FSurveyHeatAndLoads::RunTest(const FString&)
{
    FSurveyAirframe Coast,Entry,Retracted,Extended,Negative;
    Coast.Step(0.,2.7,5000.,0.,0.,6.);
    TestTrue(TEXT("A fast vacuum coast radiates without aerodynamic heating or proper acceleration"),
        Coast.SkinK<284. && Coast.HeatFluxWM2==0. && Coast.NormalG==0. && Coast.CrewReserve==1.);
    Entry.Step(.013,245.,3350.,910.,6.5*9.80665,5.);
    TestTrue(TEXT("Atmospheric entry warms the measured skin, fatigues the crew and strains the spar"),
        Entry.SkinK>365. && Entry.HeatFluxWM2>180000. && Entry.CrewReserve<.5 && Entry.Spar<.99);
    const double Hot=Entry.SkinK,Tired=Entry.CrewReserve,Loaded=Entry.Spar,Response=Entry.ControlAuthority();
    Entry.Step(0.,2.7,4000.,0.,0.,16.);
    TestTrue(TEXT("Coasting recovers crew capability, radiates heat and retains structural damage"),
        Entry.SkinK<Hot && Entry.CrewReserve==1. && Entry.ControlAuthority()>Response && FMath::IsNearlyEqual(Entry.Spar,Loaded));
    Negative.Step(0.,2.7,0.,0.,-4.5*9.80665,3.);
    TestTrue(TEXT("Negative proper acceleration has its own crew limit"),Negative.CrewReserve<.9);
    const FVector Up=FVector::UpVector;
    TestEqual(TEXT("Sliding along a level deck does no normal crush work"),
        FSurveyAirframe::ClosingSpeed(FVector(24.,0.,0.),FVector::ZeroVector,FVector(0.,0.,-1.),FVector::ZeroVector,Up),0.);
    TestEqual(TEXT("Port shoe closure includes roll, the descending hull and a rising deck"),
        FSurveyAirframe::ClosingSpeed(FVector(7.,0.,-2.),FVector(-.5,0.,0.),FVector(0.,2.,-1.),FVector(0.,0.,1.),Up),4.);
    Extended.Touchdown(6.,3200.,1.);Retracted.Touchdown(6.,3200.,0.);
    TestTrue(TEXT("57.6 kJ normal contact deploys the crush travel before damaging the hull"),
        FMath::IsNearlyEqual(Extended.ImpactKJ,57.6) && Retracted.Spar<Extended.Spar && Extended.Spar<1.);
    Extended.Service(20.);
    TestEqual(TEXT("Apron repairs restore the structure"),Extended.Spar,1.);
    FSurveyPilotLog Legacy;
    TestTrue(TEXT("A journal predating skin telemetry starts serviceable"),Legacy.Airframe.Valid() && Legacy.Airframe.SkinK==284.);
    AddInfo(FString::Printf(TEXT("Entry skin %.2f K, crew reserve %.3f, spar %.4f, command authority %.3f, extended impact %.1f kJ"),
        Hot,Tired,Loaded,Response,Extended.ImpactKJ));
    return true;
}
#endif
