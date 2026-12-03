#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyEphemeris.h"
#include "../SurveyOrbitalFrame.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyMotionTest, "StarProject.System.MovingEphemeris",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSurveyMotionTest::RunTest(const FString&)
{
    using namespace SurveyEphemeris;
    const ESurveyBody Home = ESurveyBody::Meridian;
    for (int32 I=0; I<4; ++I)
    {
        const ESurveyBody Id = ESurveyBody(I);
        const FState Start = Planet(Id,0.), Later = Planet(Id,3600.);
        TestTrue(TEXT("Planet travels along its orbit in one hour"), FVector::Distance(Start.PositionM,Later.PositionM)>8.e7);
        const FState Parked{FVector(Body(Id).RadiusM+2.2,50.,-17.),FVector::ZeroVector};
        const FState AtStart = FromBody(Id,Parked,0.), AtEnd = FromBody(Id,Parked,3600.);
        TestTrue(TEXT("Parked hull travels with the planet"), FVector::Distance(AtStart.PositionM,AtEnd.PositionM)>8.e7);
        const FState Restored = InBody(Id,AtEnd,3600.);
        TestTrue(TEXT("Recovered body-fixed feet agree to 0.1 mm"), Restored.PositionM.Equals(Parked.PositionM,1.e-4));
        TestTrue(TEXT("No recovered speed on the pad"), Restored.VelocityMS.IsNearlyZero(1.e-7));
        const double T=9823.5;
        const FVector Numerical=(Planet(Id,T+.25).PositionM-Planet(Id,T-.25).PositionM)*2.;
        TestTrue(TEXT("Velocity is the derivative of interpolated position"),Numerical.Equals(Planet(Id,T).VelocityMS,.001));
        TestTrue(TEXT("Continuation starts on the final ephemeris state"),
            (Planet(Id,Duration()+.1).PositionM-Planet(Id,Duration()).PositionM).Equals(Planet(Id,Duration()).VelocityMS*.1,.1));
    }
    const auto FluxAt=[&](ESurveyBody Id){return Flux(Planet(Id,0.).PositionM);};
    TestTrue(TEXT("Ferrum receives more stellar energy than Cinder"),FluxAt(ESurveyBody::Ferrum)>FluxAt(ESurveyBody::Cinder));
    TestTrue(TEXT("Meridian receives more stellar energy than Rime"),FluxAt(Home)>FluxAt(ESurveyBody::Rime));
    auto StationSun=[&](double T){return SunFraction(Planet(Home,T).PositionM+StationRelative(T).PositionM,T);};
    TestTrue(TEXT("Station is in full sunlight before the transits"),StationSun(200.)>.99999);
    TestTrue(TEXT("Ferrum still covers part of the star before Meridian ingress"),FMath::IsNearlyEqual(StationSun(2280.),.99369113,.0001));
    TestTrue(TEXT("Station is in umbra at the GMAT eclipse maximum"),StationSun(3454.77)<.0001);
    TestTrue(TEXT("Station sees the star after predicted egress"),StationSun(4610.)>.999);
    TestTrue(TEXT("Ferrum crosses the stellar disc as seen from Meridian"),
        FMath::IsNearlyEqual(SunFraction(Planet(Home,1324.051).PositionM,1324.051),.9759481,.0001));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlanetshineTest,"StarProject.System.PlanetshineAndPhotometry",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FPlanetshineTest::RunTest(const FString&)
{
    using namespace SurveyEphemeris;
    TestTrue(TEXT("Meridian mean-distance daylight follows the CIE photopic integral"),
        FMath::IsNearlyEqual(Flux(FVector(Body(ESurveyBody::Meridian).SemiMajorM,0.,0.))*PhotopicLumensPerWatt,7424.42,1.));
    TestTrue(TEXT("A full distant Lambert sphere reflects two thirds of its Bond albedo"),
        FMath::IsNearlyEqual(DiffuseReflection(.3,100.,1.),.2/10000.,1.e-12));
    TestTrue(TEXT("At quadrature the distant Lambert phase is 1/pi"),
        FMath::IsNearlyEqual(DiffuseReflection(.3,100.,0.)/DiffuseReflection(.3,100.,1.),1./UE_DOUBLE_PI,1.e-9));
    const double Full=DiffuseReflection(.19,1.+350./1500.,1.);
    TestTrue(TEXT("At station altitude only the visible illuminated cap lights the external hull"),
        Full>.095 && Full<.19 && DiffuseReflection(.19,1.23,-1.)==0.);
    TestTrue(TEXT("A receiver just above a sunlit surface sees the Lambert plane limit"),
        FMath::IsNearlyEqual(DiffuseReflection(.19,1.00001,1.),.19,.0001));
    AddInfo(FString::Printf(TEXT("At full phase the 350 km station receives %.2f lux of Meridian light"),7424.42*Full));
    return true;
}
#endif
