#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyFreight.h"
#include "../SurveyMode.h"
#include "../SurveyTerrain.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"

namespace
{
FString RoomEvidence()
{
    FString Directory;
    if(!FParse::Value(FCommandLine::Get(),TEXT("FreightEvidence="),Directory))
        Directory=FPaths::ProjectSavedDir()/TEXT("StationRooms");
    IFileManager::Get().MakeDirectory(*Directory,true);
    return Directory;
}

ASurveyPawn* RoomPilot()
{
    return CastChecked<ASurveyPawn>(GEngine->GameViewport->GetWorld()->GetFirstPlayerController()->GetPawn());
}

const FCollisionShape Suit=FCollisionShape::MakeCapsule(32.f,75.f);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreightRoomAudit,"StarProject.Freight.RoomAudit",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFreightRoomAudit::RunTest(const FString&)
{
    auto* Pilot=RoomPilot();
    auto* Net=Pilot->Freight.Get();
    auto* World=Pilot->GetWorld();
    int Units=0,Windows=0,Failures=0,Steps=0;
    FString Report=TEXT("site,unit,role,x_cm,y_cm,z_cm,windows,result\n");
    for(int I=INDEX_NONE;I<Net->Sites().Num();++I)
    {
        int Expected=2;
        if(I!=INDEX_NONE)
        {
            const auto& Site=Net->Sites()[I];
            Expected=Site.Hub()?34:Site.Scale==EFreightScale::Medium?5:2;
            Net->Stream(Site.Pad(),Site.Pad());
        }
        const auto& Rooms=Net->StationRooms(I);
        const FString Code=I==INDEX_NONE?TEXT("Legacy"):Net->Sites()[I].Code;
        TestEqual(Code+TEXT(" / units at full detail"),Rooms.Num(),Expected);
        for(int J=0;J<Rooms.Num();++J)
        {
            const auto& Room=Rooms[J];
            const FVector Origin=Room.Frame.GetLocation();
            Net->Stream(Origin,Origin);
            ++Units;
            FString Failure;
            auto Require=[&](bool Good,const FString& What)
            {
                if(!Good && Failure.IsEmpty()) Failure=What;
            };
            Require(Room.IsNear(),TEXT("collision not active"));
            const FQuat Rotation=Room.Frame.GetRotation();
            const FVector Up=Rotation.GetUpVector();
            auto Eye=[&](double X){return Room.World({X,0.,0.})+Up*175.;};
            auto OpenPath=[&](double A,double B)
            {
                FHitResult Hit;
                return !World->SweepSingleByChannel(Hit,Eye(A)-Up*66.,Eye(B)-Up*66.,
                    Rotation,ECC_GameTraceChannel1,Suit);
            };
            auto Wait=[&](double X,double Duration)
            {
                for(int Step=0;Step<FMath::RoundToInt(Duration*20.);++Step)
                {
                    Net->AdvanceAirlocks(Eye(X),.05);
                    Require(Room.Opening(0)==0. || Room.Opening(1)==0.,TEXT("doors opened together"));
                    if(Room.Opening(0)>0.) Require(FMath::Abs(Room.Outside()-Room.Pressure())<.1,TEXT("outer pressure"));
                    if(Room.Opening(1)>0.) Require(FMath::Abs(FStationRoom::InsidePa-Room.Pressure())<.1,TEXT("inner pressure"));
                }
            };
            const double Limit=Room.Depth()-1.6;
            Require(!OpenPath(-.93,1.22) && !OpenPath(1.22,3.45),TEXT("sealed doors do not block"));
            Require(Net->UseAirlock(Eye(-1.01),false),TEXT("exterior call"));
            Wait(-1.01,4.);
            Require(OpenPath(-.93,1.22) && !OpenPath(1.22,3.45),TEXT("outer doorway"));
            Require(Net->UseAirlock(Eye(1.22),false),TEXT("interior request"));
            Wait(.40,.75);
            Require(Room.Opening(0)==1. && Room.Opening(1)==0.,TEXT("obstructed sill"));
            Wait(1.22,4.);
            Require(!OpenPath(-.93,1.22) && OpenPath(1.22,Limit),TEXT("inner door and workspace"));
            Wait(Limit,1.);
            Require(Net->UseAirlock(Eye(3.55),false),TEXT("return call"));
            Wait(3.55,4.);
            Require(OpenPath(3.55,1.22),TEXT("return entry"));
            Require(Net->UseAirlock(Eye(1.22),true),TEXT("vent"));
            Wait(1.22,4.);
            Require(!OpenPath(1.22,3.45) && OpenPath(1.22,-.93),TEXT("return exit"));

            // Probe from ground, across every tread, to the inside floor. Use the
            // stock walker's 32 cm step allowance and 1.5 m upper-body capsule.
            const double Start=Room.Kind==EStationRoom::Workroom?-6.58:Room.Kind==EStationRoom::Pod?-1.62:-1.48;
            FVector Last=FVector::ZeroVector;
            bool Inside=false;
            for(double X=Start;X<Limit;X+=.135)
            {
                if(!Inside && X>1.18)
                {
                    Net->UseAirlock(Eye(1.22),false);
                    Wait(1.22,4.);
                    Inside=true;
                }
                const FVector At=Room.World({X,0.,0.});
                FHitResult Floor;
                FVector Support=At.GetSafeNormal()*SurveyTerrain::GroundRadius(At);
                if(World->LineTraceSingleByChannel(Floor,At+Up*30.,At-Up*340.,ECC_GameTraceChannel1) &&
                    Floor.ImpactNormal.Dot(Up)>.55 && Floor.ImpactPoint.Size()>Support.Size())
                    Support=Floor.ImpactPoint;
                const double H=(At-Support).Dot(Up);
                if(X>.29) Require(FMath::Abs(H)<5.,FString::Printf(TEXT("missing floor %.2f / %.1f cm"),X,H));
                if(!Last.IsZero())
                {
                    const double Step=(Support-Last).Dot(Up);
                    Require(FMath::Abs(Step)<32.1,FString::Printf(TEXT("step at %.2f / %.1f cm"),X,Step));
                    if(X<.85 || X>1.55)
                    {
                        FHitResult Hit;
                        if(World->SweepSingleByChannel(Hit,Last+Up*109.,Support+Up*109.,Rotation,ECC_GameTraceChannel1,Suit))
                        {
                            auto* Mesh=Cast<UStaticMeshComponent>(Hit.GetComponent());
                            Require(false,FString::Printf(TEXT("blocked approach %.2f / %s"),X,*GetNameSafe(Mesh?Mesh->GetStaticMesh():nullptr)));
                        }
                    }
                }
                Last=Support;
                ++Steps;
            }

            int Panes=0;
            auto Window=[&](FVector A,FVector B)
            {
                FHitResult Hit;
                const FVector From=Room.World(A),To=Room.World(B);
                World->SweepSingleByChannel(Hit,From,To,FQuat::Identity,ECC_GameTraceChannel1,FCollisionShape::MakeSphere(8.f));
                auto* Pane=Cast<UStaticMeshComponent>(Hit.GetComponent());
                if(!Pane || !Pane->ComponentHasTag(TEXT("FreightWindow")) || !Pane->GetMaterial(0) ||
                   Pane->GetMaterial(0)->GetBlendMode()!=BLEND_Translucent)
                {
                    Require(false,TEXT("missing translucent pressure pane / ")+GetNameSafe(Pane?Pane->GetStaticMesh():nullptr));
                    return;
                }
                Require(!World->LineTraceTestByChannel(From,To,ECC_Visibility) &&
                        !World->LineTraceTestByChannel(To,From,ECC_Visibility),TEXT("occluded sightline"));
                ++Panes;
            };
            for(double Side:{-1.,1.})
            {
                if(Room.Kind==EStationRoom::Workroom)
                    for(double X:{5.75,7.89}) Window({X,Side*1.28,1.63},{X,Side*3.52,1.63});
                else if(Room.Kind==EStationRoom::Pod)
                    Window({4.285,Side*.45,1.62},{4.285,Side*2.11,1.62});
                else
                    Window({1.65,Side*2.31,1.73},{-1.7,Side*2.31,1.73});
            }
            Windows+=Panes;
            Wait(-4.,1.);
            Require(!OpenPath(1.22,-.93) && !OpenPath(1.22,3.45),TEXT("automatic reseal"));
            if(!Failure.IsEmpty() && ++Failures<=35)
                AddError(FString::Printf(TEXT("%s [%d] / %s"),*Room.Label,J,*Failure));
            Report+=FString::Printf(TEXT("%s,%d,%s,%.2f,%.2f,%.2f,%d,%s\n"),*Code,J,*Room.Label,
                Origin.X,Origin.Y,Origin.Z,Panes,Failure.IsEmpty()?TEXT("OK"):*Failure);
        }
    }
    Net->Stream(Pilot->GetActorLocation(),Pilot->ShipPosition());
    TestTrue(TEXT("Room audit written"),FFileHelper::SaveStringToFile(Report,*(RoomEvidence()/TEXT("rooms.csv")),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
    AddInfo(FString::Printf(TEXT("%d stations plus two public sites, %d units, %d glazing paths, %d floor probes, %d failed"),
        Net->Sites().Num(),Units,Windows,Steps,Failures));
    return Failures==0;
}
namespace
{
struct FRoomVisit
{
    const TCHAR* Code;
    int Unit;
    const TCHAR* Name;
};

const FRoomVisit Visits[]={
    {TEXT("R01-D1-S001"),0,TEXT("Field")},
    {TEXT("R01-D1-S001"),1,TEXT("Service")},
    {TEXT("R01-D1-M001"),4,TEXT("Workshop")},
    {TEXT("RF-01"),31,TEXT("Refinery")},
    {TEXT("RF-01"),32,TEXT("Security")},
    {TEXT("RF-01"),0,TEXT("Warehouse")},
    {TEXT("RF-01"),30,TEXT("Logistics")},
    {TEXT("R06-D3-S003"),0,TEXT("Polar")},
    {TEXT("R01-D2-S018"),0,TEXT("Seam")},
    {TEXT("Legacy"),0,TEXT("PublicA")},
    {TEXT("Legacy"),1,TEXT("PublicB")}
};

// The only placement is on the approach. Every crossing uses ordinary key input,
// including a return through the same door after reloading the checkpoint.
class FRoomWalk final : public IAutomationLatentCommand
{
    enum class EPhase { Start, Approach, Call, EnterLock, Equalize, EnterRoom, Save, BackToDoor,
        CallInside, ReturnLock, Vent, Leave, Complete };
    ASurveyPawn* Pilot;
    ASurveyFreight* Net;
    APlayerController* PC;
    FAutomationTestBase& Test;
    EPhase Phase=EPhase::Start;
    int Visit=0,Site=INDEX_NONE;
    FKey Held;
    double Age=0.;
    bool Captured=false;
    bool Checkpoint=false;
    FString FilmDirectory,Timing;
    int Frames=0;
    double LastFrame=0.,Started=0.;

    void Press(FKey Next)
    {
        if(Next==Held)return;
        if(Held.IsValid())PC->InputKey(FInputKeyEventArgs::CreateSimulated(Held,IE_Released,0.f));
        Held=Next;
        if(Held.IsValid())PC->InputKey(FInputKeyEventArgs::CreateSimulated(Held,IE_Pressed,1.f));
    }
    void NextPhase()
    {
        Press(FKey());
        Phase=EPhase(int(Phase)+1);
        Age=0.;
        Captured=false;
    }
    void Snapshot(const TCHAR* Tag)
    {
        if(Captured || !FApp::CanEverRender())return;
        FScreenshotRequest::RequestScreenshot(RoomEvidence()/(FString(Visits[Visit].Name)+Tag+TEXT(".png")),true,false);
        Captured=true;
    }
public:
    FRoomWalk(ASurveyPawn* P,FAutomationTestBase& InTest):Pilot(P),Net(P->Freight.Get()),
        PC(P->GetWorld()->GetFirstPlayerController()),Test(InTest)
    {
        FString Profile;
        Checkpoint=FParse::Value(FCommandLine::Get(),TEXT("SurveyTestProfile="),Profile);
        if(FApp::CanEverRender() && FParse::Param(FCommandLine::Get(),TEXT("RoomFilm")))
        {
            FilmDirectory=RoomEvidence()/TEXT("film");
            IFileManager::Get().MakeDirectory(*FilmDirectory,true);
        }
    }
    bool Update() override
    {
        const auto& V=Visits[Visit];
        if(Phase==EPhase::Start)
        {
            const bool Public=FCString::Strcmp(V.Code,TEXT("Legacy"))==0;
            Site=Net->ByCode(V.Code);
            if(!Public && Site==INDEX_NONE){Test.AddError(TEXT("Missing example station"));return true;}
            if(!Public)Net->Stream(Net->Sites()[Site].Pad(),Pilot->ShipPosition());
            if(!Net->StationRooms(Site).IsValidIndex(V.Unit)){Test.AddError(TEXT("Missing building"));return true;}
            const auto& Room=Net->StationRooms(Site)[V.Unit];
            const double Start=Room.Kind==EStationRoom::Workroom?-6.68:Room.Kind==EStationRoom::Pod?-1.93:-2.47;
            const FVector Floor=Room.World({Start,0.,0.}),Up=Room.Frame.GetUnitAxis(EAxis::Z);
            Net->Stream(Floor,Pilot->ShipPosition());
            FHitResult Hit;
            const FVector Ground=Floor.GetSafeNormal()*SurveyTerrain::GroundRadius(Floor);
            const bool Supported=Pilot->GetWorld()->LineTraceSingleByChannel(Hit,Floor+Up*31.,Floor-Up*400.,ECC_GameTraceChannel1);
            const FVector Foot=Supported && Hit.ImpactPoint.Size()>Ground.Size()?Hit.ImpactPoint:Ground;
            Pilot->TeleportDeveloper(Foot+Up*175.,Room.Frame.GetUnitAxis(EAxis::X));
            Started=FPlatformTime::Seconds();
            NextPhase();
            return false;
        }
        const auto& Group=Net->StationRooms(Site);
        if(!Group.IsValidIndex(V.Unit))
        {
            Test.AddError(TEXT("Building unloaded during walk"));
            Press(FKey());
            return true;
        }
        const auto& R=Group[V.Unit];
        const FVector P=R.Local(Pilot->GetActorLocation());
        Age+=Pilot->GetWorld()->GetDeltaSeconds();
        if(Age>9. || (R.Opening(0)>0. && R.Opening(1)>0.))
        {
            Test.AddError(FString::Printf(TEXT("Room walk %s phase %d at %s, doors %.3f %.3f, %s"),
                *R.Label,int(Phase),*P.ToString(),R.Opening(0),R.Opening(1),*Pilot->TransitHint()));
            Press(FKey());
            return true;
        }
        auto Walk=[&](double Goal,bool Forward)
        {
            if(Forward?P.X>=Goal:P.X<=Goal) NextPhase();
            else Press(Forward?EKeys::W:EKeys::S);
        };
        switch(Phase)
        {
        case EPhase::Approach:
            if(Age>.55)Walk(-1.07,true);
            break;
        case EPhase::Call:
        case EPhase::CallInside:
            if(Age<.27)Snapshot(Phase==EPhase::Call?TEXT("-sill"):TEXT("-return"));
            if(Age>.32)Press(EKeys::F);
            if(R.Opening(Phase==EPhase::Call?0:1)>=1.)NextPhase();
            break;
        case EPhase::EnterLock: Walk(1.15,true); break;
        case EPhase::Equalize:
        case EPhase::Vent:
            if(Age>.21)Press(Phase==EPhase::Equalize?EKeys::F:EKeys::G);
            if(Age>1.02 && Phase==EPhase::Equalize)Snapshot(TEXT("-cycle"));
            if(R.Opening(Phase==EPhase::Equalize?1:0)>=1.)NextPhase();
            break;
        case EPhase::EnterRoom: Walk(R.Kind==EStationRoom::Pod?4.08:5.34,true); break;
        case EPhase::Save:
            if(Age>.58)Snapshot(TEXT("-inside"));
            if(Age<.86)break;
            Test.TestTrue(R.Label+TEXT(" / standing on interior floor"),FMath::Abs(Pilot->SurfaceClearance()-175.)<3.);
            if(Checkpoint && Visit==0)
            {
                const FVector Position=Pilot->GetActorLocation();
                Test.TestTrue(TEXT("Saved inside the room"),Pilot->WriteCheckpoint());
                Pilot->TeleportDeveloper(R.World({-3.,0.,1.82}));
                Test.TestTrue(TEXT("Resumed on same interior floor"),Pilot->ContinueCheckpoint() &&
                    FVector::Dist(Pilot->GetActorLocation(),Position)<4.);
            }
            NextPhase();
            break;
        case EPhase::BackToDoor: Walk(3.47,false); break;
        case EPhase::ReturnLock: Walk(1.29,false); break;
        case EPhase::Leave: Walk(R.Kind==EStationRoom::Workroom?-6.45:-1.66,false); break;
        case EPhase::Complete:
            if(Age<.37)break;
            UE_LOG(LogTemp,Display,TEXT("ROOM_WALK %s / %s completed, exit X %.3f m"),V.Name,*R.Label,P.X);
            if(Visit==0 && !FilmDirectory.IsEmpty())
                Test.TestTrue(TEXT("Recorded airlock cycle"),Frames>0 &&
                    FFileHelper::SaveStringToFile(Timing,*(FilmDirectory/TEXT("timing.txt"))));
            if(++Visit==UE_ARRAY_COUNT(Visits))return true;
            Phase=EPhase::Start;
            break;
        default: break;
        }
        if(Visit==0 && !FilmDirectory.IsEmpty() && !FScreenshotRequest::IsScreenshotRequested())
        {
            const double Now=FPlatformTime::Seconds();
            if(Now-LastFrame>=.064)
            {
                const FString Frame=FString::Printf(TEXT("%05d.png"),Frames++);
                FScreenshotRequest::RequestScreenshot(FilmDirectory/Frame,false,false);
                Timing+=FString::Printf(TEXT("%.6f %s %d\n"),Now-Started,*Frame,int32(Phase));
                LastFrame=Now;
            }
        }
        return false;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreightRoomWalk,"StarProject.Freight.RoomWalk",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFreightRoomWalk::RunTest(const FString&)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FRoomWalk>(RoomPilot(),*this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreightRoomSave,"StarProject.Freight.RoomCheckpoint",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFreightRoomSave::RunTest(const FString&)
{
    FString Profile;
    if(!FParse::Value(FCommandLine::Get(),TEXT("SurveyTestProfile="),Profile))
    {
        AddInfo(TEXT("Room checkpoints require an isolated SurveyTestProfile"));
        return true;
    }
    auto* Pilot=RoomPilot();
    auto* Net=Pilot->Freight.Get();
    const int Site=Net->ByCode(TEXT("R01-D1-S001"));
    if(Site==INDEX_NONE)return false;
    const FVector Yard=Net->Sites()[Site].Pad();
    const FVector Ship=Pilot->ShipPosition();
    for(double X : {0.,1.23,2.45,5.74})
    {
        Net->Stream(Yard,Ship);
        if(Net->StationRooms(Site).Num()!=2)return false;
        const auto& R=Net->StationRooms(Site)[0];
        const FVector Eye=R.World({X,0.,1.761});
        const FVector Call=R.World({X>2.?3.31:-.91,0.,1.75});
        if(X==0. || X==2.45)
        {
            Net->UseAirlock(Call,false);
            for(int J=0;J<100;++J)Net->AdvanceAirlocks(Call,.05);
        }
        Pilot->TeleportDeveloper(Eye,R.Frame.GetUnitAxis(EAxis::X));
        if(!TestTrue(TEXT("Write indoor checkpoint"),Pilot->WriteCheckpoint()))return false;
        Pilot->ResetDeveloperPosition();
        Net->Stream(Pilot->GetActorLocation(),Pilot->ShipPosition());
        TestTrue(TEXT("Indoor actors released"),Net->StationRooms(Site).IsEmpty());
        if(!TestTrue(TEXT("Read indoor checkpoint"),Pilot->ContinueCheckpoint()))return false;
        const auto& Reloaded=Net->StationRooms(Site);
        if(!TestEqual(TEXT("Restored one cabin and one service room"),Reloaded.Num(),2))return false;
        TestTrue(FString::Printf(TEXT("Original deck and ceiling at X=%.2f"),X),
            FVector::Distance(Pilot->GetActorLocation(),Eye)<4.);
        if(X==0. || X==2.45)
        {
            const int Door=X==0.?0:1;
            TestTrue(TEXT("Restored sill safely open, opposite door sealed"),
                Reloaded[0].Opening(Door)==1. && Reloaded[0].Opening(1-Door)==0.);
        }
    }
    AddInfo(TEXT("Rebuilt the station from four checkpoints: outer sill, chamber, inner sill, workstation."));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreightRoomViews,"StarProject.Freight.RoomViews",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFreightRoomViews::RunTest(const FString&)
{
    if(!FApp::CanEverRender()){AddError(TEXT("RoomViews needs a rendered game viewport"));return false;}
    struct FView { int Visit; const TCHAR* View; FVector Eye, Aim; float Lens; bool SiteFrame=false; };
    const FView Views[]={
        // Repeatable survey cameras for the apron, entrance and gate references.
        {2,TEXT("approach"),{5.,130.,181.},{4.,0.,.5},58.f,true},
        {0,TEXT("entrance"),{-22.2,9.8,2.12},{-7.,29.1,3.52},72.f,true},
        {3,TEXT("approach"),{-.7,33.2,1.82},{0.,98.,8.2},88.f,true},
        {0,TEXT("hull"),{-17.9,24.,2.11},{-6.6,30.,3.47},78.f,true},
        {2,TEXT("apron"),{31.,86.,53.},{-4.,31.,1.5},71.f,true},
        {0,TEXT("yard"),{-13.,-7.4,.69},{1.8,0.,1.51},67.f},
        {0,TEXT("airlock"),{.47,-.69,1.57},{2.3,.24,1.28},99.f},
        {0,TEXT("workroom"),{2.98,-.46,1.54},{8.25,.31,1.21},90.f},
        {0,TEXT("outlook"),{4.56,-.61,1.61},{6.90,3.,1.49},82.f},
        {0,TEXT("glazing"),{6.61,4.85,1.54},{6.16,-.80,1.38},83.f},
        {1,TEXT("bay"),{2.85,-.45,1.53},{5.61,.33,1.28},91.f},
        {2,TEXT("workroom"),{3.15,.86,1.39},{8.99,-.71,1.09},81.f},
        {3,TEXT("control"),{4.84,-1.98,1.65},{.4,1.12,1.50},83.f},
        {4,TEXT("gate"),{-11.7,-6.5,1.56},{.02,.95,1.94},78.f},
        {5,TEXT("receiving"),{2.93,-.47,1.57},{8.62,.32,1.27},84.f},
        {6,TEXT("dispatch"),{6.80,1.77,1.7},{.1,-.87,1.44},81.f},
        {7,TEXT("outlook"),{5.02,1.07,1.68},{6.45,-2.84,1.53},84.f}
    };
    auto* Pilot=RoomPilot();
    auto* Net=Pilot->Freight.Get();
    auto* Controller=Pilot->GetWorld()->GetFirstPlayerController();
    const bool ShowHUD=Controller->GetHUD()->bShowHUD;
    Controller->GetHUD()->bShowHUD=false;
    auto* Camera=Pilot->GetWorld()->SpawnActor<ACameraActor>();
    const FVector Previous=Pilot->GetActorLocation(),Ahead=Pilot->GetActorForwardVector();
    auto After=[](double Delay,TFunction<void()> Fn)
    {
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),Delay));
    };
    for(const auto& View : Views)
    {
        const FRoomVisit V=Visits[View.Visit];
        After(.28,[=,this]
        {
            const int Site=Net->ByCode(V.Code);
            if(Site==INDEX_NONE){AddError(TEXT("Missing station"));return;}
            Net->Stream(Net->Sites()[Site].Pad(),Pilot->ShipPosition());
            if(!Net->StationRooms(Site).IsValidIndex(V.Unit)){AddError(TEXT("Missing room"));return;}
            const auto& R=Net->StationRooms(Site)[V.Unit];
            auto Point=[&](FVector P){
                return View.SiteFrame?Net->Sites()[Site].At(P.X,P.Y,P.Z):R.World(P);
            };
            const FVector Eye=Point(View.Eye);
            const FVector Look=Point(View.Aim)-Eye;
            Pilot->TeleportDeveloper(Eye,Look);
            Net->Stream(Eye,Pilot->ShipPosition());
            Camera->GetCameraComponent()->SetFieldOfView(View.Lens);
            Camera->SetActorLocationAndRotation(Eye,FRotationMatrix::MakeFromXZ(Look,R.Frame.GetUnitAxis(EAxis::Z)).Rotator());
            Controller->SetViewTarget(Camera);
        });
        After(1.45,[=]
        {
            FScreenshotRequest::RequestScreenshot(RoomEvidence()/(FString(V.Name)+TEXT("-")+View.View+TEXT(".png")),false,false);
        });
    }
    After(.4,[=]{
        Controller->SetViewTarget(Pilot);
        Controller->GetHUD()->bShowHUD=ShowHUD;
        Pilot->TeleportDeveloper(Previous,Ahead);
        Camera->Destroy();
    });
    return true;
}
#endif
