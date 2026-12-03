#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../PortFlightLog.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPortDutyCheck,"StarProject.Campaign.PortFlights",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FPortDutyCheck::RunTest(const FString&)
{
    FPortFlightLog Flight;
    TestTrue(TEXT("An untouched journal has an idle flight record"),Flight.Valid() && !Flight.DispatchOpen());
    Flight.Start(EPortContract::Express,ESurveyBody::Meridian,false);
    auto Hold=[&](double Seconds,bool Near)
    {
        for(int I=0;I<FMath::RoundToInt(Seconds*60.);++I) Flight.AdvanceLink(1./60.,true,Near);
    };
    Hold(6.,false);
    TestEqual(TEXT("An out-of-range ship cannot change a line signal"),Flight.Link,0.);
    Hold(4.1,true);
    TestEqual(TEXT("Departure unlocks the viaduct checkpoint"),Flight.Leg,1);
    Hold(4.,true);
    TestEqual(TEXT("A reserved relay cannot pass a public registration"),Flight.Link,0.);
    TestTrue(TEXT("A ready pulse can be dispatched"),Flight.ReleasePulse(false));
    TestFalse(TEXT("An out-of-range pulse leaves the charter claim intact"),Flight.bReleasedClaim);
    TestFalse(TEXT("The storage cell needs to recharge"),Flight.ReleasePulse(true));
    Hold(6.,true);TestTrue(TEXT("Second pulse reaches the relay"),Flight.ReleasePulse(true));
    Hold(4.2,true);TestEqual(TEXT("The driver reaches the final block"),Flight.Leg,2);
    const int SavedLeg=Flight.Leg;Hold(Flight.Deadline()+1.,false);
    TestTrue(TEXT("Missing the final signal stops the train"),Flight.Phase==EPortFlightPhase::Missed && Flight.Completed==0);
    Flight.Start(EPortContract::Express,ESurveyBody::Meridian,true);
    TestTrue(TEXT("Retry starts from the prior relay"),Flight.Leg==SavedLeg && Flight.InFlight() && Flight.Integrity>0.);
    Flight.ReleasePulse(true);Hold(6.,true);
    TestTrue(TEXT("Successful dispatch opens the public line"),Flight.Phase==EPortFlightPhase::Safe && Flight.Completed==1);
    Flight.Start(EPortContract::Redbank,ESurveyBody::Ferrum,false);
    Hold(14.5,true);
    TestTrue(TEXT("The Ferrum crew can return without sending any pulses"),
        Flight.Phase==EPortFlightPhase::Safe && Flight.Completed==3 && Flight.Pulses==0 && Flight.Valid());
    Flight.Start(EPortContract::Circuit,ESurveyBody::Rime,false);
    Hold(230.,false);
    TestTrue(TEXT("Practice holds a missed gate for a returning pilot"),Flight.InFlight() && Flight.Leg==0 && Flight.Integrity==1.);
    return true;
}
#endif
