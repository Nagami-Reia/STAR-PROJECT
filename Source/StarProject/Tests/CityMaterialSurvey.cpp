#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyPort.h"
#include "../SurveyMode.h"
#include "../SurveySettlement.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"
#include "InputKeyEventArgs.h"
#include "ProceduralMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Materials/MaterialInterface.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityMaterialSurvey,"StarProject.Settlement.CityMaterialSurvey",EAutomationTestFlags::ClientContext|EAutomationTestFlags::PerfFilter)
bool FCityMaterialSurvey::RunTest(const FString&)
{
    FString Dir;
    if(!FParse::Value(FCommandLine::Get(),TEXT("MaterialViews="),Dir))return true;
    Dir=FPaths::ConvertRelativePathToFull(Dir);
    IFileManager::Get().MakeDirectory(*Dir,true);
    auto* World=GEngine->GameViewport->GetWorld();
    auto* PC=World->GetFirstPlayerController();
    auto* Port=*TActorIterator<ASurveyPort>(World);
    auto* Old=PC->GetViewTarget();
    auto* Cam=World->SpawnActor<ACameraActor>();
    auto* Lens=Cam->GetCameraComponent();
    Lens->SetFieldOfView(78.f);
    Lens->bConstrainAspectRatio=false;
    const FTransform Basis=Port->GetActorTransform();
    const FVector R=Port->RailPoint(Port->Spans)-FVector(0,0,.30);
    const FVector H=Port->TradeHallLocal(),Hub=H-FVector(0,580,0),Desk=H+FVector(22,-38,0);
    const FVector Bay(R.X,49.,R.Z),Lift(R.X+7.,81.,R.Z);
    const bool Show=PC->GetHUD()->bShowHUD;
    PC->GetHUD()->bShowHUD=false;
    PC->SetViewTarget(Cam);
    auto After=[](float Delay,TFunction<void()> Fn){FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Delay));};
    FString Rows=TEXT("view,east_m,north_m,up_m,aim_east_m,aim_north_m,aim_up_m,world_x_cm,world_y_cm,world_z_cm,pitch,yaw,roll,hfov,width,height\n");
    auto Shot=[&](const TCHAR* Name,FVector Eye,FVector Aim){
        const FVector P=Basis.TransformPosition(Eye*100.);
        const FRotator Rot=FRotationMatrix::MakeFromXZ(Basis.TransformVectorNoScale(Aim-Eye),Basis.GetUnitAxis(EAxis::Z)).Rotator();
        FIntPoint Size=GEngine->GameViewport->Viewport->GetSizeXY();
        Rows+=FString::Printf(TEXT("%s,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.3f,%.3f,%.3f,%.5f,%.5f,%.5f,78,%d,%d\n"),Name,Eye.X,Eye.Y,Eye.Z,Aim.X,Aim.Y,Aim.Z,P.X,P.Y,P.Z,Rot.Pitch,Rot.Yaw,Rot.Roll,Size.X,Size.Y);
        After(.15f,[=]{Cam->SetActorLocationAndRotation(P,Rot);});
        FString File=Dir/(FString(Name)+TEXT(".png"));
        After(1.3f,[=]{FScreenshotRequest::RequestScreenshot(File,false,false);});
        After(.3f,[=,this]{TestTrue(*File,IFileManager::Get().FileSize(*File)>1000);});
    };
    const FVector Approach=Port->RailPoint(Port->Spans-7);
    Shot(TEXT("01-express"),Approach+FVector(0,0,2.8),Hub+FVector(0,0,88.));
    Shot(TEXT("02-platform"),R+FVector(2,8,1.72),R+FVector(-2,24,.75));
    Shot(TEXT("03-hub"),Hub+FVector(69,80,6.),Hub+FVector(57,63,13.));
    Shot(TEXT("04-lift"),Lift+FVector(-2.9,-4.8,1.72),Lift+FVector(-1.55,-2.6,1.10));
    Shot(TEXT("05-bridge"),H+FVector(-2.0,-249,1.72),H+FVector(2,-214,3.));
    Shot(TEXT("06-exchange"),Desk+FVector(1.35,-.7,1.72),Desk+FVector(-.15,1.9,1.28));
    Shot(TEXT("07-bay"),Bay+FVector(1.7,-5,1.72),Bay+FVector(3.1,1.,1.4));
    Shot(TEXT("08-jamb-close"),Bay+FVector(3.9,-1.52,1.72),Bay+FVector(4.45,-.42,1.68));
    Shot(TEXT("09-bay-reverse"),Bay+FVector(-1.9,4.6,1.72),Bay+FVector(-3.1,-1.,1.55));
    Shot(TEXT("10-bridge-reverse"),H+FVector(2,-235,1.72),H+FVector(-3,-266,2.2));
    Shot(TEXT("13-skyline"),Hub+FVector(-720,520,420),Hub+FVector(90,860,185));
    Shot(TEXT("14-market"),H+FVector(-9,-170,1.72),H+FVector(15,-95,5.));
    for(const auto& Stop:Port->Stops()){
        if(Stop.Label==TEXT("Residence A / floor 40"))
            Shot(TEXT("11-housing"),Stop.Local+FVector(16,18,1.72),Stop.Local+FVector(9,48,2.1));
        if(Stop.Label==TEXT("West district / neighbourhood station"))
            Shot(TEXT("12-clinic"),Stop.Local+FVector(-172,2,1.72),Stop.Local+FVector(-145,0,3.1));
    }
    TestTrue(TEXT("Saved camera measurements"),FFileHelper::SaveStringToFile(Rows,*(Dir/TEXT("cameras.csv"))));
    FString Settings;
    for(const TCHAR* Name:{TEXT("r.ScreenPercentage"),TEXT("r.DynamicRes.OperationMode"),TEXT("r.EyeAdaptationQuality"),TEXT("r.DefaultFeature.AutoExposure"),TEXT("r.AntiAliasingMethod"),TEXT("sg.ViewDistanceQuality"),TEXT("sg.AntiAliasingQuality"),TEXT("sg.ShadowQuality"),TEXT("sg.GlobalIlluminationQuality"),TEXT("sg.ReflectionQuality"),TEXT("sg.PostProcessQuality"),TEXT("sg.TextureQuality"),TEXT("sg.EffectsQuality"),TEXT("sg.FoliageQuality"),TEXT("sg.ShadingQuality"),TEXT("r.VSync"),TEXT("t.MaxFPS")}){
        if(auto* Var=IConsoleManager::Get().FindConsoleVariable(Name))Settings+=FString::Printf(TEXT("%s=%.2f\n"),Name,Var->GetFloat());
    }
    FFileHelper::SaveStringToFile(Settings,*(Dir/TEXT("settings.txt")));
    After(.1f,[=]{PC->SetViewTarget(Old);PC->GetHUD()->bShowHUD=Show;Cam->Destroy();});
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityFinishWalk,"StarProject.Settlement.CityFinishWalk",EAutomationTestFlags::ClientContext|EAutomationTestFlags::PerfFilter)
bool FCityFinishWalk::RunTest(const FString&)
{
    FString Dir;
    if(!FParse::Value(FCommandLine::Get(),TEXT("FinishWalk="),Dir))return true;
    IFileManager::Get().MakeDirectory(*Dir,true);
    auto* World=GEngine->GameViewport->GetWorld();
    auto* PC=World->GetFirstPlayerController();
    auto* Pawn=CastChecked<ASurveyPawn>(PC->GetPawn());
    auto* Port=*TActorIterator<ASurveyPort>(World);
    const FTransform Basis=Port->GetActorTransform();
    auto After=[](float Sec,TFunction<void()> Fn){FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Sec));};
    auto Key=[=](FKey K,bool Press){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Press?IE_Pressed:IE_Released,Press?1.f:0.f));};
    auto Place=[=](FVector P,int Towards){
        Pawn->TeleportDeveloper(Basis.TransformPosition(P*100.),Basis.GetUnitAxis(EAxis::Y)*Towards);
    };
    auto Leg=[&](FKey K,float Seconds,const TCHAR* Tag){
        auto Start=MakeShared<FVector>();
        After(.25f,[=]{*Start=Pawn->GetActorLocation();Key(K,true);});
        After(Seconds,[=,this]{
            Key(K,false);
            const FVector Travel=Basis.InverseTransformVector(Pawn->GetActorLocation()-*Start)*.01;
            AddInfo(FString::Printf(TEXT("%s walk delta (metres): %s"),Tag,*Travel.ToString()));
            TestTrue(Tag,Travel.Size2D()>.7 && FMath::Abs(Travel.Z)<.65);
        });
        FString File=Dir/(FString(Tag)+TEXT(".png"));
        After(.45f,[=]{FScreenshotRequest::RequestScreenshot(File,false,false);});
    };
    FVector R=Port->RailPoint(Port->Spans);
    After(.1f,[=]{Place({R.X+1.7,42.,R.Z+1.45},1);});
    Leg(EKeys::W,1.1,TEXT("bay-forward"));
    Leg(EKeys::D,.28,TEXT("bay-side"));
    Leg(EKeys::S,.9,TEXT("bay-return"));
    const FVector H=Port->TradeHallLocal();
    After(.25f,[=]{Place(H+FVector(1.8,-268,1.75),1);});
    Leg(EKeys::W,3.0,TEXT("bridge-forward"));
    After(.3f,[=]{Place(Basis.InverseTransformPosition(Pawn->GetActorLocation())*.01,-1);});
    Leg(EKeys::W,3.0,TEXT("bridge-reverse"));
    if(FParse::Param(FCommandLine::Get(),TEXT("FinalFinishes"))){
        auto Binding=[&](AActor* Actor,const TCHAR* Component,int Index,const TCHAR* Expected){
            TInlineComponentArray<UMeshComponent*> Parts(Actor);
            for(auto* Mesh:Parts)if(Mesh->GetFName()==FName(Component)){
                auto* M=Mesh->GetMaterial(Index);
                TestEqual(Component,M?M->GetName():FString(),FString(Expected));
                if(M)AddInfo(FString::Printf(TEXT("%s.%s[%d] = %s"),*Actor->GetName(),Component,Index,*M->GetPathName()));
                return;
            }
            AddError(FString::Printf(TEXT("Missing component %s"),Component));
        };
        Binding(Port,TEXT("MetroDeck"),1,TEXT("M_ArcadePaving"));
        Binding(Port,TEXT("ContinuousGlazing"),1,TEXT("M_ArcadeGlass"));
        Binding(Port,TEXT("Steel"),0,TEXT("M_Steel"));
        Binding(Port,TEXT("Ceramic"),0,TEXT("M_PolarCeramic"));
        for(TActorIterator<ASurveySettlement> It(World);It;++It){
            if(FVector::Dist(It->ServicePoint(),Port->ExchangeFrame().GetLocation())<1000.){
                Binding(*It,TEXT("Glazing"),0,TEXT("M_CurtainGlass"));
                Binding(*It,TEXT("CivicEdgeFinishes"),0,TEXT("M_Steel"));
            }
        }
    }
    return true;
}
#endif
