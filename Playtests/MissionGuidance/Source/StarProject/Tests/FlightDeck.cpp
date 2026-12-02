#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyDeck.h"
#include "../SurveyShip.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFlightDeckTest,"StarProject.Flight.PilotStation",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFlightDeckTest::RunTest(const FString& Parameters)
{
    UWorld* W=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Flight world is running"),W))return false;
    TActorIterator<ASurveyShip> It(W);
    if(!It || !TestNotNull(TEXT("Flight station installed"),It->Deck.Get()))return false;
    USurveyDeck* Deck=It->Deck;
    TestTrue(TEXT("Three instrument screens received a live rendered atlas"),Deck->PaintCount>0);
    auto Aim=[Deck](double U,double V)
    {
        const double T=FMath::Tan(FMath::DegreesToRadians(46.));
        const FVector Ray(1.,(U/836.-1.)*T,(1.-V/470.5)*T*941./1672.);
        Deck->Use(FRotator(-19.,0.,0.).RotateVector(Ray).GetSafeNormal());
    };
    auto Key=[&](int Digit)
    {
        const int I=Digit==0?10:Digit-1;Aim(805.+35.*(I%3),303.+28.*(I/3));
    };
    const int Prev=Deck->SelectedCourse();
    Aim(805,387);Key(2);Key(7);Key(5);Aim(875,387);
    TestEqual(TEXT("Entering 275 at the 3D keypad moves the course bug"),Deck->SelectedCourse(),275);
    const double PreviousRange=Deck->MapRangeKm();
    Aim(1239,391);TestTrue(TEXT("Outboard terrain bezel changes the terrain scale"),Deck->MapRangeKm()!=PreviousRange);
    Aim(1002,391);TestEqual(TEXT("Inboard bezel reverses the scale change"),Deck->MapRangeKm(),PreviousRange);
    Key(Prev/100);Key((Prev/10)%10);Key(Prev%10);Aim(875,387);
    auto* Cabin=Cast<UStaticMeshComponent>(It->GetDefaultSubobjectByName(TEXT("Cockpit")));
    if(!TestNotNull(TEXT("Cockpit structure is present"),Cabin))return false;
    for(const TCHAR* Name:{TEXT("CrewStick"),TEXT("CrewThrottle"),TEXT("CrewLiftLever"),TEXT("CrewPedalL"),TEXT("CrewPedalR")})
    {
        auto* Part=Cast<UStaticMeshComponent>(It->GetDefaultSubobjectByName(Name));
        TestTrue(Name,Part && Part->GetStaticMesh() && Part->GetAttachParent()==Cabin);
    }
    return true;
}
#endif

