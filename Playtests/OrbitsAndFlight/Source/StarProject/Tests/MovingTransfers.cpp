#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyCruise.h"
#include "../SurveyTerrain.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMovingCourseTest,"StarProject.System.TwelveMovingTransfers",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FMovingCourseTest::RunTest(const FString&)
{
    using namespace SurveyEphemeris;
    const double Epoch=32768.,Dt=.05;
    for(int32 I=0;I<4;++I)
        for(int32 J=0;J<4;++J)
        {
            if(I==J) continue;
            const auto Origin=ESurveyBody(I),Destination=ESurveyBody(J);
            auto Point=[](ESurveyBody Id,double Height)
            {
                const FVector Up=SurveySystem::DefaultLandingDirection(Id);
                return FState{Up*(SurveyTerrain::GroundRadius(Up,Id)*.01+Height),FVector::ZeroVector};
            };
            const FState Pad=Point(Destination,SurveySystem::ArrivalClearanceM);
            FState Ship=FromBody(Origin,Point(Origin,1600.),Epoch);
            const double Range=FVector::Distance(Ship.PositionM,FromBody(Destination,Pad,Epoch).PositionM);
            double Flight=0.,Lowest=DBL_MAX;
            bool Arrived=false;
            for(;Flight<250. && !Arrived;Flight+=Dt)
            {
                const double T=Epoch+Flight;
                const FState Target=FromBody(Destination,Pad,T);
                const double Lead=SurveyCruise::LeadSeconds(Range,FVector::Distance(Ship.PositionM,Target.PositionM));
                const FState Future=FromBody(Destination,Pad,T+Lead);
                Arrived=SurveyCruise::Step(Ship,Range,Target,Future.PositionM,Destination,T,Dt);
                const ESurveyBody Near=ReferenceAt(Ship.PositionM,T+Dt);
                if(SurveySystem::IsPlanet(Near))
                {
                    const auto Local=InBody(Near,Ship,T+Dt);
                    Lowest=FMath::Min(Lowest,Local.PositionM.Size()-SurveyTerrain::GroundRadius(Local.PositionM.GetSafeNormal(),Near)*.01);
                }
            }
            const FString Leg=FString::Printf(TEXT("World %d to %d"),I,J);
            AddInfo(FString::Printf(TEXT("%s: %.2f s, minimum surface clearance %.2f m"),*Leg,Flight,Lowest));
            TestTrue(Leg+TEXT(" intercepts the moving pad inside two to four minutes"),Arrived && Flight>=120. && Flight<=240.);
            TestTrue(Leg+TEXT(" clears the terrain throughout"),Lowest>0.);
            const auto End=InBody(Destination,Ship,Epoch+Flight);
            TestTrue(Leg+TEXT(" finishes at the designated altitude"),End.PositionM.Equals(Pad.PositionM,5.));
            TestTrue(Leg+TEXT(" matches the moving destination velocity"),End.VelocityMS.Size()<5.);
        }
    return true;
}
#endif
