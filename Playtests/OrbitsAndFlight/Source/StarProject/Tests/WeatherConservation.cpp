#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyWeather.h"
#include "../RedbankDust.h"
#include "../SurveyJournal.h"

using namespace SurveyWeather;
namespace
{
bool CloseMass(double A,double B) { return FMath::Abs(A-B)<=2.e-12*FMath::Max(1.,FMath::Abs(A)); }
bool SameInventory(const FInventory& A,const FInventory& B)
{
    return CloseMass(A.Nitrogen,B.Nitrogen) && CloseMass(A.CarbonDioxide,B.CarbonDioxide) &&
        CloseMass(A.Inert,B.Inert) && CloseMass(A.Dust,B.Dust);
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGlobalWeatherTest,"StarProject.Weather.GlobalConservation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FGlobalWeatherTest::RunTest(const FString&)
{
    const FVector InitialSun=FVector(1.,.19,.08).GetSafeNormal();
    for (int B=0;B<GlobeCount;++B)
    {
        FGlobe Coarse,Fine;
        Coarse.Initialize(B); Fine.Initialize(B);
        const auto Original=Coarse.Inventory();
        TestTrue(TEXT("Equal-area columns reproduce the specified global gas inventory"),
            CloseMass(Original.Nitrogen+Original.CarbonDioxide+Original.Inert,SurveyAtmosphere::GetPlanet(B).AtmosphereMassKg));
        const auto Before=Coarse.Read(InitialSun);
        for(int T=0;T<7200;T+=30)
        {
            Coarse.Step(30.,SunAt(B,T+15.,InitialSun));
            Fine.Step(15.,SunAt(B,T+7.5,InitialSun));
            Fine.Step(15.,SunAt(B,T+22.5,InitialSun));
        }
        TestTrue(TEXT("Dry species, condensed inventory and mineral grains conserved over two hours"),
            SameInventory(Original,Coarse.Inventory()) && SameInventory(Original,Fine.Inventory()));
        double TempError=0., WindError=0.;
        for(int I=0;I<FGlobe::Count;++I)
        {
            TempError=FMath::Max(TempError,FMath::Abs(Coarse.Column(I).GroundK-Fine.Column(I).GroundK));
            WindError=FMath::Max(WindError,(Coarse.Column(I).Wind-Fine.Column(I).Wind).Size());
        }
        const auto Sunlit=Fine.Read(InitialSun),Dark=Fine.Read(-InitialSun);
        const int32 Cell=FGlobe::Count/2;
        const FVector Site=Fine.Normal(Cell);
        const auto Surface=Fine.Read(Site),CabinAtDatum=Fine.ReadAtAltitude(Site,0.);
        const auto Aloft=Fine.ReadAtAltitude(Site,10000.),Vacuum=Fine.ReadAtAltitude(Site,2.e7);
        TestTrue(TEXT("Cabin and surface instruments share the evolving air at the same height"),
            CloseMass(CabinAtDatum.PressurePa,Surface.PressurePa) && CloseMass(CabinAtDatum.AirK,Surface.AirK) &&
            CloseMass(CabinAtDatum.DensityKgM3,Surface.DensityKgM3) && (CabinAtDatum.Wind-Surface.Wind).Size()<1.e-9);
        const auto& Gas=Fine.Column(Cell);
        const double GasConstant=8.314462618*(Gas.Nitrogen/.0280134+Gas.CarbonDioxide/.0440095+Gas.Inert/.039948)/Gas.Gas();
        TestTrue(TEXT("Exterior density follows the remaining gas mixture and instrument altitude"),
            Aloft.PressurePa<Surface.PressurePa && Aloft.DensityKgM3<Surface.DensityKgM3 &&
            FMath::Abs(Aloft.DensityKgM3*GasConstant*Aloft.AirK-Aloft.PressurePa)<Aloft.PressurePa*1.e-8);
        TestTrue(TEXT("Outside the gas column the instrument retains local gravity"),
            Vacuum.PressurePa==0. && Vacuum.AirK==0. && Vacuum.DensityKgM3==0. && Vacuum.Wind.IsZero() &&
            Vacuum.GravityMS2>0. && Vacuum.GravityMS2<Aloft.GravityMS2);
        AddInfo(FString::Printf(TEXT("%s two-hour refinement: %.6f K and %.6f m/s; sun/shade %.3f / %.3f K"),
            SurveyAtmosphere::GetPlanet(B).Name,TempError,WindError,Sunlit.GroundK,Dark.GroundK));
        TestTrue(TEXT("Halving the step limits temperature and horizontal-wind errors"),TempError<.18 && WindError<.32);
        TestTrue(TEXT("Ground responds to sunlight; the massive air column lags the surface"),
            Sunlit.GroundK>Dark.GroundK && Sunlit.GroundK>Before.GroundK && Sunlit.AirK<Sunlit.GroundK);
        for(const auto& N : {FVector(1.,1.,.14).GetSafeNormal(),-FVector::XAxisVector,FVector::ZAxisVector,-FVector::ZAxisVector})
        {
            const FVector Left=(N+FVector(0.,1.e-8,0.)).GetSafeNormal(),Right=(N-FVector(0.,1.e-8,0.)).GetSafeNormal();
            const auto A=Fine.Read(Left),C=Fine.Read(Right);
            TestTrue(TEXT("Readings agree across planet-face seams, date line and both poles"),
                FMath::Abs(A.PressurePa-C.PressurePa)<.003 && FMath::Abs(A.GroundK-C.GroundK)<.0001 &&
                (A.Wind-C.Wind).Size()<.0001 && FMath::Abs(N.Dot(Fine.Read(N).Wind))<.0001);
        }
        TArray<double> Bytes; Fine.Pack(Bytes);
        TestTrue(TEXT("All integrated columns are finite and within the journal domain"),FGlobe::ValidData(Bytes));
        FGlobe Restored; Restored.Initialize(B); Restored.Unpack(Bytes);
        const FVector Sun=SunAt(B,7207.5,InitialSun);
        Restored.Step(15.,Sun); Fine.Step(15.,Sun);
        TArray<double> A,C; Restored.Pack(A); Fine.Pack(C);
        TestTrue(TEXT("The first integration after restore produces identical doubles"),A==C);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeatherPhaseTest,"StarProject.Weather.PhaseExchangeAndTransport",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FWeatherPhaseTest::RunTest(const FString&)
{
    for (bool CO2:{true,false})
    {
        FColumn C;
        C.Nitrogen=CO2?400.:11500.; C.CarbonDioxide=CO2?2800.:0.; C.Inert=45.;
        C.GroundK=CO2?165.:64.1; const double Initial=C.GroundK;
        C.AirHeat=C.HeatCapacity()*(C.GroundK+2.);
        const double G=CO2?5.:1.6,Mass=C.Gas();
        auto Energy=[&]()
        {
            return C.AirHeat+C.GroundK*(280000.+C.CondensedN*29.12/.0280134+C.CondensedCO2*37.13/.0440095)
                +C.CarbonDioxide*25900./.0440095+C.Nitrogen*5600./.0280134;
        };
        const double BeforeEnergy=Energy();
        FGlobe::ExchangePhase(C,G,280000.,120.);
        const double Condensed=CO2?C.CondensedCO2:C.CondensedN;
        TestTrue(TEXT("Supersaturated CO2 or nitrogen condenses and warms its ground"),Condensed>0. && C.GroundK>Initial);
        TestTrue(TEXT("Condensate carries the missing inventory"),CloseMass(Mass,C.Gas()+Condensed));
        TestTrue(TEXT("Condensation preserves sensible plus latent energy"),CloseMass(BeforeEnergy,Energy()));
        C.GroundK=CO2?225.:95.; const double Hot=C.GroundK;
        const double WarmEnergy=Energy();
        FGlobe::ExchangePhase(C,G,280000.,360.);
        TestTrue(TEXT("Warming reverses phase, cools the ground and retains the inventory"),
            (CO2?C.CondensedCO2:C.CondensedN)<Condensed && C.GroundK<Hot &&
            CloseMass(Mass,C.Gas()+C.CondensedCO2+C.CondensedN));
        TestTrue(TEXT("Evaporation preserves sensible plus latent energy"),CloseMass(WarmEnergy,Energy()));
    }
    FGlobe G; G.Initialize(1);
    TArray<double> Pulse; G.Pack(Pulse);
    constexpr int Row=6,At=1+Row*FGlobe::Sectors+FGlobe::Sectors-1;
    for(int I=0;I<FGlobe::Count;++I)
    {
        const FVector Wind=18.*FVector::CrossProduct(FVector::ZAxisVector,G.Normal(I)).GetSafeNormal();
        const int Base=I*FGlobe::ValuesPerColumn;
        Pulse[Base+9]=Wind.X; Pulse[Base+10]=Wind.Y; Pulse[Base+11]=Wind.Z;
    }
    Pulse[At*FGlobe::ValuesPerColumn+7]+=.05;
    Pulse[At*FGlobe::ValuesPerColumn+8]-=.05;
    G.Unpack(Pulse);
    const auto Before=G.Inventory();
    const double East=G.Column(At+1-FGlobe::Sectors).AirDust;
    G.Step(900.,FVector::XAxisVector);
    TestTrue(TEXT("Zonal wind transports a dust pulse through the shared longitude boundary"),
        G.Column(At+1-FGlobe::Sectors).AirDust>East+.00005 && SameInventory(Before,G.Inventory()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeatherRouteTest,"StarProject.Weather.RedbankRoad",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FWeatherRouteTest::RunTest(const FString&)
{
    FRedbankDust Field;
    Field.Reset();
    double MaxRoad=0., PairedGallery=0., MinimumAfter=1.e9;
    for (int T=0;T<216;++T)
    {
        Field.Step(1.,T,0.);
        const double Road=Field.Extinction(105.,14.,1.75);
        if (T>70 && T<106) MinimumAfter=FMath::Min(MinimumAfter,Road);
        if (Road>MaxRoad) {MaxRoad=Road; PairedGallery=Field.Extinction(105.,2.,1.75);}
    }
    AddInfo(FString::Printf(TEXT("Redbank road peak extinction %.5f/m, paired gallery %.5f/m, between loads %.5f/m"),
        MaxRoad,PairedGallery,MinimumAfter));
    TestTrue(TEXT("Exposed route loses sight distance; gallery and between-load road stay clearer"),
        MaxRoad>.065 && PairedGallery<.15*MaxRoad && MinimumAfter<.18*MaxRoad);
    TestTrue(TEXT("Mineral stock, suspended grains and recovered dust balance"),CloseMass(Field.MassKg(),320.));
    TArray<double> Saved; Field.Pack(Saved); FRedbankDust Other;
    TestTrue(TEXT("Local dust field restores exactly"),Other.Unpack(Saved));
    Field.Step(.17,216.,.4); Other.Step(.17,216.,.4);
    TestEqual(TEXT("Visibility evolves identically after loading"),Field.Extinction(109.,14.,1.75),Other.Extinction(109.,14.,1.75));
    return true;
}
#endif
