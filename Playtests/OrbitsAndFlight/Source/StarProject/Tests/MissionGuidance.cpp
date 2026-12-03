#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../QuarryBasaltOutcrop.h"
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../SurveySettlement.h"
#include "../SurveyShip.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMissionGuidance, "StarProject.Guidance.FirstSurvey",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Every stage of the first survey must name one instruction and mark the place it happens.
bool FMissionGuidance::RunTest(const FString& Parameters)
{
    UWorld* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    auto* Controller=World?World->GetFirstPlayerController():nullptr;
    auto* P=Controller?Cast<ASurveyPawn>(Controller->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Playable surveyor"),P) || !TestTrue(TEXT("Survey sites"),P->Port && P->Exchange && P->Quarry && P->Ship)) return false;
    const FTransform Original=P->GetActorTransform(),Parked=P->Ship->GetActorTransform();
    TGuardValue<FQuarryCommission> Commission(P->QuarryCommission,FQuarryCommission{});
    TGuardValue<FSurveyCrewLog> Crew(P->Crew,FSurveyCrewLog{});
    TGuardValue<FSurveyPilotLog> Log(P->PilotLog,FSurveyPilotLog{});
    TGuardValue<FSurveySystemFlight> Course(P->SystemFlight,FSurveySystemFlight{});
    TGuardValue<bool> Flying(P->bFlying,false),Riding(P->bRiding,false),Locate(P->bLocateShip,false);
    P->PilotLog.Assignment=0;
    auto Expect=[&](const TCHAR* Stage,const TCHAR* Key,FVector Place,double WithinM)
    {
        const FGuideStep Step=P->CurrentGuide();
        TestEqual(FString(Stage)+TEXT(" instruction"),Step.Objective,ASurveyPawn::LogText(Key).ToString());
        TestTrue(FString(Stage)+TEXT(" marker"),Step.Target.IsSet() && !Step.Place.IsEmpty() &&
            FVector::Dist(Step.Target.GetValue(),Place)<WithinM*100.);
    };
    Expect(TEXT("Arrival"),TEXT("Guide.ToCity"),P->Port->PlatformTarget(false),1.);
    P->SetActorLocation(P->Port->StationExit(true));
    Expect(TEXT("City"),TEXT("Guide.Assignment"),P->Exchange->ServicePoint(),1.);
    int32 Progress=P->CurrentGuide().Progress;
    P->QuarryCommission.bAccepted=true;
    TestEqual(TEXT("Accepting work counts as one step"),P->CurrentGuide().Progress,Progress+1);
    Expect(TEXT("Return to the port"),TEXT("Guide.ToPort"),P->Port->PlatformTarget(true),1.);
    P->SetActorLocation(P->Port->StationExit(false));
    Expect(TEXT("Parked ship"),TEXT("Guide.Board"),P->ShipPosition(),14.);
    P->SetActorLocation(P->ShipPosition());
    P->Crew.Place=ECrewPlace::Cabin;
    const FVector Hatch=P->CurrentGuide().Target.Get(FVector::ZeroVector);
    P->Crew.Hatch=1.;
    TestFalse(TEXT("An open hatch is closed before taking the seat"),P->CurrentGuide().Target.Get(Hatch).Equals(Hatch,20.));
    P->Crew=FSurveyCrewLog{};
    const FVector Yard=P->Quarry->ServicePoint();
    P->Ship->SetActorLocation(Yard+P->Quarry->GetActorTransform().TransformVectorNoScale(FVector(-1000.,-1800.,120.)));
    P->SetActorLocation(Yard);
    TActorIterator<AQuarryBasaltOutcrop> Rock(World);
    if(TestTrue(TEXT("Basalt outcrop"),bool(Rock))) Expect(TEXT("Quarry"),TEXT("Guide.Outcrop"),Rock->GetActorLocation(),1.);
    P->QuarryCommission.bObserved=true;
    Expect(TEXT("Core"),TEXT("Guide.Sample"),Yard,1.);
    P->QuarryCommission.bHasCore=true;
    Expect(TEXT("Core aboard"),TEXT("Guide.Board"),P->ShipPosition(),14.);
    P->SetActorLocation(P->Port->StationExit(true));
    Expect(TEXT("Delivery"),TEXT("Guide.Core"),P->Exchange->ServicePoint(),1.);
    // With the next survey on another world, a pedestrian in the city is sent to the train, then the ship.
    P->Ship->SetActorTransform(Parked);
    P->PilotLog.Assignment=1;
    Expect(TEXT("Next world"),TEXT("Guide.ToPort"),P->Port->PlatformTarget(true),1.);
    P->PilotLog.Assignment=INDEX_NONE;
    TestTrue(TEXT("Free exploration issues no orders"),P->CurrentGuide().Objective.IsEmpty());
    P->SetActorTransform(Original);
    return true;
}
#endif
