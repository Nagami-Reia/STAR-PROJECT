#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "SurveyTestUI.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "InputKeyEventArgs.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAirportTransferTest,"StarProject.Settlement.AirportTransfer",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)

bool FAirportTransferTest::RunTest(const FString&)
{
    using EPhase=ASurveyPort::ETransferPhase;
    auto* W=GEngine->GameViewport->GetWorld();
    auto* Port=*TActorIterator<ASurveyPort>(W);
    auto* PC=W->GetFirstPlayerController();
    auto* Pawn=CastChecked<ASurveyPawn>(PC->GetPawn());
    const auto Frame=Port->GetActorTransform();
    const FVector Original=Pawn->GetActorLocation();
    const FVector Datum=Port->RailPoint(0)-FVector(0,0,.30);
    const bool Show=PC->GetHUD()->bShowHUD;
    auto* Old=PC->GetViewTarget();
    auto* Cam=W->SpawnActor<ACameraActor>();
    Cam->GetCameraComponent()->SetFieldOfView(81.f);
    Cam->GetCameraComponent()->bConstrainAspectRatio=false;
    FString Dir;FParse::Value(FCommandLine::Get(),TEXT("AirportViews="),Dir);
    auto World=[Frame](FVector P){return Frame.TransformPosition(P*100.);};
    auto After=[](float Dt,TFunction<void()> Fn){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Dt));
    };
    auto Key=[PC](FKey K,bool Down){
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
    };
    auto Shot=[&](FString Name,FVector Eye,FVector Aim){
        if(Dir.IsEmpty())return;
        After(.12f,[=]{
            PC->SetViewTarget(Cam);PC->GetHUD()->bShowHUD=false;
            Cam->SetActorLocationAndRotation(World(Eye),FRotationMatrix::MakeFromXZ(
                World(Aim)-World(Eye),Frame.GetUnitAxis(EAxis::Z)).ToQuat());
        });
        After(.82f,[=]{FScreenshotRequest::RequestScreenshot(Dir/(Name+TEXT(".png")),false,false);});
    };
    for(int Wing=0;Wing<2;++Wing){
        auto& Lift=Port->TransferLifts[Wing];
        if(!TestEqual(TEXT("Seven physical landings per bank"),Lift.Stops.Num(),7))return false;
        TestEqual(TEXT("Independent sliding leaves at car and landings"),Lift.Leaves.Num(),16);
        for(int Stop:Lift.Stops){
            const FTransform Door=Port->LiftLanding(Stop)*Frame;
            FHitResult Hit;
            const bool Closed=W->LineTraceSingleByChannel(Hit,Door.TransformPosition({330,22,151}),
                Door.TransformPosition({155,22,151}),ECC_GameTraceChannel1);
            TestEqual(Port->Stops()[Stop].Label+TEXT(" landing gate"),Closed,Stop!=Lift.Here);
        }
        const int Target=Lift.Stops[1];
        const FTransform Cabin=Lift.Cabin->GetComponentTransform();
        Pawn->TeleportDeveloper(Cabin.TransformPosition({192,0,175}));
        Port->RequestTransferLift(Target);Port->AdvanceTransferLifts(.3);Port->AdvanceTransferLifts(.5);
        TestTrue(TEXT("Obstructed lift reopens without departure"),Lift.Here==Lift.Stops[0] &&
            Lift.Phase==EPhase::Open && Lift.Door==1. && Lift.Target==Lift.Here);
    }
    Pawn->TeleportDeveloper(Original);
    for(int I=0;I<12;++I){
        const FVector Pad=Port->PadPosition(I);
        FHitResult Hit;
        TestTrue(FString::Printf(TEXT("Unobstructed vertical approach %02d"),I+1),
            W->LineTraceSingleByChannel(Hit,Pad+Port->GetActorUpVector()*30000.,Pad-Port->GetActorUpVector()*40.,ECC_GameTraceChannel1) &&
            FVector::Dist(Hit.ImpactPoint,Pad)<2.);
    }
    Shot(TEXT("01-terminal"),Datum+FVector(88,-108,61),Datum+FVector(0,43,9));
    Shot(TEXT("02-arrivals"),Datum+FVector(-1,25,1.75),Datum+FVector(0,72,5.9));
    Shot(TEXT("03-banks"),Datum+FVector(0,55,1.75),Datum+FVector(0,83,4.1));
    Shot(TEXT("04-west"),Datum+FVector(-10.,73.,1.75),Datum+FVector(-12,83,2.75));
    const FVector Pad=Frame.InverseTransformPosition(Port->PadPosition(0))*.01;
    Shot(TEXT("05-hangar"),Pad+FVector(0,40.,1.75),Pad+FVector(0,58.,2.6));
    Shot(TEXT("06-platform"),Datum+FVector(0,39,1.75),Datum+FVector(0,8.,3.3));
    Shot(TEXT("07-airside"),Datum+FVector(116,-167,229),Datum+FVector(0,124,0));
    for(int Wing=0;Wing<2;++Wing){
        auto* Lift=&Port->TransferLifts[Wing];
        const int Target=Lift->Stops[Wing?6:1],Home=Lift->Stops[0];
        const FTransform Landing=Port->LiftLanding(Target)*Frame;
        After(.2f,[=,this]{
            PC->SetViewTarget(Old);PC->GetHUD()->bShowHUD=Show;
            Pawn->TeleportDeveloper(Port->StopEye(Target),-Landing.GetUnitAxis(EAxis::X));
            TestTrue(TEXT("Call plate offers F"),Pawn->TransitHint().Contains(TEXT("Call lift")));
            Key(EKeys::F,true);
        });
        After(.18f,[=,this]{
            Key(EKeys::F,false);
            TestTrue(TEXT("F summons the empty car"),Lift->Target==Target && Lift->Phase!=EPhase::Open);
            for(int Step=0;Step<120 && Lift->Phase!=EPhase::Open;++Step)Port->AdvanceTransferLifts(.2);
            TestTrue(TEXT("Called car docks with doors open"),Lift->Here==Target && Lift->Door==1.);
            Key(EKeys::W,true);
        });
        auto Walk=[=,this](bool Enter){
            auto Time=MakeShared<double>(0.);
            FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>([=,this]{
                if(*Time==0.)*Time=FPlatformTime::Seconds();
                const bool Done=Enter?(Pawn->LiftBank==Wing && Pawn->DeckEye.X< -6.):
                    (Pawn->LiftBank==INDEX_NONE && Port->NearbyInteriorStop(Pawn->GetActorLocation())==Home);
                if(!Done && FPlatformTime::Seconds()-*Time<4.)return false;
                Key(Enter?EKeys::W:EKeys::S,false);
                if(!Done)AddError(FString::Printf(TEXT("Walking %s failed at %s"),Enter?TEXT("in"):TEXT("out"),
                    *Lift->Cabin->GetComponentTransform().InverseTransformPosition(Pawn->GetActorLocation()).ToString()));
                return true;
            }));
        };
        Walk(true);
        After(.16f,[=,this]{
            TestTrue(TEXT("Walk into a real car and approach the control panel"),Pawn->LiftBank==Wing &&
                Pawn->TransitHint().Contains(TEXT("Select destination")));
            if(!Dir.IsEmpty())FScreenshotRequest::RequestScreenshot(Dir/(Wing?TEXT("09-car-east.png"):TEXT("08-car-west.png")),false,false);
            Key(EKeys::F,true);
        });
        After(.28f,[=,this]{
            Key(EKeys::F,false);
            if(!TestTrue(TEXT("F opens transfer directory"),Pawn->NavigationPanel.IsValid()))return;
            auto Button=SurveyTestUI::FindButton(Pawn->NavigationPanel.ToSharedRef(),TEXT("1      Terminal"));
            if(Button)Button->SimulateClick();
            TestTrue(TEXT("Cabin menu dispatches to terminal"),!Pawn->NavigationPanel && Lift->Target==Home);
            if(Pawn->NavigationPanel)Pawn->CloseNavigation();
            for(int I=0;I<10;++I)Port->AdvanceTransferLifts(.2);
            TestTrue(TEXT("Doors close before transfer"),Lift->Phase==EPhase::Travel && Lift->Door==0.);
            Key(EKeys::S,true);
        });
        After(1.12f,[=,this]{
            TestTrue(TEXT("Passenger walks but cannot exit a moving car"),Pawn->LiftBank==Wing && Pawn->DeckEye.X<=152. &&
                Pawn->DeckEye.X>65. && Lift->Phase==EPhase::Travel);
            TestTrue(TEXT("In-flight save uses the destination landing"),Pawn->TransitSavePosition().Equals(Port->StopEye(Home),.1));
            if(Pawn->bCheckpointEnabled)TestTrue(TEXT("Save during a lift crossing"),Pawn->WriteCheckpoint());
            for(int I=0;I<120 && Lift->Phase!=EPhase::Open;++I)Port->AdvanceTransferLifts(.2);
            TestTrue(TEXT("Aligned and open at terminal"),Lift->Here==Home &&
                Lift->Cabin->GetComponentTransform().Equals(Port->LiftLanding(Home)*Frame,.1));
        });
        Walk(false);
        After(.15f,[=,this]{
            if(Pawn->bCheckpointEnabled){
                Pawn->TeleportDeveloper(Original);
                TestTrue(TEXT("Reload onto supported landing, not suspended in shaft"),Pawn->ContinueCheckpoint() &&
                    Pawn->LiftBank==INDEX_NONE && FVector::Dist(Pawn->GetActorLocation(),Port->StopEye(Home))<20.);
            }
        });
    }
    After(.14f,[=]{Pawn->TeleportDeveloper(Original);PC->SetViewTarget(Old);PC->GetHUD()->bShowHUD=Show;Cam->Destroy();});
    return true;
}
#endif
