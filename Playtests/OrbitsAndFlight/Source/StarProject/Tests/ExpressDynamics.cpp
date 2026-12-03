#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyPort.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FExpressDynamics,"StarProject.Physics.ExpressPassengerLoads",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FExpressDynamics::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport->GetWorld();
    TActorIterator<ASurveyPort> It(World);
    if(!TestTrue(TEXT("Passenger train is available"),bool(It))) return false;
    auto* Port=*It;
    const bool Direction=Port->CityBound();
    const double Saved=Port->TripProgress(),Length=Port->CityStation-Port->AirportStation;
    const double Step=1./Port->TripSeconds;
    auto S=[&](double P){return Length*Port->LineFraction(FMath::Clamp(P,0.,1.));};
    double Fastest=0.,MaxAcceleration=0.,MaxJerk=0.,PreviousAccel=0.,MaxRoll=0.;
    for(int32 Second=1;Second<Port->TripSeconds;++Second)
    {
        const double P=Second*Step;
        const double Accel=S(P+Step)-2.*S(P)+S(P-Step);
        Fastest=FMath::Max(Fastest,(S(P+Step)-S(P-Step))*.5);
        MaxAcceleration=FMath::Max(MaxAcceleration,FMath::Abs(Accel));
        MaxJerk=FMath::Max(MaxJerk,FMath::Abs(Accel-PreviousAccel));
        PreviousAccel=Accel;
        if(Second%12==0)
        {
            Port->RestoreService(true,P);
            MaxRoll=FMath::Max(MaxRoll,FMath::Abs(Port->GetActorTransform().InverseTransformRotation(Port->CarFrame().GetRotation()).Rotator().Roll));
        }
    }
    TestTrue(TEXT("Service reaches timetable speed without high passenger acceleration"),Fastest>70. && Fastest<82. && MaxAcceleration<.75);
    TestTrue(TEXT("Acceleration changes continuously"),MaxJerk<.025 && S(Step)<.01);
    TestTrue(TEXT("Carriage tilts into the river bend"),MaxRoll>2. && MaxRoll<14.);
    for(double P:{.02,.1,.4,.8,.99})
    {
        const double Old=(P<.05?P*P/.1:P>.95?.95-FMath::Square(1.-P)/.1:P-.025)/.95;
        TestTrue(TEXT("An old train journal preserves the track position to 1 cm"),
            FMath::Abs(Port->LineFraction(Port->RestoreLegacyTime(P))-Old)*Length<.01);
    }
    Port->RestoreService(Direction,Saved);
    AddInfo(FString::Printf(TEXT("Peak %.2f m/s, %.3f m/s2, %.4f m/s3 and %.2f degrees roll"),Fastest,MaxAcceleration,MaxJerk,MaxRoll));
    return true;
}
#endif
