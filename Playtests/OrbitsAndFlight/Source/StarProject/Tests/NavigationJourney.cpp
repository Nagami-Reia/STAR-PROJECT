#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "CrewTestDrive.h"
#include "../SurveyPort.h"
#include "../SurveyShip.h"
#include "../SurveyTerrain.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"

namespace
{
void Key(APlayerController* PC,FKey K,bool Down)
{
    PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
}
void After(float Seconds,TFunction<void()> Action)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Seconds));
}
// Drive the same keyboard controls as the pilot, measuring the selected fix each frame.
class FReturnFlight : public IAutomationLatentCommand
{
public:
    FReturnFlight(ASurveyPawn* InPilot,FAutomationTestBase* InTest):Pilot(InPilot),Test(InTest){}
    bool Update() override
    {
        auto* PC=CastChecked<APlayerController>(Pilot->GetController());
        FVector Pos=Pilot->GetActorLocation(), Up=Pos.GetSafeNormal();
        FVector Delta=FVector::VectorPlaneProject(Pilot->TargetPosition()-Pos,Up);
        const double Gap=Delta.Size()*.01, H=Pilot->HullClearanceM();
        if(!Assigned && Gap<180.){
            Test->TestTrue(TEXT("Returned to the named discovery within 180 m"),Pilot->Destination>=20);
            Pilot->Destination=0; Assigned=true;
        }
        const FVector Velocity=Pilot->GetSystemFlight().VelocityMS;
        const FVector Horizontal=FVector::VectorPlaneProject(Velocity,Up);
        const double Speed=Horizontal.Size();
        bool Done=Assigned && Gap<4.5 && H<.05 && Velocity.Size()<2.;
        bool Timeout=FPlatformTime::Seconds()-Started>175.;
        auto* Ship=*TActorIterator<ASurveyShip>(Pilot->GetWorld());
        const FVector Forward=Pilot->GetActorForwardVector(),Right=Pilot->GetActorRightVector();
        const FVector Spin=Ship->AngularVelocity();
        auto Set=[&](FKey K,bool Desired){
            bool On=Desired && !Done && !Timeout;
            if(PC->IsInputKeyDown(K)!=On) Key(PC,K,On);
        };
        if(Assigned && Gap<75.) Fine=true;
        const FVector To=Delta*.01-Horizontal*(Fine?.55:1.7);
        const double F=To.Dot(Forward),R=To.Dot(Right);
        const double Bearing=FMath::RadiansToDegrees(FMath::Atan2(R,F));
        const double HeadingError=FMath::UnwindDegrees(Bearing-FMath::RadiansToDegrees(Spin.Dot(Up))*.21);
        const double ApproachHeight=Fine?(Gap>4.?FMath::Clamp(Gap*.15,3.,12.):-1.):FMath::Clamp(Gap*.058+6.,6.,1050.);
        const double Descent=FMath::Clamp((ApproachHeight-H)*.38,-32.,15.);
        const double TargetPitch=Fine?0.:FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Descent,FMath::Max(42.,Speed)))+1.1,-20.,14.);
        const double Pitch=FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Forward.Dot(Up),-1.,1.)));
        const double PitchError=TargetPitch-Pitch+FMath::RadiansToDegrees(Spin.Dot(Right))*.21;
        const double TargetSpeed=FMath::Min(210.,FMath::Sqrt(18.*FMath::Max(0.,Gap-28.)));
        const bool OffCourse=FMath::Abs(Bearing)>38.;
        const bool Slow=OffCourse || Speed>TargetSpeed+3.;
        Set(EKeys::LeftAlt,Fine);
        Set(EKeys::Q,!Fine && HeadingError< -1.8); Set(EKeys::E,!Fine && HeadingError>1.8);
        Set(EKeys::W,Fine?F>1.:PitchError< -1.4); Set(EKeys::S,Fine?F< -1.:PitchError>1.4);
        Set(EKeys::A,Fine && R< -1.); Set(EKeys::D,Fine && R>1.);
        Set(EKeys::Up,Fine && PitchError>1.); Set(EKeys::Down,Fine && PitchError< -1.);
        Set(EKeys::X,!Fine && Slow);
        Set(EKeys::LeftControl,Fine?H>ApproachHeight+.15:Slow);
        Set(EKeys::SpaceBar,Fine?H<ApproachHeight-.75:H<18. && Pilot->VerticalSpeed<1.);
        Set(EKeys::LeftShift,!Fine && !OffCourse && Speed<TargetSpeed-3.);
        Set(EKeys::G,Fine && !Ship->Hardware.bGearDown);
        if(Timeout) Test->AddError(FString::Printf(TEXT("Return timed out: distance %.1f m, clearance %.1f m, speed %.1f m/s"),Gap,H,Speed));
        if(Done) Test->AddInfo(TEXT("Flew from Civic Commons to named discovery, aligned with pad 01 and touched down"));
        return Done || Timeout;
    }
