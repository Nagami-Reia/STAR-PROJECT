#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyShip.h"
#include "../SurveyTerrain.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"

// Set a repeatable starting mark for other suites. Every change of travel mode then
// goes through the same movement, pressure-hatch and seat inputs as a player.
class FCrewTestDrive : public IAutomationLatentCommand
{
public:
    static void Queue(FAutomationTestBase& Test,ASurveyPawn* Pawn,bool Board)
    {
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FCrewTestDrive>(Test,Pawn,Board));
    }
    FCrewTestDrive(FAutomationTestBase& Test,ASurveyPawn* Pawn,bool Board)
        :Check(Test),Owner(Pawn),bBoard(Board) {}
    virtual bool Update() override
    {
        ASurveyPawn* P=Owner.Get();
        if(!P || !P->Ship) return true;
        auto* PC=Cast<APlayerController>(P->GetController());
        if(!PC) return true;
        if((bBoard && P->bFlying) || (!bBoard && P->Crew.Place==ECrewPlace::Ground && !P->bFlying))
        {
            Keys(*PC,0,false);
            return true;
        }
        if(Start<0.) Start=FPlatformTime::Seconds();
        if(FPlatformTime::Seconds()-Start>32.)
        {
            Keys(*PC,0,false);
            const FTransform Hull=P->Ship->GetActorTransform();
            const FVector Radial=SurveySystem::LocalCm(P->BodyFrame,P->GetActorLocation()).GetSafeNormal();
            const FVector Local=Hull.InverseTransformPosition(P->GetActorLocation()-Radial*175.);
            const FVector Aim=Hull.InverseTransformVectorNoScale(P->Heading);
            Check.AddError(FString::Printf(TEXT("Crew %s stalled at place %d, tread %.6f, door %.6f, seat %.6f, deck %s, ground feet %s, heading %s, steps %.3f, W %d, F %d, initial feet %s, gear %.3f, supported %d, speed %.3f m/s, clearance %.2f m"),
                bBoard?TEXT("boarding"):TEXT("exit"),int(P->Crew.Place),P->Crew.Stair,P->Crew.Hatch,P->Crew.Seat,
                *P->Crew.DeckFeet.ToString(),*Local.ToString(),*Aim.ToString(),P->Ship->Hardware.Stair,PC->IsInputKeyDown(EKeys::W),LastUse,
                *FirstGroundFeet.ToString(),P->Ship->Hardware.Gear,P->Ship->GearSupported(),P->SystemFlight.VelocityMS.Size(),P->HullClearanceM()));
            return true;
        }
        if(!Initialised)
        {
            Initialised=true;
            if(bBoard && P->Crew.Place==ECrewPlace::Ground)
            {
                P->Ship->StopWalking();
                const FTransform Frame=P->Ship->GetActorTransform();
                const FVector Mark=Frame.TransformPosition(FVector(87.5,470.,-220.));
                const FVector Up=SurveySystem::LocalCm(P->BodyFrame,Mark).GetSafeNormal();
                FHitResult Floor;
                FCollisionQueryParams Query(SCENE_QUERY_STAT(CrewRouteStart),false,P->Ship.Get());
                const bool Supported=P->GetWorld()->LineTraceSingleByChannel(Floor,Mark+Up*140.,Mark-Up*220.,ECC_GameTraceChannel1,Query)
                    && !Floor.bStartPenetrating && Floor.ImpactNormal.Dot(Up)>.64;
                const FVector Standing=Supported?Floor.ImpactPoint:
                    SurveySystem::WorldCm(P->BodyFrame,Up*SurveyTerrain::GroundRadius(Up,P->BodyFrame));
                P->SetActorLocation(Standing+Up*175.);
                P->Heading=-P->Ship->GetActorRightVector();
                P->SystemFlight.VelocityMS=FVector::ZeroVector;
                FirstGroundFeet=Frame.InverseTransformPosition(Standing);
                Keys(*PC,1,false);
            }
            return false;
        }
        if(P->bFlying || P->Crew.Seat>0.)
        {
            Keys(*PC,0,P->bFlying && P->CanLeavePilotSeat());
            return false;
        }
        if(P->Crew.Place==ECrewPlace::Ground)
        {
            if(FirstGroundFeet.IsNearlyZero())
                FirstGroundFeet=P->Ship->GetActorTransform().InverseTransformPosition(P->GetActorLocation())-FVector::UpVector*175.;
            P->Heading=-P->Ship->GetActorRightVector();
            Keys(*PC,1,false);
            return false;
        }
        if(P->Crew.Place==ECrewPlace::Stairs)
        {
            const bool NeedDoor=bBoard && P->Crew.Stair>.999 && P->Crew.Hatch<.999;
            P->Heading=P->Ship->GetActorRightVector()*(bBoard?-1.:1.);
            Keys(*PC,NeedDoor?0:1,NeedDoor);
            return false;
        }
        if(P->Crew.Place==ECrewPlace::Cabin)
        {
            const bool WalkToHandle=bBoard?P->Crew.Hatch>.001:P->Crew.Hatch<.999;
            const FVector Goal=WalkToHandle?FVector(93.,91.,-29.):(bBoard?FVector(357.,65.,-29.):FVector(87.5,180.,-29.));
            const FVector Delta=Goal-P->Crew.DeckFeet;
            const bool NeedWalk=Delta.SizeSquared2D()>FMath::Square(13.);
            if(NeedWalk)
                P->Heading=P->Ship->GetActorTransform().TransformVectorNoScale(Delta.GetSafeNormal2D());
            Keys(*PC,NeedWalk?1:0,!NeedWalk);
        }
        return false;
    }
private:
    void Keys(APlayerController& PC,int Fore,bool Use)
    {
        auto Input=[&PC](FKey Key,bool On)
        {PC.InputKey(FInputKeyEventArgs::CreateSimulated(Key,On?IE_Pressed:IE_Released,On?1.f:0.f));};
        if(Fore!=LastFore)
        {
            if(LastFore) Input(LastFore>0?EKeys::W:EKeys::S,false);
            if(Fore) Input(Fore>0?EKeys::W:EKeys::S,true);
            LastFore=Fore;
        }
        const bool Tap=Use && !RequestedUse;
        if(Tap!=LastUse) {Input(EKeys::F,Tap);LastUse=Tap;}
        RequestedUse=Use;
    }
    FAutomationTestBase& Check;
    TWeakObjectPtr<ASurveyPawn> Owner;
    bool bBoard,Initialised=false,LastUse=false,RequestedUse=false;
    int LastFore=0;
    FVector FirstGroundFeet=FVector::ZeroVector;
    double Start=-1.;
};
#endif

