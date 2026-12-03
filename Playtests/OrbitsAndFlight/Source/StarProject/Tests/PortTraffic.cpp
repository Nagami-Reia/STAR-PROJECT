#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../PortCraftPerformance.h"
#include "../PortFlightLog.h"
#include "../MeridianLayout.h"
#include "../SurveyJournal.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPortTraffic,"StarProject.Campaign.PortTrafficAndCivicRoute",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FPortTraffic::RunTest(const FString&)
{
    FPortFlightLog Route;
    Route.Start(EPortContract::Express,ESurveyBody::Meridian,false);
    const FVector Old=PortFlight::GateM(Route.Contract,2,0),New=PortFlight::GateM(Route.Contract,2,Route.RouteEdition);
    TestTrue(TEXT("Old checkpoints use their recorded short route; new flights reach the Civic Commons"),
        Old.X<2000. && FMath::Abs(New.X-MeridianLayout::CityStationM)<65. && FMath::Abs(New.Y)<40.);
    TestTrue(TEXT("Dispatch starts on the apron with the gear down"),
        Route.PositionM.Z<2. && Route.VelocityMS.IsZero() && Route.bGearDown);
    Route.Leg=1;Route.bWingAtRelay=true;Route.Seconds=22.;
    Route.NearbyTraffic.SetNum(2);
    Route.NearbyTraffic[1].PositionM=FVector(364.,-18.,94.);
    Route.NearbyTraffic[1].VelocityMS=FVector(34.,1.,-.5);
    Route.NearbyTraffic[1].AnglesDeg=FVector(-1.,4.,12.);
    auto* Journal=NewObject<USurveyJournal>();Journal->Version=USurveyJournal::CurrentVersion;Journal->Generation=1;
    Journal->PortFlight=Route;
    TArray<uint8> Bytes;
    if(TestTrue(TEXT("The current flight can be checkpointed"),UGameplayStatics::SaveGameToMemory(Journal,Bytes)))
    {
        const auto* Saved=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes));
        const bool FlightRestored=Saved && Saved->PortFlight.Valid() && Saved->PortFlight.NearbyTraffic.Num()==2;
        if(TestTrue(TEXT("Reload retains the formation size"),FlightRestored))
        {
            const auto& Unit=Saved->PortFlight.NearbyTraffic[1];
            TestTrue(TEXT("Position, attitude, velocity and the wing order all survive reload"),
                Unit.PositionM.Equals(Route.NearbyTraffic[1].PositionM) && Unit.VelocityMS.Equals(Route.NearbyTraffic[1].VelocityMS) &&
                Unit.AnglesDeg.Equals(Route.NearbyTraffic[1].AnglesDeg) && Saved->PortFlight.bWingAtRelay);
        }
    }
    Route.Start(EPortContract::Redbank,ESurveyBody::Ferrum,false);
    TestTrue(TEXT("A new shift calls the wing home and must approach the working shelter"),
        !Route.bWingAtRelay && Route.NearbyTraffic.IsEmpty() && Route.ServiceRange()<35.);
    for(int I=0;I<3;++I)
    {
        const auto& Rig=FPortCraftPerformance::Get(I);
        FVector P=FVector::ZeroVector,V=FVector::ZeroVector;
        double Fuel=Rig.TankKg;
        Rig.Advance(P,V,FVector(100.,0.,0.),FVector::ZeroVector,0.,0.,.01,Fuel);
        TestTrue(TEXT("Initial free-space acceleration cannot exceed rated thrust divided by service mass"),
            FMath::IsNearlyEqual(V.X,Rig.ThrustN/(Rig.MassKg-.5*(Rig.TankKg-Fuel))*.01,1.e-7));
        const FVector Prior=V;
        Rig.Advance(P,V,FVector(100.,0.,0.),FVector::ZeroVector,7.60,.131,.01,Fuel);
        TestTrue(TEXT("Weight and air resistance reduce acceleration for the same command"),
            V.X-Prior.X<Prior.X);
        double Last=.02;
        FVector End=FVector::ZeroVector,Speed=FVector::ZeroVector;
        Rig.Advance(End,Speed,FVector(100.,0.,0.),FVector::ZeroVector,0.,0.,.04,Last);
        const double Expected=9.80665*Rig.SpecificImpulseS*FMath::Loge((Rig.MassAt(0.)+.02)/Rig.MassAt(0.));
        TestTrue(TEXT("A final small burn agrees with the rocket equation and empties the tank"),Last==0. && FMath::IsNearlyEqual(Speed.X,Expected,1.e-8));
        const FVector EmptyV=Speed;
        Rig.Advance(End,Speed,FVector(100.,0.,0.),FVector::ZeroVector,3.37,0.,.10,Last);
        TestTrue(TEXT("An empty service craft keeps horizontal momentum and falls on Cinder"),FMath::IsNearlyEqual(Speed.X,EmptyV.X,1.e-8) && FMath::IsNearlyEqual(Speed.Z,-.337,1.e-8));
    }
    return true;
}
#endif