private:
    ASurveyPawn* Pilot;
    FAutomationTestBase* Test;
    bool Assigned=false,Fine=false;
    double Started=FPlatformTime::Seconds();
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNavigationJourney,"StarProject.Flight.NavigationJourney",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FNavigationJourney::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport->GetWorld();
    auto* PC=W->GetFirstPlayerController();
    auto* P=CastChecked<ASurveyPawn>(PC->GetPawn());
    auto* Port=*TActorIterator<ASurveyPort>(W);
    P->SetActorLocation(P->ShipPosition());
    TestFalse(TEXT("Out-of-range coordinate rejected"),P->EnterCoordinates(TEXT("Invalid"),TEXT("-90.1"),TEXT("0")));
    TestTrue(TEXT("Plot custom geographic fix"),P->EnterCoordinates(TEXT("Arctic"),TEXT("74"),TEXT("-152")));
    TestTrue(TEXT("Latitude round trips"),FMath::IsNearlyEqual(P->TargetPosition().GetSafeNormal().Z,FMath::Sin(FMath::DegreesToRadians(74.)),1.e-8));
    for(int I=0;I<19;++I){
        P->Destination=I==0?0:I+1;
        TestTrue(TEXT("Selectable stand matches geometry"),P->TargetPosition().Equals(Port->PadPosition(I),.01));
    }
    Key(PC,EKeys::N,true);
    After(.18f,[=,this]{Key(PC,EKeys::N,false);TestTrue(TEXT("Navigation book takes pointer focus"),PC->bShowMouseCursor);P->CloseNavigation();Key(PC,EKeys::R,true);});
    After(.18f,[=,this]{Key(PC,EKeys::R,false);TestTrue(TEXT("On-foot scan selected contact"),P->Marks.Num()>=2);});
    FCrewTestDrive::Queue(*this,P,true);
    After(.2f,[=,this]{TestTrue(TEXT("Boarded ship"),P->IsFlying());TestTrue(TEXT("Ship scanner acquires airport"),P->Scan());
        Key(PC,EKeys::M,true);});
    After(.2f,[=,this]{Key(PC,EKeys::M,false);
        TestTrue(TEXT("Name the current-position waypoint"),P->RenameSelected(TEXT("Return stand")));
        P->Destination=1;const FVector City=P->TargetPosition();
        P->SetActorLocation(City.GetSafeNormal()*(City.Size()+130000.));
        P->Destination=20+P->Marks.Num()-1;
        TestTrue(TEXT("Start over city at least ten kilometres from recorded fix"),FVector::Dist(P->GetActorLocation(),P->TargetPosition())>1000000.);
    });
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FReturnFlight>(P,this));
    FCrewTestDrive::Queue(*this,P,false);
    After(.2f,[=,this]{TestFalse(TEXT("Disembarked on assigned stand"),P->IsFlying());
        TestTrue(TEXT("Ship rests on assigned pad"),FVector::Dist(P->ShipPosition(),Port->PadPosition(0))<600.);});
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCheckpointRestart,"StarProject.Journal.ProcessRestart",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FCheckpointRestart::RunTest(const FString&)
{
    FString Phase,Site,Profile;
    if(!FParse::Value(FCommandLine::Get(),TEXT("SurveyCheckpointPhase="),Phase)) {AddInfo(TEXT("Cross-process case requires a phase and isolated profile"));return true;}
    if(!FParse::Value(FCommandLine::Get(),TEXT("SurveyCheckpointCase="),Site) || !FParse::Value(FCommandLine::Get(),TEXT("SurveyTestProfile="),Profile)) return false;
    auto* W=GEngine->GameViewport->GetWorld();auto* PC=W->GetFirstPlayerController();
    auto* P=CastChecked<ASurveyPawn>(PC->GetPawn());
    const bool Orbit=Site==TEXT("Orbit"),Airport=Site==TEXT("Port");
    const FVector N=FVector(.87,.45,-.2).GetSafeNormal();
    const FVector Expected=Airport?(*TActorIterator<ASurveyPort>(W))->PadPosition(0):N*(SurveyTerrain::GroundRadius(N)+(Orbit?4200000.:175.));
    const FString Name=TEXT("Survey ")+Site;
    if(Phase==TEXT("Write")){
        if(Orbit) FCrewTestDrive::Queue(*this,P,true);
        After(.25f,[=,this]{P->SetActorLocation(Expected+Expected.GetSafeNormal()*(Airport?175.:0.));TestEqual(TEXT("Initial travel mode"),P->IsFlying(),Orbit);});
        After(.25f,[=,this]{TestTrue(TEXT("Mark the site"),P->MarkPosition(Name,P->GetActorLocation(),TEXT("")));
            TestTrue(TEXT("Manual checkpoint"),P->WriteCheckpoint());
            TestTrue(TEXT("Edit journal immediately before exit"),P->RenameSelected(Name+TEXT(" final")));
            // Quit through the same action exposed in the navigation book, after the test report is flushed.
            FTimerHandle QuitTimer;
            P->GetWorld()->GetTimerManager().SetTimer(QuitTimer,[P]{P->SaveAndQuit();},1.f,false);});
    }else{
        TestEqual(TEXT("Restored travel mode"),P->IsFlying(),Orbit);
        TestTrue(TEXT("Restored pilot within four metres"),FVector::Dist(P->GetActorLocation(),Expected)<400.);
        TestTrue(TEXT("Restored pilot above support"),P->SurfaceClearance()>170.);
        TestEqual(TEXT("Restored active waypoint including unsaved pre-exit rename"),P->TargetLabel(P->Destination),Name+TEXT(" final"));
        TestTrue(TEXT("Waypoint still resolves to original site"),FVector::Dist(P->TargetPosition(),Expected)<400.);
        const FVector Vessel=Orbit?Expected:(*TActorIterator<ASurveyPort>(W))->PadPosition(0);
        TestTrue(TEXT("Recovered parked or airborne ship"),FVector::Dist(P->ShipPosition(),Vessel)<1100.);
        if(Site==TEXT("Field")){
            const FString Base=TEXT("SurveyTest_")+Profile;
            int Latest=0;int64 Generation=0;
            for(int I=0;I<2;++I){
                if(auto* S=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromSlot(Base+FString::FromInt(I),0));S && S->Generation>Generation){Latest=I;Generation=S->Generation;}
            }
            auto* Revised=CastChecked<USurveyJournal>(UGameplayStatics::LoadGameFromSlot(Base+FString::FromInt(Latest),0));
            Revised->Pilot.Height=-3000.; // Previous terrain put the pilot below the current surface.
            Revised->Generation=Generation+1;
            TestTrue(TEXT("Prepare buried checkpoint"),UGameplayStatics::SaveGameToSlot(Revised,Base+FString::FromInt(1-Latest),0));
            TestTrue(TEXT("Restore revised terrain"),P->ContinueCheckpoint());
            TestTrue(TEXT("Pilot stands on current terrain"),FMath::IsNearlyEqual(P->SurfaceClearance(),175.,2.));
            Revised->Version=-1;
            UGameplayStatics::SaveGameToSlot(Revised,Base+FString::FromInt(1-Latest),0);
            TestTrue(TEXT("Recover previous valid generation"),P->ContinueCheckpoint());
            TestEqual(TEXT("Recovered waypoint"),P->TargetLabel(P->Destination),Name+TEXT(" final"));
        }
    }
    return true;
}
#endif
