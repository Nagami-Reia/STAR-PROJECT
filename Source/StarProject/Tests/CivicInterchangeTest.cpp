#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../CivicInterchange.h"
#include "SurveyTestUI.h"
#include "WalkThroughHall.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "InputKeyEventArgs.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCivicInterchangeTest,"StarProject.Settlement.CivicInterchange",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)

bool FCivicInterchangeTest::RunTest(const FString&)
{
    using namespace MeridianCivic;
    using EPhase=ASurveyPort::ETransferPhase;
    auto* W=GEngine->GameViewport->GetWorld();
    auto* Port=*TActorIterator<ASurveyPort>(W);
    auto* PC=W->GetFirstPlayerController();
    auto* Pawn=CastChecked<ASurveyPawn>(PC->GetPawn());
    const auto Frame=Port->GetActorTransform();
    const auto Original=Pawn->GetActorLocation();
    const double X=Port->CityStation;
    const double Base=Port->RailPoint(Port->Spans).Z-.30;
    auto World=[=](FVector P){return Frame.TransformPosition((P+FVector(X,0,0))*100.);};
    auto After=[](float Dt,TFunction<void()> Fn){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Dt));
    };
    auto Key=[=](FKey K,bool Down){
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
    };
    auto Walk=[&](double Z,std::initializer_list<FVector2D> Path){
        const FVector2D* A=Path.begin();
        for(const FVector2D* B=A+1;B!=Path.end();A=B++){
            FHitResult Hit;
            if(W->SweepSingleByChannel(Hit,World(FVector(*A,Z+1.10)),World(FVector(*B,Z+1.10)),
                Frame.GetRotation(),ECC_GameTraceChannel1,FCollisionShape::MakeCapsule(36,96))){
                AddError(FString::Printf(TEXT("Passenger lane obstructed by %s at %s"),
                    *GetNameSafe(Hit.GetComponent()),*(Frame.InverseTransformPosition(Hit.Location)*.01).ToString()));
            }
            const int Samples=FMath::CeilToInt((*A-*B).Size()/.60);
            for(int I=0;I<=Samples;++I){
                const FVector P(FMath::Lerp(*A,*B,double(I)/Samples),Z);
                if(!W->LineTraceSingleByChannel(Hit,World(P+FVector(0,0,.17)),World(P-FVector(0,0,.10)),ECC_GameTraceChannel1)){
                    AddError(TEXT("Unsupported guide at ")+P.ToString());break;
                }
            }
        }
    };
    const auto& Stops=Port->Stops();
    const int Lobby=Stops.IndexOfByPredicate([](const auto& S){return S.Label==TEXT("Civic station / lobby");});
    const int Trade=Stops.IndexOfByPredicate([](const auto& S){return S.Label==TEXT("Trade skywalk");});
    if(!TestTrue(TEXT("Express, street and trade terminals"),Lobby>=0 && Trade>=0 && Port->CivicStreetStop()>=0))return false;
    Walk(Base,{{0,-38.8},{0,81.}});
    TestEqual(TEXT("Central directory reached on foot"),Port->NearbyInteriorStop(World({0,81,Base+1.75})),Lobby);
    const double Main=Stops[Trade].Local.Z;
    AddInfo(FString::Printf(TEXT("Civic Central: MX %.2f m, L01 %.2f m, street %.2f m"),Base,Main,Stops[Port->CivicStreetStop()].Local.Z));
    for(int Bank=2;Bank<4;++Bank){
        const auto& Lift=Port->TransferLifts[Bank];
        const bool East=Bank==3;
        const double U=East?14.:-14.,H=East?1.:-1.;
        if(!TestEqual(TEXT("Concourse, market and district stops"),Lift.Stops.Num(),East?4:5))return false;
        TestEqual(TEXT("Paired doors at every stop + cabin"),Lift.Leaves.Num(),(Lift.Stops.Num()+1)*2);
        Walk(Base,{{0,-38.8},{H*2.86,-30.4},{H*2.86,42.4},{U,53.54},{U,81.}});
        Walk(Main,{{U,81.},{U,80.},{U-H*2.,78.},{H*6.,78.},{H*2.6,81.4},{H*2.6,96.},{0,144.}});
        FCollisionQueryParams Sweep;
        Sweep.AddIgnoredComponent(Lift.Cabin);
        for(auto* Leaf:Lift.Leaves)Sweep.AddIgnoredComponent(Leaf);
        FHitResult Hit;
        const double Top=Stops[Lift.Stops.Last()].Local.Z;
        if(W->SweepSingleByChannel(Hit,World({U,85,Base+1.6}),World({U,85,Top+1.6}),Frame.GetRotation(),
            ECC_GameTraceChannel1,FCollisionShape::MakeBox(FVector(234,184,146)),Sweep))
            AddError(FString::Printf(TEXT("Lift well crosses %s at %s"),*GetNameSafe(Hit.GetComponent()),
                *(Frame.InverseTransformPosition(Hit.Location)*.01).ToString()));
        const int Home=Lift.Stops[0];
        for(int J=1;J<Lift.Stops.Num();++J){
            const int Stop=Lift.Stops[J];
            const double Z=Stops[Stop].Local.Z;
            if(J>1){
                const int Line=J-2+(East?3:0);
                const FName Net(*FString::Printf(TEXT("Metro%d"),Line));
                const int Platform=Stops.IndexOfByPredicate([=](const auto& S){return S.Network==Net && S.Label==TEXT("Civic Central");});
                if(!TestTrue(TEXT("Landing serves its own rail floor"),Platform>=0 &&
                    FMath::Abs(Stops[Platform].Local.Z-Z)<.005 && Port->MetroAt(Platform)))return false;
                if(East)Walk(Z,{{14,81},{14,78},{17,75},{21,75},{23,77},{23,106},{20,109},{4,109}});
                else Walk(Z,{{-14,81},{-14,75},{-11,72},{11,72},{14,69},{14,50},{11,47},{4,47}});
                const auto* Board=Port->PlatformBoards.FindByPredicate([=](const auto& S){return S.Stop==Platform && S.StatusOnly;});
                if(!TestNotNull(TEXT("Departures face attached to actual service"),Board))return false;
                const auto* Service=Port->Services.Find(Net);
                const int Peer=Service->Destination;
                for(int Station:{Platform,Peer}){
                    Port->RequestMetro(Station);Port->RefreshPlatformBoards();
                    TestTrue(TEXT("Status follows departure and call"),Board->Text->Text.ToString().Contains(Station==Platform?TEXT("Departed"):TEXT("Approaching")));
                    Port->AdvanceMetroServices(180.);Port->RefreshPlatformBoards();
                    TestTrue(TEXT("Board updates after docking"),Board->Text->Text.ToString().Contains(Station==Platform?TEXT("Call train"):TEXT("Ready")));
                }
            }
            for(int Destination:{Stop,Home}){
                const auto Cabin=Lift.Cabin->GetComponentTransform();
                Pawn->TeleportDeveloper(Cabin.TransformPosition({0,0,175}),-Cabin.GetUnitAxis(EAxis::X));
                if(!TestTrue(TEXT("Enter a docked city lift"),Pawn->TryWalkAboard() && Pawn->LiftBank==Bank) ||
                   !TestTrue(TEXT("Select a stop on the current bank"),Pawn->StartInteriorTrip(Destination)))return false;
                const FVector Axis=Frame.GetUnitAxis(EAxis::Z);
                const double Direction=Destination==Home?-1.:1.;
                double Previous=Cabin.GetTranslation().Dot(Axis);
                bool Moved=false;
                for(int I=0;I<260 && Lift.Phase!=EPhase::Open;++I){
                    Port->AdvanceTransferLifts(.1);
                    Pawn->TickTransitDeck(*PC,.1f);
                    const auto Car=Lift.Cabin->GetComponentTransform();
                    const double Current=Car.GetTranslation().Dot(Axis);
                    if(FMath::Abs(Current-Previous)>.1)Moved=true;
                    if((Current-Previous)*Direction<-.1 || (Lift.Phase==EPhase::Travel && Lift.Door!=0.) ||
                        !Car.InverseTransformPosition(Pawn->GetActorLocation()).Equals({0,0,175.},.2)){
                        AddError(TEXT("Non-vertical ride, premature release or cabin drift"));return false;
                    }
                    Previous=Current;
                }
                TestTrue(TEXT("Settles level with the actual landing"),Moved && Lift.Here==Destination &&
                    Lift.Phase==EPhase::Open && Lift.Cabin->GetComponentTransform().Equals(Port->LiftLanding(Destination)*Frame,.1));
                Pawn->CancelTransit();
            }
            AddInfo(TEXT("Lift ride, return and pedestrian access: ")+Stops[Stop].Label);
        }
    }
    auto* Old=PC->GetViewTarget();
    const bool Show=PC->GetHUD()->bShowHUD;
    auto* Cam=W->SpawnActor<ACameraActor>();
    Cam->GetCameraComponent()->SetFieldOfView(81.f);
    Cam->GetCameraComponent()->bConstrainAspectRatio=false;
    FString Dir;FParse::Value(FCommandLine::Get(),TEXT("CivicViews="),Dir);
    auto Shot=[&](FString Name,double Elevation,FVector Eye,FVector Aim){
        if(Dir.IsEmpty())return;
        After(.1f,[=]{
            const FVector Offset(0,0,Elevation);
            const FVector At=World(Eye+Offset);
            Cam->SetActorLocationAndRotation(At,FRotationMatrix::MakeFromXZ(World(Aim+Offset)-At,Frame.GetUnitAxis(EAxis::Z)).ToQuat());
            PC->SetViewTarget(Cam);PC->GetHUD()->bShowHUD=false;
        });
        After(.83f,[=]{FScreenshotRequest::RequestScreenshot(Dir/(Name+TEXT(".png")),false,false);});
    };
    Shot(TEXT("01-arrivals"),Base,{0,24.,1.75},{0,86.,6.44});
    Shot(TEXT("02-crossing"),Base,{0,48.,1.75},{0,85.,5.05});
    Shot(TEXT("03-west"),Base,{-8.,63.,1.75},{-17.,83.,4.9});
    Shot(TEXT("04-east"),Base,{17.,68.,1.75},{20.,84.,4.25});
    Shot(TEXT("05-express"),Base,{0,20.,1.75},{0,-39.,5.18});
    Shot(TEXT("06-route-board"),Base,{-25.5,69.,1.75},{-25.5,79.6,3.8});
    Shot(TEXT("07-lounge"),Base,{30.,-8.,1.75},{22.,44.,3.3});
    Shot(TEXT("08-facade"),Base,{85.,-128.,50.},{0.,5.,9.});
    Shot(TEXT("09-skywalk"),Main,{-3.,57.,1.75},{0.,98.,4.2});
    const double West=Stops[Port->TransferLifts[2].Stops[2]].Local.Z;
    const double East=Stops[Port->TransferLifts[3].Stops[2]].Local.Z;
    Shot(TEXT("10-west-platform"),West,{27.,47.,1.75},{2.,47.,3.18});
    Shot(TEXT("11-west-lift"),West,{-5.,55.,1.75},{-14.,82.,4.1});
    Shot(TEXT("12-east-platform"),East,{24.,96.,1.75},{4.,109.,3.6});
    Shot(TEXT("13-directory"),Base,{0,68.,1.75},{0,85.,5.15});
    Shot(TEXT("14-mx-platform"),Base,{0.,-38.,1.75},{0,24.,5.68});
    Shot(TEXT("15-street"),Stops[Port->CivicStreetStop()].Local.Z,{0,147.,1.75},{0,128.,4.35});
    Shot(TEXT("16-long-hall"),Base,{0,15.,1.75},{0,86.,6.43});
    Shot(TEXT("17-main-axis"),Base,{0,29.,1.75},{0,86.,6.25});
    After(.18f,[=]{
        PC->SetViewTarget(Old);PC->GetHUD()->bShowHUD=Show;
        Pawn->TeleportDeveloper(Port->StopEye(Lobby),Frame.GetUnitAxis(EAxis::Y));
        Key(EKeys::F,true);
    });
    After(.34f,[=]{
        Key(EKeys::F,false);
        if(!Dir.IsEmpty())FScreenshotRequest::RequestScreenshot(Dir/TEXT("18-all-floors.png"),true,false);
    });
    After(.36f,[=,this]{
        if(!TestTrue(TEXT("Central all-floor directory is usable"),Pawn->NavigationPanel.IsValid()))return;
        auto Screen=Pawn->NavigationPanel.ToSharedRef();
        for(int Line=0;Line<5;++Line)
            TestTrue(TEXT("Named service in public directory"),SurveyTestUI::FindButton(Screen,Port->LineTitle(Line)).IsValid());
        TestTrue(TEXT("Street exit in public directory"),SurveyTestUI::FindButton(Screen,TEXT("Civic street entrance")).IsValid());
        auto Button=SurveyTestUI::FindButton(Screen,TEXT("Trade skywalk"));
        if(Button)Button->SimulateClick();
        TestTrue(TEXT("Market shortcut starts"),!Pawn->NavigationPanel && Pawn->TravelTarget==Trade);
        if(Pawn->NavigationPanel)Pawn->CloseNavigation();
        Pawn->AdvanceInteriorTrip(2.1f);
        TestTrue(TEXT("Market shortcut arrives on the bridge level"),Pawn->GetActorLocation().Equals(Port->StopEye(Trade),5.));
    });
    // Drive input through the open MX doors of each bank, select the first
    // rail landing in its real Slate panel and walk off after it has docked.
    for(int Bank=2;Bank<=3;++Bank){
        auto* Lift=&Port->TransferLifts[Bank];
        const int Home=Lift->Stops[0],Target=Lift->Stops[2];
        After(.20f,[=]{
            PC->SetViewTarget(Old);PC->GetHUD()->bShowHUD=Show;
            Pawn->TeleportDeveloper(Port->StopEye(Home),Frame.GetUnitAxis(EAxis::Y));Key(EKeys::W,true);
        });
        auto Wait=[=,this](bool Enter){
            auto Start=MakeShared<double>(0.);
            FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>([=,this]{
                if(*Start==0.)*Start=FPlatformTime::Seconds();
                const bool Done=Enter?(Pawn->LiftBank==Bank && Pawn->DeckEye.X< -4.):
                    (Pawn->LiftBank==INDEX_NONE && Port->NearbyInteriorStop(Pawn->GetActorLocation())==Target);
                if(!Done && FPlatformTime::Seconds()-*Start<4.)return false;
                Key(Enter?EKeys::W:EKeys::S,false);
                if(!Done)AddError(FString::Printf(TEXT("Lift %d walk %s at %s"),Bank,Enter?TEXT("in"):TEXT("out"),
                    *Lift->Cabin->GetComponentTransform().InverseTransformPosition(Pawn->GetActorLocation()).ToString()));
                return true;
            }));
        };
        Wait(true);
        After(.14f,[=]{Key(EKeys::F,true);});
        After(.26f,[=]{
            Key(EKeys::F,false);
            if(!Dir.IsEmpty())FScreenshotRequest::RequestScreenshot(Dir/(Bank==2?TEXT("19-west-panel.png"):TEXT("20-east-panel.png")),true,false);
        });
        After(.34f,[=,this]{
            if(!TestTrue(TEXT("Physical lift directory opens"),Pawn->NavigationPanel.IsValid()))return;
            auto Button=SurveyTestUI::FindButton(Pawn->NavigationPanel.ToSharedRef(),TEXT("3      L0"));
            if(Button)Button->SimulateClick();
            TestTrue(TEXT("Menu dispatches to assigned rail level"),!Pawn->NavigationPanel && Lift->Target==Target);
            if(Pawn->NavigationPanel)Pawn->CloseNavigation();
            for(int I=0;I<150 && Lift->Phase!=EPhase::Open;++I)Port->AdvanceTransferLifts(.2);
            TestTrue(TEXT("Car arrives at the selected platform"),Lift->Here==Target && Lift->Door==1.);
            Key(EKeys::S,true);
        });
        Wait(false);
        // Follow the real painted route on each type of floor, with only
        // movement keys, from the lift threshold to within boarding range.
        const double Z=Stops[Target].Local.Z;
        FVector2D Previous(Bank==2?-14.:14.,81.);
        auto Leg=[&](FVector2D End){
            const FVector Along=Frame.TransformVectorNoScale(FVector(End-Previous,0).GetSafeNormal());
            FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWalkThroughHall>(
                Pawn,World(FVector(End,Z+1.75)),Along,this));
            Previous=End;
        };
        if(Bank==2){Leg({-14.,72.});Leg({14.,72.});Leg({14.,47.});Leg({4.,47.});}
        else {Leg({14.,75.});Leg({23.,75.});Leg({23.,109.});Leg({4.,109.});}
        After(.15f,[=,this]{
            TestTrue(TEXT("Passenger can leave the lift"),Pawn->LiftBank==INDEX_NONE);
            const int Gate=Port->NearbyInteriorStop(Pawn->GetActorLocation());
            TestTrue(TEXT("Walked from the lift to the W1 or E1 boarding point"),
                Gate>=0 && Port->Stops()[Gate].Network==FName(Bank==2?"Metro0":"Metro3") && Port->MetroAt(Gate));
            Pawn->TeleportDeveloper(Port->StopEye(Home),Frame.GetUnitAxis(EAxis::Y));
            Key(EKeys::F,true);
        });
        After(.17f,[=,this]{
            Key(EKeys::F,false);
            TestTrue(TEXT("F at the ground call plate summons a car"),Lift->Target==Home && Lift->Phase!=EPhase::Open);
            for(int I=0;I<150 && Lift->Phase!=EPhase::Open;++I)Port->AdvanceTransferLifts(.2);
            TestTrue(TEXT("Summoned lift opens at MX"),Lift->Here==Home && Lift->Door==1.);
        });
    }
    After(.15f,[=]{Pawn->TeleportDeveloper(Original);PC->SetViewTarget(Old);PC->GetHUD()->bShowHUD=Show;Cam->Destroy();});
    return true;
}
#endif
