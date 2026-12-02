#pragma once
#include "../SurveyMode.h"
#include "../SurveyVessel.h"
#include "Misc/AutomationTest.h"
#include "InputKeyEventArgs.h"

// Place unrelated flight scenarios at the control station before sending real seat input.
struct FSurveyFlightFixture
{
    static void AtSeat(ASurveyPawn* Pilot) { Pilot->EnterCabin(SurveyVessel::AisleEye); }

    static void WalkOffShip(ASurveyPawn* Pilot,FAutomationTestBase* Test)
    {
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
            [Pilot,Test,Stage=0,Elapsed=0.]() mutable {
                auto* PC=CastChecked<APlayerController>(Pilot->GetController());
                const FVector Eye=Pilot->Ship->GetActorTransform().InverseTransformPosition(Pilot->GetActorLocation());
                Elapsed+=Pilot->GetWorld()->GetDeltaSeconds();
                auto Key=[PC](FKey K,bool Down){
                    if(PC->IsInputKeyDown(K)!=Down)
                        PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
                };
                if(Elapsed>12.)
                {
                    Key(EKeys::S,false);Key(EKeys::D,false);Key(EKeys::F,false);
                    Test->AddError(TEXT("Timed out walking from pilot station down boarding stairs: ")+Eye.ToString());
                    return true;
                }
                if(Stage==0 && Eye.X<227.) ++Stage;
                Key(EKeys::S,Stage==0);
                if(Stage==1 && Eye.Y>56.) ++Stage;
                if(Stage==2 && Pilot->HatchOpen[1]) ++Stage;
                Key(EKeys::F,Stage==2);
                if(Stage==3 && Pilot->AccessPose[1]>=.99f) ++Stage;
                const bool Done=Stage==4 && !Pilot->InCabin() && Eye.Y>275.;
                Key(EKeys::D,!Done && (Stage==1 || Stage==4));
                return Done;
            }));
    }
};
