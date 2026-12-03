#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "CrewTestDrive.h"
#include "../SurveyPort.h"
#include "../SurveyScene.h"
#include "../SurveyTerrain.h"
#include "Camera/CameraActor.h"
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/HUD.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMeridianPort,"StarProject.Settlement.MeridianPort",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FMeridianPort::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport->GetWorld();
    TActorIterator<ASurveyPort> It(World);
    if(!TestTrue(TEXT("Port saved in the default map"),bool(It))) return false;
    auto* Port=*It;
    auto* Carriage=Cast<UStaticMeshComponent>(Port->GetDefaultSubobjectByName(TEXT("PassengerCarriage")));
    if(!TestTrue(TEXT("The express carriage has its imported mesh"),Carriage && Carriage->GetStaticMesh())) return false;
    int32 Underframes=0;
    TInlineComponentArray<UStaticMeshComponent*> Meshes(Port);
    for(const auto* Mesh:Meshes)
        if(Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetFName()==TEXT("ExpressUnderframe"))
        {
            ++Underframes;
            TestTrue(TEXT("The underframe travels with the train at the carriage origin"),
                Mesh->GetAttachParent()==Carriage->GetAttachParent() && Mesh->GetRelativeLocation().IsNearlyZero());
        }
    TestEqual(TEXT("One complete express underframe"),Underframes,1);
    const auto Local=[Port](double X,double Y,double Z){return Port->GetActorTransform().TransformPosition(FVector(X,Y,Z)*100.);};
    FCollisionQueryParams FixedStructures(SCENE_QUERY_STAT(PortStructureSurvey));
    for(TActorIterator<ASurveyShip> Ship(World);Ship;++Ship) FixedStructures.AddIgnoredActor(*Ship);
    auto Trace=[&](double X,double Y,double Top,double Bottom,FHitResult& H){
        return World->LineTraceSingleByChannel(H,Local(X,Y,Top),Local(X,Y,Bottom),ECC_GameTraceChannel1,FixedStructures) && H.GetActor()==Port;
    };
    for(double Y:{-62.,0.,62.})
    {
        FHitResult Hit;
        const bool OnPort=Trace(0,Y,200,-1,Hit);
        if(!OnPort || FVector::Dist(Hit.ImpactPoint,Local(0,Y,.33))>=2.)
        {
            AddError(FString::Printf(TEXT("Light stand %.0f hit %s/%s at local %s, port %s"),Y,*GetNameSafe(Hit.GetActor()),*GetNameSafe(Hit.GetComponent()),
                *Port->GetActorTransform().InverseTransformPosition(Hit.ImpactPoint).ToString(),*Port->GetActorTransform().ToString()));
            return false;
        }
    }
    auto Ground=[&](double X,double Y){
        const FVector N=Local(X,Y,0.).GetSafeNormal();
        return (N.X*SurveyTerrain::GroundRadius(N)-SurveyTerrain::MeanRadius)/100.;
    };
    for(int S:{-1,1})for(int Wing=0;Wing<2;++Wing)for(int J:{-1,1})for(int K:{-1,1})
    {
        double X=-145.-317.*Wing+J*69.,Y=S*202.+K*58.;
        FHitResult Hit;
        if(!TestTrue(TEXT("Heavy pad unobstructed and above terrain"),Trace(X,Y,240.,Ground(X,Y)-3.,Hit)
            && Hit.GetComponent()->GetFName()==FName(TEXT("Asphalt")))) return false;
    }
    // Count real, disjoint paved parcels only when they contain roof geometry.
    TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*> Layers(Port);
    UHierarchicalInstancedStaticMeshComponent* Decks=nullptr;
    TSet<FIntPoint> Built;
    for(auto* L:Layers)
    {
        if(L->GetFName()==FName(TEXT("BlockDeck"))) Decks=L;
        if(L->GetFName()!=FName(TEXT("Glass")) && L->GetFName()!=FName(TEXT("Drum"))) continue;
        for(int I=0;I<L->GetInstanceCount();++I)
        {
            FTransform T; L->GetInstanceTransform(I,T);
            const FVector P=T.GetLocation()/100.;
            Built.Add(FIntPoint(FMath::RoundToInt((P.X-Port->CityStation)/200.),FMath::RoundToInt(P.Y/200.)));
        }
    }
    if(!TestNotNull(TEXT("Authored developed parcels"),Decks)) return false;
    double Area=0.,First=1.e9;
    TSet<FIntPoint> Seen;
    for(int I=0;I<Decks->GetInstanceCount();++I)
    {
        FTransform T; Decks->GetInstanceTransform(I,T);
        const FVector P=T.GetLocation()/100., Size=T.GetScale3D();
        const FIntPoint Cell(FMath::RoundToInt((P.X-Port->CityStation)/200.),FMath::RoundToInt(P.Y/200.));
        if(!Built.Contains(Cell)||Seen.Contains(Cell)||Size.X>200.||Size.Y>200.){AddError(TEXT("Empty or overlapping parcel"));return false;}
        Seen.Add(Cell);
        Area+=Size.X*Size.Y*FMath::Abs(T.GetRotation().GetUpVector().Z)/1.e6;
        First=FMath::Min(First,P.X-Size.X*.5);
    }
    AddInfo(FString::Printf(TEXT("%d individually developed city parcels, %.3f km2, terminal-to-western-edge %.3f km"),Seen.Num(),Area,(First-101.)/1000.));
    TestTrue(TEXT("Developed city alone exceeds 45 square kilometres"),Area>45.);
    TestTrue(TEXT("Airport is approximately 10 km outside city"),First-101.>9000. && First-101.<11000.);
    FHitResult Crown;
    const double Civic=Ground(Port->CityStation,78.);
    TestTrue(TEXT("Headquarters crowns the civic commons"),Trace(Port->CityStation,78.,Civic+550.,Civic,Crown)
        && FVector::Dist(Crown.ImpactPoint,Local(Port->CityStation,78.,Civic+437.))<4.);
    double RouteLength=0.;
    for(int I=0;I<Port->Spans;++I)
    {
        const FVector A=Port->RailPoint(I),B=Port->RailPoint(I+1);
        RouteLength+=(B-A).Size();
        for(double T:{.01,.5,.99})
        {
            const FVector P=FMath::Lerp(A,B,T);
            FHitResult Rail;
            if(!Trace(P.X,P.Y,P.Z+5.,P.Z-4.,Rail) || Rail.GetComponent()->GetFName()!=FName(TEXT("Alloy")) ||
                FVector::Dist(Rail.ImpactPoint,Local(P.X,P.Y,P.Z))>12.)
            { AddError(FString::Printf(TEXT("Missing, buried or obstructed guideway at span %d"),I));return false; }
        }
    }
    AddInfo(FString::Printf(TEXT("Verified continuous guideway %.3f km"),RouteLength/1000.));
    auto* PC=World->GetFirstPlayerController();
    auto* Pawn=CastChecked<ASurveyPawn>(PC->GetPawn());
    const FVector Original=Pawn->GetActorLocation();
    // Each port visit starts on its own apron, independent of where a preceding flight landed.
    auto* Arrival=NewObject<USurveyJournal>();
    Arrival->Version=USurveyJournal::CurrentVersion;
    Arrival->Pilot=FSurveyFix::At(Local(1.85,-5.25,2.08));
    Arrival->Vessel=FSurveyFix::At(Local(7.75,0.,2.53));
    Arrival->ShipForward=Port->GetActorForwardVector();
    Arrival->Forward=Arrival->ShipForward;
    Arrival->bTrainRecorded=true;
    Arrival->TrainProgress=1.;
    if(!TestTrue(TEXT("Entered the Meridian port from its apron"),Pawn->RestoreCheckpoint(Arrival))) return false;
    auto Key=[=](FKey K,bool Down){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));};
    auto After=[](float Time,TFunction<void()> Action){FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Time));};
    auto Until=[](TFunction<bool()> Condition,float Timeout){FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FUntilCommand>(MoveTemp(Condition),Timeout));};
    FCrewTestDrive::Queue(*this,Pawn,true);
    auto LandAt=[=,this](const FVector Approach,const TCHAR* Pad)
    {
        After(.1f,[=,this]{
            TestTrue(TEXT("Took the pilot seat for port approach"),Pawn->IsFlying());
            Pawn->SetActorLocationAndRotation(Approach,Port->GetActorRotation());
            Pawn->Ship->SetActorRotation(Port->GetActorRotation());
            if(!Pawn->Ship->Hardware.bGearDown) Key(EKeys::G,true);
            Key(EKeys::LeftAlt,true);
            Key(EKeys::LeftControl,true);
        });
        After(.12f,[=]{Key(EKeys::G,false);});
        const auto RestStart=MakeShared<double>(-1.);
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FUntilCommand>([=]{
            if(!Pawn->Ship->GearSupported() || Pawn->HullClearanceM()>.15 || Pawn->GetSystemFlight().VelocityMS.Size()>.55)
            {
                *RestStart=-1.;
                return false;
            }
            const double Now=World->GetTimeSeconds();
            if(*RestStart<0.) *RestStart=Now;
            return Now-*RestStart>=.24;
        },[=,this]{
            AddError(FString::Printf(TEXT("%s failed to settle: clearance %.3f m, speed %.2f m/s, supported %d"),
                Pad,Pawn->HullClearanceM(),Pawn->GetSystemFlight().VelocityMS.Size(),Pawn->Ship->GearSupported()));
            return true;
        },22.f));
        After(.04f,[=,this]{
            Key(EKeys::LeftControl,false);
            Key(EKeys::LeftAlt,false);
            AddInfo(FString::Printf(TEXT("%s touchdown: clearance %.3f m, speed %.2f m/s, gear %.3f, supported %d"),
                Pad,Pawn->HullClearanceM(),Pawn->GetSystemFlight().VelocityMS.Size(),Pawn->Ship->Hardware.Gear,Pawn->Ship->GearSupported()));
        });
    };
    LandAt(Local(0.,62.,18.),TEXT("North pad"));
    FCrewTestDrive::Queue(*this,Pawn,false);
    After(.15,[=,this]{TestFalse(TEXT("Step out onto north pad"),Pawn->IsFlying());});
    FCrewTestDrive::Queue(*this,Pawn,true);
    const auto LiftStart=MakeShared<double>();
    After(.08f,[=]{*LiftStart=World->GetTimeSeconds();Key(EKeys::SpaceBar,true);});
    Until([=]{return Pawn->Ship->Hardware.Stair<.06 && Pawn->HullClearanceM()>=3.;},8.f);
    After(.01f,[=,this]{
        const bool Held=PC->IsInputKeyDown(EKeys::SpaceBar);
        Key(EKeys::SpaceBar,false);
        const double Clearance=Pawn->HullClearanceM();
        AddInfo(FString::Printf(TEXT("North pad lift: %.2f m AGL after %.2f simulation seconds, stair %.3f, lift exhaust %.3f, key held %d"),
            Clearance,World->GetTimeSeconds()-*LiftStart,Pawn->Ship->Hardware.Stair,Pawn->Ship->Hardware.LiftExhaust,Held));
        TestTrue(TEXT("Lift from the port after the stairs retract"),Held && Pawn->IsFlying() && Pawn->Ship->Hardware.Stair<.06 && Clearance>=3.);
    });
    LandAt(Local(7.75,0.,5.3),TEXT("Main apron"));
    FCrewTestDrive::Queue(*this,Pawn,false);
    auto AtDoor=[=]{
        Pawn->Ship->StopWalking();
        Pawn->SetActorLocation(Port->CarFrame().TransformPosition(FVector(0.,166.,313.)));
        Pawn->Heading=-Port->CarFrame().GetUnitAxis(EAxis::Y);
        Key(EKeys::F,true);
    };
    After(.2f,AtDoor);
    After(.16f,[=,this]{
        Key(EKeys::F,false);
        const double Y=Port->CarFrame().InverseTransformPosition(Pawn->GetActorLocation()).Y;
        TestTrue(TEXT("Passenger steps over the sill before departure"),!Port->IsMoving() && Y>150. && Y<=166.);
    });
    Until([=]{return Pawn->IsOnExpress();},4.f);
    After(.01f,[=,this]{
        TestTrue(TEXT("Board express at the centre door"),Pawn->IsOnExpress());
        const double Before=Port->TripProgress(),Epoch=World->GetSubsystem<USurveyScene>()->Seconds;
        Pawn->AdvanceSurveyClock(90.);
        TestTrue(TEXT("Passenger service and the heliocentric clock advance by the same ninety seconds"),
            FMath::Abs((Port->TripProgress()-Before)*ASurveyPort::TripSeconds-90.)<1.e-6 &&
            FMath::Abs(World->GetSubsystem<USurveyScene>()->Seconds-Epoch-90.)<1.e-6);
    });
    Until([=]{return Pawn->IsOnExpress() && FVector::Dist(Pawn->GetActorLocation(),Port->StationExit(false))>80000.;},8.f);
    After(.01f,[=,this]{
        TestTrue(TEXT("Passenger travels along the guideway"),Pawn->IsOnExpress() && FVector::Dist(Pawn->GetActorLocation(),Port->StationExit(false))>80000.);
        const FVector Expected=Port->CarFrame().TransformPosition(Pawn->Crew.DeckFeet+FVector::UpVector*175.);
        TestTrue(TEXT("Standing passenger follows the carriage deck"),FVector::Dist(Pawn->GetActorLocation(),Expected)<100.);
        Key(EKeys::Enter,true);
    });
    auto LeaveTrain=[=,this](int Station,const TCHAR* Destination)
    {
        const auto ExitStart=MakeShared<double>();
        Until([=]{return Pawn->IsOnExpress() && !Port->IsMoving();},5.f);
        After(.01f,[=,this]{
            Key(EKeys::Enter,false);
            TestTrue(TEXT("Arrival leaves control with the passenger"),Pawn->IsOnExpress() && !Port->IsMoving());
            *ExitStart=World->GetTimeSeconds();
            Pawn->Heading=Port->CarFrame().GetUnitAxis(EAxis::Y);
            Key(EKeys::W,true);
        });
        Until([=]{return !Pawn->IsOnExpress() && Port->NearbyStation(Pawn->GetActorLocation())==Station;},6.f);
        After(.01f,[=,this]{
            const bool Held=PC->IsInputKeyDown(EKeys::W);
            Key(EKeys::W,false);
            const int Stop=Port->NearbyStation(Pawn->GetActorLocation());
            const FVector Position=Port->CarFrame().InverseTransformPosition(Pawn->GetActorLocation());
            AddInfo(FString::Printf(TEXT("%s exit: carriage Y %.2f cm, %.2f simulation seconds, riding %d, stop %d, forward held %d"),
                Destination,Position.Y,World->GetTimeSeconds()-*ExitStart,Pawn->IsOnExpress(),Stop,Held));
            TestTrue(FString::Printf(TEXT("Walk onto the %s platform"),Destination),Held && !Pawn->IsOnExpress() && Stop==Station);
        });
    };
    LeaveTrain(1,TEXT("Civic Commons"));
    After(.16f,AtDoor);
    After(.23f,[=]{Key(EKeys::F,false);});
    Until([=]{return Pawn->IsOnExpress();},4.f);
    After(.01f,[=,this]{TestTrue(TEXT("Board return service"),Pawn->IsOnExpress());Key(EKeys::Enter,true);});
    LeaveTrain(0,TEXT("Airport"));
    After(.01f,[=]{
        Pawn->SetActorLocation(Original);
    });
    auto* Camera=World->SpawnActor<ACameraActor>();
    auto Frame=[=](FVector Eye,FVector Aim){
        Camera->SetActorLocationAndRotation(Eye,FRotationMatrix::MakeFromXZ(Aim-Eye,FVector::XAxisVector).Rotator());
        PC->SetViewTarget(Camera);PC->GetHUD()->bShowHUD=false;
    };
    AActor* Previous=PC->GetViewTarget();
    const bool HUD=PC->GetHUD()->bShowHUD;
    After(.2,[=]{Frame(Local(10400,-4400,3080),Local(15100,0,40));});
    After(.8,[]{FScreenshotRequest::RequestScreenshot(TEXT("MeridianOverview.png"),false,false);});
    After(.2,[=]{Frame(Local(14600,-800,170),Local(15000,80,155));});
    After(.8,[]{FScreenshotRequest::RequestScreenshot(TEXT("MeridianOutskirts.png"),false,false);});
    After(.2,[=]{Frame(Local(540,-610,425),Local(-230,0,0));});
    After(.8,[]{FScreenshotRequest::RequestScreenshot(TEXT("MeridianArrivals.png"),false,false);});
    After(.2,[=]{Frame(Local(1200,-290,112),Local(5200,-650,35));});
    After(.8,[]{FScreenshotRequest::RequestScreenshot(TEXT("MeridianBoulevard.png"),false,false);});
    After(.2,[=]{PC->SetViewTarget(Previous);PC->GetHUD()->bShowHUD=HUD;Camera->Destroy();});
    return true;
}
#endif
