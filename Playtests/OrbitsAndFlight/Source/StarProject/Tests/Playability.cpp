#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../SurveyShip.h"
#include "../SurveyTerrain.h"
#include "../SurveySettlement.h"
#include "../SurveyFlightDynamics.h"
#include "../SurveyOrbitalStation.h"
#include "../BerthGangway.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"

namespace
{
class FSurveyFrameCheck : public IAutomationLatentCommand
{
public:
    explicit FSurveyFrameCheck(TFunction<bool()> InRun):Run(MoveTemp(InRun)) {}
    bool Update() override { return Run(); }
private:
    TFunction<bool()> Run;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayabilityRecovery,"StarProject.Playability.ProgressAndRecovery",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FPlayabilityRecovery::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!TestNotNull(TEXT("Survey world"),World)) return false;
    auto* P=World->SpawnActor<ASurveyPawn>();
    P->SetActorTickEnabled(false);
    P->bFirstTick=false; P->bSurveyStarted=true; P->bCheckpointEnabled=true;
    P->Profile=TEXT("SurveyTest_Recovery_")+FGuid::NewGuid().ToString(EGuidFormats::Digits);
    P->QuarryCommission.bAccepted=true;
    P->MarkPosition(TEXT("Field notebook"),P->GetActorLocation(),TEXT(""));
    P->PilotLog.Assignment=0;
    P->TrackAssignment(4);
    TestEqual(TEXT("Dispatch refuses an unearned final assignment"),P->PilotLog.Assignment,0);
    P->bFlying=true; P->SelectStationCourse();
    TestFalse(TEXT("Navigation cannot bypass the four-report requirement"),P->Station.bCourse);
    P->bFlying=false;
    P->Station.Access=EStationAccess::Interior;
    P->Station.WalkerM=FVector(17.8,1.45,SurveyOrbit::EyeM);
    P->Station.bCourse=true; P->SystemFlight.bCoursePlotted=true; P->SystemFlight.Course=ESurveyBody::Meridian;
    P->PilotLog.Assignment=4;
    P->ApplyStationPose();
    TestTrue(TEXT("Both rotating slots contain the stranded player"),P->WriteCheckpoint() && P->WriteCheckpoint());
    bool Damaged=false;
    auto* Before=USurveyJournal::ReadNewest(P->Profile,Damaged);
    if(TestNotNull(TEXT("Stranded save is valid"),Before))
    {
        Before->Version=10;
        P->RestoreCheckpoint(Before);
        TestTrue(TEXT("Older archive tracking is cleared with the station visit preserved"),
            P->PilotLog.Assignment==0 && !P->Station.bCourse && !P->SystemFlight.bCoursePlotted && P->Station.OnFoot());
    }
    P->RecoverToShip();
    TestTrue(TEXT("Station rescue reaches the berthed pilot seat"),P->bFlying && P->Crew.Place==ECrewPlace::Pilot &&
        P->Crew.Seat==1. && P->Crew.Hatch==0. && P->Station.Access==EStationAccess::Berthed);
    P->bFlying=false;
    TestTrue(TEXT("Reload after rescue stays seated, keeps the notebook and commission"),
        P->ContinueCheckpoint() && P->bFlying && P->Station.Access==EStationAccess::Berthed &&
        P->QuarryCommission.bAccepted && P->Marks.ContainsByPredicate([](const FSurveyMark& M){return M.Name==TEXT("Field notebook");}));
    P->Station=FStationVisit{}; P->PilotLog.bPropulsionDisabled=true; P->bRiding=true;
    P->RecoverToShip();
    TestTrue(TEXT("Surface rescue repairs propulsion and leaves the train at a supported landing pad"),
        !P->bRiding && P->bFlying && !P->PilotLog.bPropulsionDisabled && P->bGearContact &&
        FVector::Dist(P->ShipPosition(),P->Port->PadPosition(0))<250.);
    TestTrue(TEXT("Surface recovery is a valid durable checkpoint"),P->ContinueCheckpoint() && P->bFlying && P->bGearContact);
    P->UpdatePilotView(.1);
    const FVector PilotRay=P->Ship->GetActorQuat().UnrotateVector(P->Camera->GetForwardVector());
    TestTrue(TEXT("Seated forward sight line stays within four degrees of the horizon"),FMath::Abs(PilotRay.Z)<.07);
    P->bCheckpointEnabled=false;
    P->bFlying=false; P->Crew=FSurveyCrewLog{}; P->bRiding=true;
    P->Crew.DeckFeet=FVector(40.,0.,129.);
    auto StoreCameraPosition=[&](const TCHAR* Name)
    {
        FString Dir;
        if(!FParse::Value(FCommandLine::Get(),TEXT("FlightReviewDir="),Dir)) return;
        P->bCheckpointEnabled=true;
        TArray<uint8> Data;
        const bool Stored=P->WriteCheckpoint() &&
            UGameplayStatics::LoadDataFromSlot(Data,P->Profile+FString::FromInt(P->SaveGeneration%2),0) &&
            FFileHelper::SaveArrayToFile(Data,*(Dir/FString(Name)));
        TestTrue(FString(TEXT("Saved camera position "))+Name,Stored);
        P->bCheckpointEnabled=false;
    };
    const auto Car=P->Port->CarFrame();
    P->SetActorLocation(Car.TransformPosition(FVector(40.,0.,304.)));
    P->Heading=Car.GetUnitAxis(EAxis::X); P->UpdateCrewView(.04,true);
    TestTrue(TEXT("The train camera stays ahead of the pack at eye level"),FVector::Dist(P->GetActorLocation(),P->Camera->GetComponentLocation())<25.);
    StoreCameraPosition(TEXT("Carriage.sav"));
    P->bRiding=false;
    const auto Desk=P->Exchange->GetActorTransform();
    P->SetActorLocation(Desk.TransformPosition(FVector(0.,105.,175.)));
    P->Heading=-Desk.GetUnitAxis(EAxis::Y); P->UpdateCrewView(.04,true);
    const auto CounterEye=Desk.InverseTransformPosition(P->Camera->GetComponentLocation());
    TestTrue(TEXT("Turning the back to the geological counter keeps the camera on the visitor side"),CounterEye.Y<143.);
    StoreCameraPosition(TEXT("Exchange.sav"));
    P->QuarryCommission.Finding=EQuarryFinding::ColumnarBasalt;
    for(auto Body:{ESurveyBody::Ferrum,ESurveyBody::Rime,ESurveyBody::Cinder})
    {
        auto& Book=P->Investigations.AddDefaulted_GetRef(); Book.Body=Body;
        Book.Finding=Body==ESurveyBody::Ferrum?EFieldFinding::ProspectA:Body==ESurveyBody::Rime?EFieldFinding::MappedContact:EFieldFinding::SmoothFlowFirst;
    }
    P->TrackAssignment(4);
    TestTrue(TEXT("The fourth report unlocks archive tracking"),P->PilotLog.Assignment==4 && P->Station.bCourse);
    P->Station.Access=EStationAccess::Approach;
    auto Hint=[&](FVector Error,const TCHAR* Key)
    {
        P->Station.ShipM=-Error;
        P->Station.RelativeMS=FVector::ZeroVector;
        TestTrue(FString(TEXT("Docking correction "))+Key,
            P->CurrentPrompts(P->CurrentGuide()).Contains(ASurveyPawn::LogText(Key).ToString()));
    };
    Hint(FVector(30.,0.,0.),TEXT("Dock.Forward")); Hint(FVector(-4.,0.,0.),TEXT("Dock.Back"));
    Hint(FVector(6.,3.,0.),TEXT("Dock.Right")); Hint(FVector(6.,-3.,0.),TEXT("Dock.Left"));
    Hint(FVector(6.,0.,3.),TEXT("Dock.Up")); Hint(FVector(6.,0.,-3.),TEXT("Dock.Down"));
    P->SetPilotControl(true);
    P->BeginStationApproach();
    auto* PC=World->GetFirstPlayerController();
    static const TPair<const TCHAR*,FKey> Inputs[]={{TEXT("Dock.Forward"),EKeys::W},{TEXT("Dock.Back"),EKeys::S},
        {TEXT("Dock.Left"),EKeys::A},{TEXT("Dock.Right"),EKeys::D},{TEXT("Dock.Up"),EKeys::SpaceBar},
        {TEXT("Dock.Down"),EKeys::LeftControl},{TEXT("Fly.Brake"),EKeys::X}};
    const double Start=World->GetTimeSeconds();
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FSurveyFrameCheck>([this,P,PC,World,Start,Held=FKey()]() mutable
    {
        const double Seconds=World->GetTimeSeconds()-Start;
        if(P->Station.Access==EStationAccess::Berthed || Seconds>=70.)
        {
            if(Held.IsValid()) PC->InputKey(FInputKeyEventArgs::CreateSimulated(Held,IE_Released,0.f));
            AddInfo(FString::Printf(TEXT("Following displayed docking keys: %.1f s, berth error %s m, speed %.2f m/s"),
                Seconds,*P->Station.ShipM.ToCompactString(),P->Station.RelativeMS.Size()));
            TestTrue(TEXT("The displayed inputs take the ship from approach to coupled berth"),P->Station.Access==EStationAccess::Berthed);
            for(int I=0;I<2;++I) UGameplayStatics::DeleteGameInSlot(P->Profile+FString::FromInt(I),0);
            P->Ship->Destroy(); P->Destroy();
            return true;
        }
        const auto Prompts=P->CurrentPrompts(P->CurrentGuide());
        FKey Next=P->Station.CanCouple()?EKeys::F:FKey();
        for(const auto& Input:Inputs)
            if(!Prompts.IsEmpty() && Prompts[0]==ASurveyPawn::LogText(Input.Key).ToString()) {Next=Input.Value;break;}
        if(Next!=Held)
        {
            if(Held.IsValid()) PC->InputKey(FInputKeyEventArgs::CreateSimulated(Held,IE_Released,0.f));
            if(Next.IsValid()) PC->InputKey(FInputKeyEventArgs::CreateSimulated(Next,IE_Pressed,1.f));
            Held=Next;
        }
        P->TickStation(*PC,World->GetDeltaSeconds(),true);
        return false;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBerthWalk,"StarProject.Playability.WalkBackToCabin",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FBerthWalk::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    auto* PC=World?World->GetFirstPlayerController():nullptr;
    if(!TestNotNull(TEXT("Station walking world"),PC)) return false;
    auto* P=World->SpawnActor<ASurveyPawn>();
    P->SetActorTickEnabled(false);
    P->bFirstTick=false; P->bSurveyStarted=true; P->bCheckpointEnabled=false;
    P->bFlying=false; P->Station.Access=EStationAccess::Berthed; P->Station.ViewYaw=180.;
    P->Crew.Place=ECrewPlace::Gangway; P->Crew.Hatch=1.;
    P->Crew.DeckFeet=FVector(488.,0.,BerthGangway::LockFloorZ);
    P->Ship->SetHatch(1.); P->ApplyStationPose();
    const double Start=World->GetTimeSeconds();
    PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FSurveyFrameCheck>([this,P,PC,World,Start]()
    {
        P->TickBerthedCrew(*PC,World->GetDeltaSeconds(),true);
        const double Elapsed=World->GetTimeSeconds()-Start;
        if(P->Crew.Place!=ECrewPlace::Cabin && Elapsed<22.) return false;
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0.f));
        AddInfo(FString::Printf(TEXT("Lock deck to open hull hatch: %.1f s, feet %s, boot contact %d, deck speed %s, yaw %.1f, hatch %.2f"),
            Elapsed,*P->Crew.DeckFeet.ToCompactString(),P->Ship->BootSupported(),*P->DeckVelocity.ToString(),P->Station.ViewYaw,P->Crew.Hatch));
        TestTrue(TEXT("A suited walker crosses the uphill floor, collar and hull sill"),P->Crew.Place==ECrewPlace::Cabin);
        P->Ship->Destroy(); P->Destroy();
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayabilityFlight,"StarProject.Playability.FlightAndImpact",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FPlayabilityFlight::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    auto* PC=World?World->GetFirstPlayerController():nullptr;
    if(!TestNotNull(TEXT("Playable flight world"),PC)) return false;
    auto* P=World->SpawnActor<ASurveyPawn>();
    P->SetActorTickEnabled(false);
    P->bFirstTick=false; P->bSurveyStarted=true; P->bCheckpointEnabled=false;
    P->SetPilotControl(true);
    P->Ship->Hardware.Restore(0.,0.,false,false);
    const FVector Up=FVector(1.,.003,.002).GetSafeNormal();
    const FVector Front=FVector::VectorPlaneProject(FVector::YAxisVector,Up).GetSafeNormal();
    const FVector Ground=Up*SurveyTerrain::GroundRadius(Up,ESurveyBody::Meridian);
    const FQuat Level=FRotationMatrix::MakeFromXZ(Front,Up).ToQuat();
    auto Place=[=](double HeightM,FQuat Attitude,FVector Velocity)
    {
        P->Ship->StopFlightBody();
        P->SetActorLocationAndRotation(Ground+Up*(HeightM*100.),Attitude);
        P->Ship->SetActorTransform(P->GetActorTransform());
        P->SystemFlight.PositionM=P->GetActorLocation()*.01;
        P->SystemFlight.VelocityMS=Velocity;
        P->PilotLog.Spin=FVector::ZeroVector;
        P->VerticalSpeed=Velocity.Dot(Up);
        P->bGearContact=false;
    };
    Place(150.,FQuat(Front,FMath::DegreesToRadians(72.))*Level,Front*4.-Up*4.);
    const double Start=World->GetTimeSeconds();
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FSurveyFrameCheck>(
        [this,P,PC,World,Up,Ground,Level,Front,Place,Start,Phase=0,Since=Start,Warned=false]() mutable
    {
        const double Now=World->GetTimeSeconds();
        P->TickLocalFlight(*PC,World->GetDeltaSeconds(),P->GetActorLocation(),FVector2D::ZeroVector);
        if(Phase==0 && Now-Since>6.)
        {
            const double Height=(P->GetActorLocation()-Ground).Dot(Up)*.01;
            const double Bank=FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(P->Ship->GetActorRightVector().Dot(Up),-1.,1.)));
            AddInfo(FString::Printf(TEXT("Release at 150 m and 72 deg bank: height %.2f m, bank %.2f deg, drift %.2f m/s"),Height,Bank,P->SystemFlight.VelocityMS.Size()));
            TestTrue(TEXT("Released controls hold altitude, arrest drift and return upright"),
                FMath::Abs(Height-150.)<6. && FMath::Abs(Bank)<4. && P->SystemFlight.VelocityMS.Size()<.8);
            Place(500.,Level,FVector::ZeroVector);
            P->PilotLog.Throttle=1.; P->PilotLog.bBoost=true;
            Phase=1; Since=Now;
        }
        else if(Phase==1 && Now-Since>=12.)
        {
            const double Speed=P->SystemFlight.VelocityMS.Size();
            AddInfo(FString::Printf(TEXT("Full boost from rest at 12 s: %.0f km/h"),Speed*3.6));
            TestTrue(TEXT("Local boost leaves time to navigate the fifteen-kilometre route"),Speed>95. && Speed<205.);
            P->PilotLog.bAssistOff=true; P->PilotLog.Throttle=0.; P->PilotLog.bBoost=false;
            Place(85.,Level,-Up*250.);
            Phase=2; Since=Now;
        }
        else if(Phase==2)
        {
            Warned|=P->bGroundWarning;
            if(P->PilotLog.bPropulsionDisabled || Now-Since>4.)
            {
                TestTrue(TEXT("A 900 km/h terrain impact warns before contact"),Warned);
                TestTrue(TEXT("Chaos contact disables propulsion and offers recovery"),P->PilotLog.bPropulsionDisabled &&
                    P->CurrentPrompts(P->CurrentGuide()).Contains(ASurveyPawn::LogText(TEXT("Flight.Recover")).ToString()));
                AddInfo(FString::Printf(TEXT("Collision impulse %.1f m/s, speed after impact %.1f m/s"),P->Ship->LastImpactMS,P->SystemFlight.VelocityMS.Size()));
                TestTrue(TEXT("Collision dissipates the rebound"),P->SystemFlight.VelocityMS.Size()<30.);
                P->Profile=TEXT("SurveyTest_Impact_")+FGuid::NewGuid().ToString(EGuidFormats::Digits);
                P->bCheckpointEnabled=true;
                TestTrue(TEXT("A damaged hull is a valid checkpoint"),P->WriteCheckpoint());
                bool DamagedSave=false;
                auto* Saved=USurveyJournal::ReadNewest(P->Profile,DamagedSave);
                TestTrue(TEXT("A reload preserves the propulsion failure"),Saved && Saved->PilotLog.bPropulsionDisabled);
                UGameplayStatics::DeleteGameInSlot(P->Profile+FString::FromInt(P->SaveGeneration%2),0);
                P->Ship->Destroy(); P->Destroy();
                return true;
            }
        }
        return false;
    }));
    return true;
}
#endif
