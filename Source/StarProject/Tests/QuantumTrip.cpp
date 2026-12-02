#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SurveyFlightFixture.h"
#include "../SurveyTerrain.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "EngineUtils.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

namespace
{
void Button(APlayerController* PC,FKey Key,bool Down)
{
    PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
}

void Aim(ASurveyPawn* Pilot,int Beacon,bool Aligned=true)
{
    const FVector Direction=(Pilot->BeaconPosition(Beacon)-Pilot->ShipPosition()).GetSafeNormal();
    for(TActorIterator<AActor> It(Pilot->GetWorld());It;++It)
        if(FindObjectFast<UProceduralMeshComponent>(*It,TEXT("SurveyVesselHull")))
        {
            It->SetActorRotation(FRotationMatrix::MakeFromX(Aligned?Direction:-Direction).ToQuat());
            break;
        }
}

// Sample every game frame from B press through release at the destination.
class FQuantumLeg : public IAutomationLatentCommand
{
public:
    FQuantumLeg(FAutomationTestBase* Test,ASurveyPawn* Pilot,int Beacon)
        : Test(Test),Pilot(Pilot),Beacon(Beacon) {}
    bool Update() override
    {
        auto* PC=CastChecked<APlayerController>(Pilot->GetController());
        const FVector Position=Pilot->ShipPosition();
        const double Now=Pilot->GetWorld()->GetTimeSeconds();
        if(Start<0.){Start=Now;Previous=Position;Aim(Pilot,Beacon);Button(PC,EKeys::B,true);}
        const auto Phase=Pilot->QuantumPhase();
        if(Phase==EQuantumPhase::Calibrating && Calibration<0.){Calibration=Now;Button(PC,EKeys::B,false);}
        if(Phase==EQuantumPhase::Ready && Ready<0.)
        {
            Ready=Now;Button(PC,EKeys::LeftMouseButton,true);
            Test->TestTrue(TEXT("Calibration takes 5 to 7 seconds"),Calibration>0. && Ready-Calibration>=5.9 && Ready-Calibration<6.2);
        }
        if(Phase==EQuantumPhase::Travelling && Travel<0.)
        {
            Travel=Now;
            Button(PC,EKeys::LeftMouseButton,false);
            Test->TestTrue(TEXT("Launch takes a deliberate hold"),Travel-Ready>=.98 && Travel-Ready<1.2);
        }
        const double Step=FVector::Distance(Previous,Position);
        if(Step>0.1){++MovingFrames;MaxStep=FMath::Max(MaxStep,Step);}
        if(MovingFrames==60 && !Captured && Beacon==ASurveyPawn::StationBeacon)
        {
            FScreenshotRequest::RequestScreenshot(TEXT("QuantumOutbound.png"),false,false);
            Captured=true;
        }
        Previous=Position;
        if(Phase==EQuantumPhase::Idle && Travel>0.)
        {
            const double Range=FVector::Distance(Position,Pilot->BeaconPosition(Beacon))/1.e5;
            Test->AddInfo(FString::Printf(TEXT("Beacon %d: calibration %.2fs; travel %.2fs; %d moving frames; max step %.3f km; release %.3f km"),
                Beacon,Ready-Calibration,Now-Travel,MovingFrames,MaxStep/1.e5,Range));
            Test->TestTrue(TEXT("Releases 15 km from live destination"),FMath::IsNearlyEqual(Range,15.,.08));
            Test->TestTrue(TEXT("Continuous bounded travel with manual control restored"),MovingFrames>30 && MaxStep<=3.001e5 && Pilot->IsFlying());
            return true;
        }
        if(Now-Start>55.)
        {
            Button(PC,EKeys::B,false);
            Test->AddError(TEXT("Quantum route did not finish in time"));
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase* Test;
    ASurveyPawn* Pilot;
    int Beacon,MovingFrames=0;
    double Start=-1.,Calibration=-1.,Ready=-1.,Travel=-1.,MaxStep=0.;
    FVector Previous=FVector::ZeroVector;
    bool Captured=false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FQuantumTrip,"StarProject.Flight.QuantumRoundTrip",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FQuantumTrip::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    auto* PC=World?World->GetFirstPlayerController():nullptr;
    auto* Pilot=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Flight controls"),Pilot)) return false;
    TestEqual(TEXT("Sea level cruise m/s"),Pilot->CruiseLimitMS(0.),290.,.001);
    TestEqual(TEXT("Vacuum cruise m/s"),Pilot->CruiseLimitMS(3.e6),1000.,.001);
    TestTrue(TEXT("Intermediate cruise falls on descent"),Pilot->CruiseLimitMS(100000)>Pilot->CruiseLimitMS(10000) && Pilot->CruiseLimitMS(10000)>290.);
    auto After=[](float Dt,TFunction<void()> F){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(F),Dt));
    };
    Pilot->ResetDeveloperPosition(); FSurveyFlightFixture::AtSeat(Pilot);Button(PC,EKeys::F,true);
    After(.2f,[=]{Button(PC,EKeys::F,false);});
    auto StartRadius=MakeShared<double>();
    auto StartTime=MakeShared<double>();
    const FVector Basin=FVector(.89,.42,-.17).GetSafeNormal();
    for(bool Vacuum : {false,true})
    {
        After(.1f,[=]{
            const double Radius=Vacuum ? SurveyTerrain::MeanRadius+3.e8 : SurveyTerrain::GroundRadius(Basin)+3000.;
            Pilot->SetActorLocation(Basin*Radius);
            // Seed a level test craft so its body-up thrust follows the altitude column.
            for(TActorIterator<AActor> It(World);It;++It)
                if(FindObjectFast<UProceduralMeshComponent>(*It,TEXT("SurveyVesselHull")))
                {
                    It->SetActorRotation(FRotationMatrix::MakeFromZX(Basin,FVector::UpVector).ToQuat());
                    break;
                }
            Button(PC,EKeys::SpaceBar,true);Button(PC,EKeys::LeftShift,true);
        });
        After(.12f,[=]{FScreenshotRequest::RequestScreenshot(Vacuum?TEXT("HUDVacuum.png"):TEXT("HUDAir.png"),false,false);});
        // Capture outside the timed interval so screenshot readback cannot stall a sampled frame.
        After(.35f,[=]{*StartRadius=Pilot->ShipPosition().Size();*StartTime=World->GetTimeSeconds();});
        After(.45f,[=,this]{
            const double Speed=(Pilot->ShipPosition().Size()-*StartRadius)*.01/(World->GetTimeSeconds()-*StartTime);
            AddInfo(FString::Printf(TEXT("Measured manual cruise %.2f m/s at datum altitude %.0f m"),Speed,
                (*StartRadius-SurveyTerrain::MeanRadius)*.01));
            TestTrue(TEXT("Actual Shift cruise matches atmosphere cap"),FMath::IsNearlyEqual(Speed,Vacuum?1000.:290.,3.));
            Button(PC,EKeys::SpaceBar,false);Button(PC,EKeys::LeftShift,false);
        });
    }
    After(.2f,[=]{
        const FVector City=Pilot->BeaconPosition(ASurveyPawn::CityBeacon);
        Pilot->SetActorLocation(City+City.GetSafeNormal()*60000.);
        Pilot->Destination=ASurveyPawn::StationBeacon;
        Button(PC,EKeys::B,true);});
    After(.25f,[=]{Button(PC,EKeys::B,false);});
    After(.2f,[=,this]{TestTrue(TEXT("Tap does not engage"),Pilot->QuantumPhase()==EQuantumPhase::Idle);Button(PC,EKeys::B,true);});
    After(2.2f,[=,this]{TestTrue(TEXT("One hold engages only once"),Pilot->QuantumPhase()==EQuantumPhase::Calibrating);Button(PC,EKeys::B,false);});
    After(.15f,[=]{Button(PC,EKeys::B,true);});
    After(1.3f,[=,this]{Button(PC,EKeys::B,false);TestTrue(TEXT("Hold cancels calibration"),Pilot->QuantumPhase()==EQuantumPhase::Idle);});
    After(.2f,[=]{Button(PC,EKeys::B,true);});
    After(1.2f,[=]{
        Button(PC,EKeys::B,false);
        Pilot->SetActorLocation(Pilot->ShipPosition().GetSafeNormal()*(SurveyTerrain::MeanRadius+980000.));
        Aim(Pilot,ASurveyPawn::StationBeacon);
    });
    After(1.f,[=,this]{
        TestEqual(TEXT("Aligned beacon remains inhibited below 10 km"),Pilot->CalibrationFraction(),0.);
        FScreenshotRequest::RequestScreenshot(TEXT("HUDLowAltitude.png"),false,false);
        Button(PC,EKeys::W,true);Button(PC,EKeys::LeftShift,true);
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
        [Pilot,Elapsed=0.]() mutable {
            Elapsed+=Pilot->GetWorld()->GetDeltaSeconds();
            return Pilot->ShipPosition().Size()>SurveyTerrain::MeanRadius+104.e4 || Elapsed>8.;
        }));
    After(.4f,[=,this]{
        Button(PC,EKeys::W,false);Button(PC,EKeys::LeftShift,false);
        TestTrue(TEXT("Climbing through the floor resumes aligned calibration"),Pilot->CalibrationFraction()>0.);
        Aim(Pilot,ASurveyPawn::StationBeacon,false);
    });
    auto Partial=MakeShared<double>();
    After(.25f,[=]{*Partial=Pilot->CalibrationFraction();Button(PC,EKeys::W,true);});
    auto PrepPosition=MakeShared<FVector>();
    After(.15f,[=]{*PrepPosition=Pilot->ShipPosition();});
    After(.5f,[=,this]{
        Button(PC,EKeys::W,false);
        TestEqual(TEXT("Off-axis calibration is paused"),Pilot->CalibrationFraction(),*Partial);
        TestTrue(TEXT("Manual flight remains available in preparation"),FVector::Dist(*PrepPosition,Pilot->ShipPosition())>100.);
        Aim(Pilot,ASurveyPawn::StationBeacon);
    });
    After(2.f,[=]{FScreenshotRequest::RequestScreenshot(TEXT("HUDCalibration.png"),false,false);*Partial=Pilot->CalibrationFraction();Aim(Pilot,ASurveyPawn::StationBeacon,false);});
    After(.6f,[=,this]{
        TestTrue(TEXT("Turning away retains partial progress"),*Partial>.25 && FMath::IsNearlyEqual(*Partial,Pilot->CalibrationFraction(),.02));
        Aim(Pilot,ASurveyPawn::StationBeacon);Button(PC,EKeys::LeftMouseButton,true);
    });
    After(6.f,[=,this]{
        TestTrue(TEXT("LMB held before READY cannot launch"),Pilot->QuantumPhase()==EQuantumPhase::Ready);
        FScreenshotRequest::RequestScreenshot(TEXT("HUDReady.png"),false,false);Button(PC,EKeys::LeftMouseButton,false);
    });
    After(.15f,[=]{Button(PC,EKeys::LeftMouseButton,true);});
    After(.25f,[=]{Button(PC,EKeys::LeftMouseButton,false);});
    After(.25f,[=,this]{TestTrue(TEXT("Short click stays ready"),Pilot->QuantumPhase()==EQuantumPhase::Ready);Button(PC,EKeys::LeftMouseButton,true);});
    After(1.3f,[=,this]{TestTrue(TEXT("Hold launches"),Pilot->QuantumPhase()==EQuantumPhase::Travelling);Button(PC,EKeys::LeftMouseButton,false);Button(PC,EKeys::B,true);});
    auto Cancelled=MakeShared<FVector>();
    After(1.2f,[=,this]{Button(PC,EKeys::B,false);*Cancelled=Pilot->ShipPosition();TestTrue(TEXT("Hold drops out during travel"),Pilot->QuantumPhase()==EQuantumPhase::Idle);});
    After(.3f,[=,this]{TestTrue(TEXT("Cancelled vessel stays in place"),Cancelled->Equals(Pilot->ShipPosition(),.5));});
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FQuantumLeg>(this,Pilot,ASurveyPawn::StationBeacon));
    After(.15f,[]{});
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FQuantumLeg>(this,Pilot,ASurveyPawn::CityBeacon));
    After(.15f,[=]{Pilot->ResetDeveloperPosition(); FSurveyFlightFixture::AtSeat(Pilot);Pilot->Destination=0;});
    return true;
}
#endif
