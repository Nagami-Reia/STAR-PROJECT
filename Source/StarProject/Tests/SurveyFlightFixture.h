#pragma once
#include "../SurveyMode.h"
#include "../SurveyVessel.h"
#include "Misc/AutomationTest.h"
#include "InputKeyEventArgs.h"

// Place unrelated flight scenarios at the control station before sending real seat input.
struct FSurveyFlightFixture
{
    static void AtSeat(ASurveyPawn* Pilot) { Pilot->EnterCabin(SurveyVessel::AisleEye); }
    static FVector Velocity(const ASurveyPawn& Pilot) { return Pilot.HullVelocity; }
    static FVector PersonVelocity(const ASurveyPawn& Pilot) { return Pilot.PersonVelocity; }
    static double RollRate(const ASurveyPawn& Pilot) { return Pilot.RollRate; }
    static void SetGearClearance(ASurveyPawn& Pilot,double ClearanceCm) { Pilot.PositionLandingGear(ClearanceCm); }

    static bool AimAtEmptySky(ASurveyPawn* Pilot)
    {
        const FVector Position = Pilot->ShipPosition();
        const FVector Up = Position.GetSafeNormal();
        FVector Tangent, Bitangent;
        Up.FindBestAxisVectors(Tangent, Bitangent);
        TArray<FVector> Sights;
        for (const FQuantumBeacon& Beacon : Pilot->QuantumBeacons)
            if (Pilot->BeaconVisible(Beacon.Id))
                Sights.Add((Pilot->BeaconPosition(Beacon.Id) - Position).GetSafeNormal());

        // Leave room for the ship to move without bringing another marker into its 3-degree reticle.
        for (int Angle = 0; Angle < 360; Angle += 15)
        {
            const double Bearing = FMath::DegreesToRadians(double(Angle));
            const FVector Heading = (Up + Tangent * FMath::Cos(Bearing) + Bitangent * FMath::Sin(Bearing)).GetSafeNormal();
            if (Sights.ContainsByPredicate([&](const FVector& Sight) { return Sight.Dot(Heading) > FMath::Cos(FMath::DegreesToRadians(12.)); }))
                continue;
            Pilot->Ship->SetActorRotation(FRotationMatrix::MakeFromX(Heading).ToQuat());
            return true;
        }
        return false;
    }

    static void ClearParkedHull(ASurveyPawn* Pilot,FVector Goal,FAutomationTestBase* Test)
    {
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
            [Pilot,Goal,Test,Leg=0,Elapsed=0.]() mutable {
                const FTransform Hull=Pilot->Ship->GetActorTransform();
                const FVector Eye=Pilot->GetActorLocation(),Local=Hull.InverseTransformPosition(Eye);
                const FVector End=Hull.InverseTransformPosition(Goal);
                // The retractable stairs end on the port side. Walk outside
                // the skids before joining the centreline on the other side.
                const double Bow=End.X<0.?-1360.:1360.;
                const FVector2D Stops[]={{220.,-560.},{Bow,-560.},{Bow,560.}};
                const FVector2D Stop=Stops[Leg];
                const FVector Delta=Hull.TransformVectorNoScale(FVector(Stop.X-Local.X,Stop.Y-Local.Y,0.));
                const bool Reached=Delta.Size()<40.;
                if(Reached)++Leg;
                Elapsed+=FMath::Min(Pilot->GetWorld()->GetDeltaSeconds(),.05f);
                const bool Done=Leg==3 || (Leg==1 && End.Y< -560.) || Elapsed>24.;
                auto* PC=CastChecked<APlayerController>(Pilot->GetController());
                auto Hold=[&](FKey Key,bool On){
                    On=On && !Done && !Reached;
                    if(PC->IsInputKeyDown(Key)!=On)PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,On?IE_Pressed:IE_Released,On?1.f:0.f));
                };
                const double F=Delta.Dot(Pilot->GetActorForwardVector()),R=Delta.Dot(Pilot->GetActorRightVector());
                Hold(EKeys::W,F>22.);Hold(EKeys::S,F< -22.);Hold(EKeys::D,R>22.);Hold(EKeys::A,R< -22.);
                if(Elapsed>24.)Test->AddError(TEXT("Could not walk around parked hull from ")+Local.ToString());
                return Done;
            }));
    }

    static FVector StartUncrewedCoast(ASurveyPawn* Pilot)
    {
        Pilot->Ship->AddActorWorldOffset(Pilot->ShipPosition().GetSafeNormal() * 3000.);
        Pilot->HullVelocity = Pilot->Ship->GetActorForwardVector() * 3000.;
        return Pilot->ShipPosition();
    }

    // Real-time delays run for a different number of physics ticks under -benchmark.
    // Start the timer when the preceding input has completed, not when enqueuing.
    static void AfterSimulation(UWorld* World,double Seconds,TFunction<void()> Inspect)
    {
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
            [World,Seconds,Inspect=MoveTemp(Inspect),Start=-1.]() mutable {
                const double Now=World->GetTimeSeconds();
                if(Start<0.)Start=Now;
                if(Now-Start+1.e-5<Seconds)return false;
                Inspect();
                return true;
            }));
    }

    static void When(UWorld* World,TFunction<bool()> Reached,TFunction<void()> Inspect,float Timeout=5.f)
    {
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
            [World,Reached=MoveTemp(Reached),Inspect=MoveTemp(Inspect),Elapsed=0.f,Timeout]() mutable {
                Elapsed+=World->GetDeltaSeconds();
                if(!Reached() && Elapsed<Timeout) return false;
                Inspect();
                return true;
            }));
    }

    static void WalkOffShip(ASurveyPawn* Pilot,FAutomationTestBase* Test)
    {
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
            [Pilot,Test,Stage=0,Elapsed=0.]() mutable {
                auto* PC=CastChecked<APlayerController>(Pilot->GetController());
                const FVector Eye=Pilot->Ship->GetActorTransform().InverseTransformPosition(Pilot->GetActorLocation());
                const float Dt=Pilot->GetWorld()->GetDeltaSeconds();
                Elapsed+=Pilot->InCabin()?Dt:FMath::Min(Dt,.05f);
                auto Key=[PC](FKey K,bool Down){
                    if(PC->IsInputKeyDown(K)!=Down)
                        PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
                };
                if(Elapsed>12.)
                {
                    Key(EKeys::W,false);Key(EKeys::S,false);Key(EKeys::A,false);Key(EKeys::F,false);
                    Test->AddError(TEXT("Timed out walking from pilot station down boarding stairs: ")+Eye.ToString());
                    return true;
                }
                const bool AtPortal=FMath::Abs(Eye.X-220.)<35.;
                if(Stage==0 && AtPortal) ++Stage;
                Key(EKeys::S,Pilot->InCabin() && !AtPortal && Eye.X>220.);
                Key(EKeys::W,Pilot->InCabin() && !AtPortal && Eye.X<220.);
                if(Stage==1 && Eye.Y< -56.) ++Stage;
                if(Stage==2 && Pilot->bHatchOpen) ++Stage;
                Key(EKeys::F,Stage==2);
                if(Stage==3 && Pilot->AccessPose>=Pilot->FullTravel-.01f) ++Stage;
                const bool Done=Stage==4 && !Pilot->InCabin() && Eye.Y< -285. &&
                    FMath::IsNearlyEqual(Pilot->SurfaceClearance(),175.,1.);
                Key(EKeys::A,!Done && (Stage==1 || Stage==4));
                return Done;
            }));
    }
};
