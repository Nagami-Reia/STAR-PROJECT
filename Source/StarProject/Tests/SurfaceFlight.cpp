#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "SurveyFlightFixture.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurfaceFlightTest, "StarProject.Flight.SurfaceRoundTrip",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSurfaceFlightTest::RunTest(const FString& Parameters)
{
    UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
    ASurveyPawn* Pilot = Controller ? Cast<ASurveyPawn>(Controller->GetPawn()) : nullptr;
    if (!TestNotNull(TEXT("Default map spawns the survey pilot"), Pilot)) return false;
    const FVector Start = Pilot->GetActorLocation();
    const auto WalkStart = MakeShared<FVector>();
    auto Input = [Controller](FKey Key, bool Down)
    {
        Controller->InputKey(FInputKeyEventArgs::CreateSimulated(
            Key, Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f));
    };
    auto After = [](float Seconds, TFunction<void()> Action)
    {
        FAutomationTestFramework::Get().EnqueueLatentCommand(
            MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action), Seconds));
    };
    FSurveyFlightFixture::AtSeat(Pilot);
    Input(EKeys::F,true);
    After(.15f,[=,this] {
        Input(EKeys::F,false);
        TestTrue(TEXT("Board at spawn"),Pilot->IsFlying());
        Input(EKeys::SpaceBar,true);
    });
    After(.65f,[=,this] {
        Input(EKeys::SpaceBar,false);
        TestTrue(TEXT("Ascend above the landing clearance"),Pilot->Altitude()>500.);
        Input(EKeys::W,true);
    });
    After(1.f,[=] {
        Input(EKeys::W,false);
        Input(EKeys::LeftControl,true);
    });
    After(1.5f,[=,this] {
        Input(EKeys::LeftControl,false);
        TestTrue(TEXT("Land on the local surface"),FMath::IsNearlyEqual(Pilot->SurfaceClearance(),220.,1.));
        Input(EKeys::F,true);
    });
    After(.2f,[=,this] {
        Input(EKeys::F,false);
        TestFalse(TEXT("Disembark on foot"),Pilot->IsFlying());
        TestTrue(TEXT("Land away from the launch site"),FVector::Dist(Start,Pilot->GetActorLocation())>1500.);
        TestTrue(TEXT("Stand behind flight station"),Pilot->InCabin());
    });
    FSurveyFlightFixture::WalkOffShip(Pilot,this);
    After(.2f,[=,this] {
        TestTrue(TEXT("Stand at eye height"),FMath::IsNearlyEqual(Pilot->SurfaceClearance(),175.,1.));
        *WalkStart = Pilot->GetActorLocation();
        Input(EKeys::D,true);
    });
    After(.8f,[=,this] {
        Input(EKeys::D,false);
        TestTrue(TEXT("Walk across the landing site"),FVector::Dist(*WalkStart,Pilot->GetActorLocation())>100.);
        TestTrue(TEXT("Follow the terrain underfoot"),FMath::IsNearlyEqual(Pilot->SurfaceClearance(),175.,1.));
    });
    return true;
}
#endif
