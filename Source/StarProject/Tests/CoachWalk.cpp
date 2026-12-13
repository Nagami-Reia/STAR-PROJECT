#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoachWalkTest,"StarProject.Settlement.CoachWalk",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)

bool FCoachWalkTest::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport->GetWorld();
    auto* Port=*TActorIterator<ASurveyPort>(World);
    auto* PC=World->GetFirstPlayerController();
    auto* Pawn=CastChecked<ASurveyPawn>(PC->GetPawn());
    const FVector Original=Pawn->GetActorLocation();
    const float Rate=Port->CustomTimeDilation;
    FString Dir;FParse::Value(FCommandLine::Get(),TEXT("CoachViews="),Dir);
    auto After=[](float Sec,TFunction<void()> Fn){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Sec));
    };
    auto Key=[PC](FKey K,bool Down){
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
    };
    int Express=0,District=0;
    TInlineComponentArray<UStaticMeshComponent*> Meshes(Port);
    for(auto* M:Meshes){
        const FString Name=GetNameSafe(M->GetStaticMesh());
        if(Name==TEXT("SM_ExpressCoach"))++Express;
        if(Name==TEXT("SM_DistrictCoach"))++District;
    }
    TestEqual(TEXT("Existing express model"),Express,1);
    TestEqual(TEXT("Original five district models"),District,5);
    for(int Line=-1;Line<5;++Line){
        const bool MX=Line<0;
        const FName Net(*FString::Printf(TEXT("Metro%d"),Line));
        int From=INDEX_NONE,To=INDEX_NONE;
        if(!MX){
            for(int I=0;I<Port->Stops().Num();++I)if(Port->Stops()[I].Network==Net){
                if(Port->MetroAt(I))From=I;else To=I;
            }
            if(!TestTrue(TEXT("Docked vehicle on route"),From>=0 && To>=0))return false;
        }
        const bool City=Port->CityBound();
        const FVector Start=MX?Port->StationExit(City):Port->StopEye(From);
        const FVector End=MX?Port->StationExit(!City):Port->StopEye(To);
        const FTransform Frame=Port->CoachFrame(From);
        const double Side=Port->BoardingSide(From);
        auto Here=[=]{return Port->CoachFrame(From).InverseTransformPosition(Pawn->GetActorLocation());};
        const FString Name=MX?TEXT("Express"):Net.ToString();
        // Enter each type of coach through its real opening from the platform.
        After(.13f,[=]{
            Pawn->TeleportDeveloper(Start,-Side*Frame.GetUnitAxis(EAxis::Y));
            Key(EKeys::W,true);
        });
        auto Wait=[=,this](const FString& Label,TFunction<bool()> Predicate){
            auto Time=MakeShared<double>(0.);
            FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>([=,this]{
                if(*Time==0.)*Time=FPlatformTime::Seconds();
                if(Predicate())return true;
                if(FPlatformTime::Seconds()-*Time<4.)return false;
                AddError(Name+TEXT(" ")+Label+TEXT(" at ")+Here().ToString());return true;
            }));
        };
        Wait(TEXT("walk in"),[=]{return Pawn->bWalkOn && Here().Y*Side<28.;});
        After(.01f,[=,this]{
            Key(EKeys::W,false);
            TestTrue(Name+TEXT(" step from platform to train"),Pawn->bWalkOn && FMath::Abs(Here().Y)<68.);
            Key(EKeys::F,true);
        });
        After(.13f,[=,this]{
            Key(EKeys::F,false);
            TestTrue(Name+TEXT(" real departure"),MX?Port->IsMoving():Port->MetroMoving(To));
            Port->CustomTimeDilation=4.f;
        });
        Wait(TEXT("clear platform"),[=]{return FVector::Dist(Port->CoachFrame(From).GetLocation(),Frame.GetLocation())>1500.;});
        After(.01f,[=]{Port->CustomTimeDilation=1.f;Key(EKeys::D,true);});
        Wait(TEXT("along aisle"),[=]{return Here().X*Side>204.;});
        // Sample the jump in simulation time. In benchmark mode the entire jump
        // can finish inside the 160 ms wall-clock delay of a latent command.
        auto JumpSampleAt=MakeShared<double>(0.);
        After(.03f,[=,this]{
            Key(EKeys::D,false);Key(EKeys::S,true);Key(EKeys::SpaceBar,true);
            *JumpSampleAt=World->GetTimeSeconds()+.16;
            TestTrue(Name+TEXT(" player walked two metres in moving car"),Here().X*Side>200. &&
                (MX?Port->IsMoving():Port->MetroMoving(To)));
        });
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>([=,this]{
            if(World->GetTimeSeconds()<*JumpSampleAt)return false;
            Key(EKeys::SpaceBar,false);
            TestTrue(Name+TEXT(" on-deck jump respects overhead equipment"),Here().Z>193. && Here().Z<=246.);
            return true;
        }));
        After(.64f,[=,this]{
            Key(EKeys::S,false);
            TestTrue(Name+TEXT(" seat row blocks lateral motion"),FMath::Abs(Here().Y*Side-62.)<1.);
            TestTrue(Name+TEXT(" lands on moving deck"),FMath::Abs(Here().Z-191.)<.2);
            const auto LocalLook=Port->CoachFrame(From).InverseTransformVectorNoScale(Pawn->GetActorForwardVector());
            TestTrue(Name+TEXT(" heading follows carriage"),LocalLook.Dot(-Side*FVector::RightVector)>.999);
            AddInfo(Name+TEXT(" moving local eye ")+Here().ToString());
            if(!Dir.IsEmpty())FScreenshotRequest::RequestScreenshot(Dir/(Name+TEXT(".png")),false,false);
            Key(EKeys::A,true);
        });
        Wait(TEXT("return to door"),[=]{return Here().X*Side<14.;});
        After(.01f,[=]{Key(EKeys::A,false);Key(EKeys::S,true);});
        After(.55f,[=,this]{
            Key(EKeys::S,false);
            TestTrue(Name+TEXT(" cannot walk out in motion"),Pawn->bWalkOn && FMath::Abs(Here().Y*Side-153.)<1.);
            Port->CustomTimeDilation=100.f;
        });
        Wait(TEXT("arrival"),[=]{return MX?!Port->IsMoving():Port->MetroAt(To);});
        After(.12f,[=,this]{
            Port->CustomTimeDilation=Rate;
            TestTrue(Name+TEXT(" same local offset through curves and braking"),Pawn->bWalkOn &&
                FMath::Abs(Here().Y*Side-153.)<1.);
            Key(EKeys::S,true);
        });
        Wait(TEXT("leave train"),[=]{return !Pawn->bWalkOn && FVector::Dist(Pawn->GetActorLocation(),End)<107.;});
        After(.01f,[=,this]{
            Key(EKeys::S,false);
            TestTrue(Name+TEXT(" passenger walks onto destination platform"),!Pawn->IsOnExpress() &&
                Pawn->TravelTarget==INDEX_NONE && FVector::Dist(Pawn->GetActorLocation(),End)<158.);
        });
    }
    After(.1f,[=]{Port->CustomTimeDilation=Rate;Pawn->TeleportDeveloper(Original);});
    return true;
}
#endif
