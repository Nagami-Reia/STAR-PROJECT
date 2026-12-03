#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyJournal.h"
#include "../SurveyEphemeris.h"
#include "../ThermalService.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFrostLensTest,"StarProject.Physics.ClosedSampleWindow",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFrostLensTest::RunTest(const FString&)
{
    FCoreInspectionPort S;
    TestTrue(TEXT("Saturation pressure reaches the triple point"),
        FMath::Abs(S.IcePressurePa(273.16)-611.657)<.025);
    const double Start=S.PaneK;
    double FromBay=0.,ToCore=0.;
    for(int I=0;I<3600;++I)
    {
        FromBay+=S.BayBridgeWK*(285.-S.PaneK)*.1;
        ToCore+=S.Step(125.5,285.,.1);
    }
    const double Stored=S.GlassCapacityJK*(S.PaneK-Start);
    TestTrue(TEXT("Latent heat balances the energy at both boundaries"),
        FMath::Abs(Stored-(FromBay-ToCore+S.IceKg*S.LatentJkg))<1.e-7);
    TestTrue(TEXT("The cold window draws only from its sealed water inventory"),
        S.IceKg>S.WaterKg*.995 && S.IceKg<=S.WaterKg && S.Valid());
    const double ColdK=S.PaneK,Deposit=S.IceKg;
    for(int I=0;I<6500;++I)S.Step(290.,285.,.1);
    TestTrue(TEXT("Warm service clears the inspection port"),S.IceKg+S.LiquidKg<.00000001 && S.PaneK>280.);
    AddInfo(FString::Printf(TEXT("Cold window %.3f K, frost %.5f mg; serviced %.3f K, frost %.5f mg"),
        ColdK,Deposit*1.e6,S.PaneK,S.IceKg*1.e6));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRadiatorBankTest,"StarProject.Physics.EightStationRadiators",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FRadiatorBankTest::RunTest(const FString&)
{
    using Bank=FStationHeatRejection;
    const double Heat=Bank::RadiantWm2(280.);
    TestTrue(TEXT("Constant matched input holds the equilibrium temperature"),
        FMath::Abs(Bank::StepPanel(280.,Heat,3600.)-280.)<1.e-10);
    Bank One,Chunks;
    One.Advance(0.,.18,3600.25,false);
    double T=0.;
    for(int I=0;I<14401;++I)
    {
        Chunks.Advance(T,SurveyOrbit::StepPhase(.18,T),.25,false);
        T+=.25;
    }
    if(!TestTrue(TEXT("Both coolant loops are present across the geometric eclipse"),One.PanelK.Num()==8 && One.Valid()))return false;
    TestTrue(TEXT("The heavier engineering load runs warmer than the archive wing"),One.PanelK[0]>One.PanelK[7]+7.);
    for(int I=0;I<Bank::Panels;++I)TestTrue(TEXT("Accelerated clock partition preserves each radiator temperature"),
        FMath::Abs(One.PanelK[I]-Chunks.PanelK[I])<1.e-7);
    const double T0=2331.57;
    Bank Ingress;Ingress.Advance(0.,.18,T0,false);
    Bank Mid=Ingress;Mid.Advance(T0,SurveyOrbit::StepPhase(.18,T0),1123.20,false);
    TestTrue(TEXT("The sunlit bank loses heat in physical eclipse"),Mid.PanelK[0]<Ingress.PanelK[0]-.3);
    auto* Save=NewObject<USurveyJournal>();Save->Station.Thermal=One;
    TArray<uint8> Bytes;
    const bool Written=UGameplayStatics::SaveGameToMemory(Save,Bytes);
    const auto* Back=Written?Cast<USurveyJournal>(UGameplayStatics::LoadGameFromMemory(Bytes)):nullptr;
    TestTrue(TEXT("An eclipse checkpoint preserves every panel and the fractional step"),Back &&
        Back->Station.Thermal.PanelK==One.PanelK && Back->Station.Thermal.RemainderS==One.RemainderS);
    AddInfo(FString::Printf(TEXT("75 m2-class station panels: port %.4f K at ingress, %.4f K at full shadow; one hour %.4f to %.4f K"),
        Ingress.PanelK[0],Mid.PanelK[0],One.PanelK[7],One.PanelK[0]));
    return true;
}
#endif
