#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../StationPowerWatch.h"
#include "../SurveyEphemeris.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationPowerTest,"StarProject.Station.EclipsePowerWatch",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FStationPowerTest::RunTest(const FString&)
{
    FStationPowerWatch Supplied,Unattended,Disconnected;
    TestTrue(TEXT("First window comes from the published station eclipse"),
        Supplied.SelectWindow(0.,0.) && Supplied.bCatalogue && FMath::Abs(Supplied.Ingress-2331.570)<.01);
    Supplied.Start();Supplied.Phase=EWatchPhase::OnWatch;
    Unattended=Disconnected=Supplied;
    Supplied.bOven=Disconnected.bOven=false;Supplied.bTie=true;
    const double InitialWh=Supplied.PrimaryWh+Supplied.ReserveWh;
    const double Start=Supplied.Ingress-80.;
    double DarkAt=0.,SafeAt=0.;
    for(double T=Start+.5;T<Supplied.Egress+80.;T+=.5)
    {
        const FVector Observer=SurveyEphemeris::Planet(ESurveyBody::Meridian,T).PositionM+SurveyEphemeris::StationRelative(T).PositionM;
        const double Sun=SurveyEphemeris::SunFraction(Observer,T),Light=SurveyEphemeris::Flux(Observer);
        Supplied.Step(.5,Sun,T,true,Light);
        Unattended.Step(.5,Sun,T,false,Light);
        Disconnected.Step(.5,Sun,T,true,Light);
        if(Supplied.bUmbra && !DarkAt)DarkAt=T;
        if(Supplied.Phase==EWatchPhase::Safe && !SafeAt)SafeAt=T;
    }
    const double Inventory=Supplied.PrimaryWh+Supplied.ReserveWh+Supplied.TenderWh+Supplied.ConsumedWh+
        Supplied.ChargeLossWh+Supplied.WasteWh;
    TestTrue(TEXT("The regulator accounts for every watt-hour of solar and stored energy"),
        FMath::Abs(InitialWh+Supplied.SolarWh-Inventory)<1.e-6);
    TestTrue(TEXT("A tended return ferry leaves after real sunlight comes back"),
        Supplied.Valid() && Supplied.bComplete && Supplied.TenderWh>=52.-.001 && SafeAt>Supplied.Peak &&
        DarkAt>Supplied.Ingress && DarkAt<Supplied.Ingress+60.);
    TestTrue(TEXT("An untreated load and an isolated reserve each lose their own watch"),
        Unattended.Phase==EWatchPhase::Missed && Disconnected.Phase==EWatchPhase::Missed);
    FStationPowerWatch Shifted;
    TestTrue(TEXT("An older orbital phase gets a window recomputed on its physical trajectory"),
        Shifted.SelectWindow(0.,.23) && !Shifted.bCatalogue && FMath::Abs(Shifted.Ingress-Supplied.Ingress)>100.);
    Supplied.SelectWindow(Supplied.Egress+50.,0.);
    TestTrue(TEXT("Scheduling another watch retains the return ferry and selects the next shadow"),
        Supplied.bComplete && Supplied.Ingress>9000. && Supplied.Valid());
    AddInfo(FString::Printf(TEXT("First deep umbra at %.2f s, safe handover at %.2f s, regulator residual %.9f Wh"),DarkAt,SafeAt,InitialWh+Unattended.SolarWh-(Unattended.PrimaryWh+Unattended.ReserveWh+Unattended.TenderWh+Unattended.ConsumedWh+Unattended.WasteWh+Unattended.ChargeLossWh)));
    return true;
}
#endif
