#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyAtmosphereModel.h"
#include "../SurveyTerrain.h"
#include "../SurveyWorld.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFourWorldLandings,"StarProject.Flight.FourWorldLandings",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FFourWorldLandings::RunTest(const FString&)
{
    using namespace SurveySystem;
    static const double RadiiKm[]={1500.,4900.,2200.,3400.};
    static const double GravityMS2[]={2.12,7.60,1.60,3.37};
    const double Lat=FMath::DegreesToRadians(-34.25),Lon=FMath::DegreesToRadians(71.5);
    const FVector Manual(FMath::Cos(Lat)*FMath::Cos(Lon),FMath::Cos(Lat)*FMath::Sin(Lon),FMath::Sin(Lat));
    for(int32 I=0; I<LandableBodies; ++I)
    {
        const auto Body=static_cast<ESurveyBody>(I);
        const auto& Planet=SurveyAtmosphere::GetPlanet(I);
        const FVector Centre=StageCentreM(Body);
        const FVector Night=(Centre-ASurveyStar::InitialPosition()*.01).GetSafeNormal();
        TestEqual(FString(Planet.Name)+TEXT(" radius km"),RadiusM(Body)*.001,RadiiKm[I]);
        TestTrue(FString(Planet.Name)+TEXT(" surface gravity"),
            FMath::Abs(SurveyAtmosphere::GravityAtAltitude(Planet,0.)-GravityMS2[I])<.012);
        FVector Start=DefaultLandingDirection(Body);
        for(const FVector& Site : {FVector::ZAxisVector,-FVector::ZAxisVector,FVector(1.,1.,-.4).GetSafeNormal(),Night,Manual})
        {
            FSurveySystemFlight F;
            F.Drive=ESurveyDrive::Cruise;
            F.Course=Body;
            F.bCoursePlotted=true;
            F.PositionM=Centre+Start*(SurveyTerrain::GroundRadius(Start,Body)*.01+1250.);
            const FVector Target=Centre+Site*(SurveyTerrain::GroundRadius(Site,Body)*.01+ArrivalClearanceM);
            bool Arrived=false;
            double MinClear=TNumericLimits<double>::Max();
            int32 Tick=0;
            for(;Tick<18000 && !Arrived;++Tick)
            {
                Arrived=AdvanceCruise(F,Target,.05);
                if(Tick%10==0 || Arrived)
                {
                    const FVector Local=F.PositionM-Centre;
                    MinClear=FMath::Min(MinClear,Local.Size()-SurveyTerrain::GroundRadius(Local,Body)*.01);
                }
            }
            const FString SiteName=FString(Planet.Name)+TEXT(" ")+Site.ToCompactString();
            TestTrue(SiteName+TEXT(" reached a manual landing approach"),Arrived && F.PositionM.Equals(Target,.02));
            TestTrue(SiteName+TEXT(" kept clearance along the route"),MinClear>=500.);
            AddInfo(FString::Printf(TEXT("%s: %.1f s, minimum clearance %.1f m"),*SiteName,Tick*.05,MinClear));
            Start=Site;
        }
    }
    return true;
}
#endif
