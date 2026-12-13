#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../QuarryBasaltOutcrop.h"
#include "../SurveyFieldDistrict.h"
#include "../SurveyMode.h"
#include "../SurveyOrbitalStation.h"
#include "../SurveyPort.h"
#include "../SurveySettlement.h"
#include "../SurveyShip.h"
#include "../SurveyTerrain.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraActor.h"
#include "GameFramework/HUD.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"

namespace
{
class FReviewTravel final : public IAutomationLatentCommand
{
public:
    FReviewTravel(double InSeconds,TFunction<void(double)> InStep)
        : Seconds(InSeconds),Step(MoveTemp(InStep)) {}
    bool Update() override
    {
        const double Now=FPlatformTime::Seconds();
        if(Start==0.) Start=Now;
        const double T=FMath::Clamp((Now-Start)/Seconds,0.,1.);
        Step(T);
        return T>=1.;
    }
private:
    double Seconds,Start=0.;
    TFunction<void(double)> Step;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FModelRouteReview,"StarProject.Art.PlayerRoute",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FModelRouteReview::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("ReviewShip")) &&
        !FString(FCommandLine::Get()).Contains(TEXT("ModelReviewDir="))) return true;
    auto* View=GEngine->GameViewport.Get();
    auto* World=View?View->GetWorld():nullptr;
    auto* PC=World?World->GetFirstPlayerController():nullptr;
    auto* P=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Playable survey camera"),P)) return false;
    auto* Ship=P->Ship.Get();
    auto* Exterior=Cast<UStaticMeshComponent>(Ship->GetDefaultSubobjectByName(TEXT("ArticulatedFuselage")));
    auto* Cabin=Cast<UStaticMeshComponent>(Ship->GetDefaultSubobjectByName(TEXT("Cockpit")));
    if(!TestTrue(TEXT("Both production flight meshes loaded"),Exterior && Cabin && Exterior->GetStaticMesh() && Cabin->GetStaticMesh())) return false;
    FString Folder;
    if(!FParse::Value(FCommandLine::Get(),TEXT("ModelReviewDir="),Folder))
        Folder=FPaths::ProjectSavedDir()/TEXT("ModelRoute");
    Folder=FPaths::ConvertRelativePathToFull(Folder);
    IFileManager::Get().MakeDirectory(*Folder,true);
    const bool Perf=FParse::Param(FCommandLine::Get(),TEXT("ModelPerf"));
    const bool ShipOnly=FParse::Param(FCommandLine::Get(),TEXT("ReviewShip"));
    const FTransform Parked=Ship->GetActorTransform();
    const FTransform Start=P->GetActorTransform();
    P->bCheckpointEnabled=false;
    struct FTimings
    {
        FString Label;
        TArray<TPair<FString,double>> Frames;
        double Last=0.;
        FDelegateHandle Handle;
    };
    auto Recorder=MakeShared<FTimings>();
    if(Perf)
    {
        Recorder->Handle=FCoreDelegates::OnEndFrame.AddLambda([Recorder]{
            const double Now=FPlatformTime::Seconds();
            if(Recorder->Last!=0. && !Recorder->Label.IsEmpty())
                Recorder->Frames.Emplace(Recorder->Label,1000.*(Now-Recorder->Last));
            Recorder->Last=Now;
        });
    }
    auto After=[](float Seconds,TFunction<void()> Callback){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Callback),Seconds));
    };
    if(FParse::Param(FCommandLine::Get(),TEXT("ReferencePortrait")))
    {
        // The uncropped 720 x 400 sensor encloses the reference's offset 555 x 195 film gate.
        // Photograph the same pawn-owned mesh, animated hatch and extended legs that the player approaches.
        const double Az=FMath::DegreesToRadians(-44.09),El=FMath::DegreesToRadians(-1.);
        const double Roll=FMath::DegreesToRadians(.49),Range=9379.;
        const FVector Ray(FMath::Cos(Az)*FMath::Cos(El),-FMath::Sin(Az)*FMath::Cos(El),FMath::Sin(El));
        const FVector Across(-FMath::Sin(Az),-FMath::Cos(Az),0.);
        const FVector Vertical=FVector::CrossProduct(-Ray,Across);
        const FVector Right=Across*FMath::Cos(Roll)+Vertical*FMath::Sin(Roll);
        auto* Camera=World->SpawnActor<ACameraActor>();
        auto* Lens=Camera->GetCameraComponent();
        Lens->SetFieldOfView(FMath::RadiansToDegrees(2.*FMath::Atan(360./(93.79*30.15))));
        Lens->SetAspectRatio(1.8f);
        Lens->SetConstraintAspectRatio(true);
        const ESurveyBody Body=ESurveyBody::Meridian;
        const FTransform Quarry=P->Quarry->GetActorTransform();
        const FVector SiteHint=Quarry.TransformPosition(FVector(-72000.,43000.,0.));
        const FVector Normal=SurveySystem::LocalCm(Body,SiteHint).GetSafeNormal();
        const FVector Site=SurveySystem::WorldCm(Body,Normal*(SurveyTerrain::GroundRadius(Normal,Body)+220.));
        const FTransform OnField(FRotationMatrix::MakeFromZX(SurveyTerrain::Normal(Normal,Body),Parked.GetUnitAxis(EAxis::X)).ToQuat(),Site);
        Ship->SetActorTransform(OnField);
        P->Ship->StopWalking();
        P->SetActorLocation(OnField.TransformPosition(FVector(-2750.,-3300.,0.)));
        P->SystemFlight.PositionM=P->GetActorLocation()*.01;
        Lens->PostProcessSettings=P->Camera->PostProcessSettings;
        Camera->SetActorLocationAndRotation(OnField.TransformPosition(Ray*Range),
            FRotationMatrix::MakeFromXY(OnField.TransformVectorNoScale(-Ray),OnField.TransformVectorNoScale(Right)).Rotator());
        auto* PreviousTarget=PC->GetViewTarget();
        auto* Hud=PC->GetHUD();
        const bool WasShown=Hud && Hud->bShowHUD;
        const double WasOpen=P->Crew.Hatch;
        if(Hud) Hud->bShowHUD=false;
        P->Crew.Hatch=1.;
        Ship->SetHatch(1.);
        PC->SetViewTarget(Camera);
        After(1.8f,[=]{Lens->PostProcessSettings=P->Camera->PostProcessSettings;});
        After(2.8f,[=]{FScreenshotRequest::RequestScreenshot(Folder/TEXT("Meridian-native.png"),false,false);});
        if(FParse::Param(FCommandLine::Get(),TEXT("CraftInspection")))
        {
            auto Photograph=[=](FString Name,FVector Eye,FVector Focus,double Fov,bool Lift=false)
            {
                After(.25f,[=]{
                    FTransform Frame=OnField;
                    if(Lift) Frame.AddToTranslation(OnField.GetUnitAxis(EAxis::Z)*3500.);
                    Ship->SetActorTransform(Frame);
                    const FVector Aim=(Focus-Eye).GetSafeNormal();
                    const FVector Up=FMath::Abs(Aim.Z)>.96?FVector::ForwardVector:FVector::UpVector;
                    Lens->SetFieldOfView(Fov);
                    Camera->SetActorLocationAndRotation(Frame.TransformPosition(Eye),
                        FRotationMatrix::MakeFromXZ(Frame.TransformVectorNoScale(Aim),Frame.TransformVectorNoScale(Up)).Rotator());
                });
                After(.90f,[=]{FScreenshotRequest::RequestScreenshot(Folder/(Name+TEXT(".png")),false,false);});
            };
            Photograph(TEXT("01-nose"),{2400.,50.,290.},{5.,0.,10.},56.);
            Photograph(TEXT("02-tail"),{-2440.,-340.,420.},{-75.,0.,35.},56.);
            Photograph(TEXT("03-port"),{150.,-2460.,390.},{8.,0.,10.},54.);
            Photograph(TEXT("04-entry-side"),{430.,2290.,220.},{5.,0.,3.},56.);
            Photograph(TEXT("05-plan"),{15.,0.,3200.},{-10.,0.,0.},56.);
            Photograph(TEXT("06-belly"),{90.,20.,-2950.},{-10.,0.,0.},58.,true);
            Photograph(TEXT("07-seat"),{398.,0.,139.},{498.,0.,105.},92.);
            Photograph(TEXT("08-footwell"),{397.,-2.,109.},{466.,0.,38.},83.);
            Photograph(TEXT("09-aisle"),{78.,74.,138.},{381.,38.,94.},82.);
            Photograph(TEXT("10-threshold"),{106.,247.,109.},{89.,50.,80.},82.);
            Photograph(TEXT("11-front-windscreen"),{1830.,0.,204.},{451.,0.,148.},28.);
            Photograph(TEXT("12-engine-hardware"),{-1050.,-295.,170.},{-665.,0.,69.},45.);
            Photograph(TEXT("13-engine-axial"),{-1170.,0.,106.},{-670.,0.,70.},37.);
            Photograph(TEXT("14-pressure-cabin"),{-61.,-8.,137.},{336.,2.,94.},83.);
            Photograph(TEXT("15-specimen-carriers"),{81.,92.,100.},{66.,-99.,82.},76.);
            Photograph(TEXT("16-control-column"),{409.,-37.,121.},{446.,0.,98.},57.);
            After(.12f,[=]{Ship->SetPilotControls(.7,1.,-1.,.5,1.);});
            Photograph(TEXT("17-column-on-stops"),{409.,-37.,121.},{446.,0.,98.},57.);
            const FVector TailEye(-1000.,-389.,162.),TailAim(-750.,0.,68.);
            Photograph(TEXT("18-idle"),TailEye,TailAim,51.,true);
            After(.10f,[=]{Ship->Hardware.SetPower(.23,0.,30000.);});
            Photograph(TEXT("19-low-thrust"),TailEye,TailAim,51.,true);
            After(.10f,[=]{Ship->Hardware.SetPower(1.,0.,30000.);});
            Photograph(TEXT("20-full-thrust"),TailEye,TailAim,51.,true);
            After(.10f,[=]{Ship->Hardware.SetPower(1.,0.,0.);});
            Photograph(TEXT("21-vacuum-stream"),TailEye,TailAim,51.,true);
            After(.10f,[=]{Ship->Hardware.SetPower(0.,0.);});
            Photograph(TEXT("22-cutoff"),TailEye,TailAim,51.,true);
            After(.05f,[=]{Ship->SetPilotControls(0.,0.,0.,0.,1.);});
            if(FParse::Param(FCommandLine::Get(),TEXT("SymmetryInspection")))
            {
                // Compare both flanks in the flight pose, without the boarding gear or camera roll.
                const double Gear=Ship->Hardware.Gear,Stair=Ship->Hardware.Stair;
                const bool GearDown=Ship->Hardware.bGearDown;
                After(.10f,[=]{
                    P->Crew.Hatch=0.;
                    Ship->SetHatch(0.);
                    Ship->Hardware.Restore(0.,0.,false,true);
                });
                Photograph(TEXT("23-flight-plan"),{35.,0.,3200.},{35.,0.,0.},54.,true);
                Photograph(TEXT("24-flight-high-aft"),{-1390.,0.,2530.},{20.,0.,60.},59.,true);
                Photograph(TEXT("25-flight-shoulders"),{84.,0.,1190.},{84.,0.,0.},46.,true);
                Photograph(TEXT("26-flight-starboard"),{125.,1270.,369.},{85.,0.,61.},45.,true);
                After(.10f,[=]{Ship->Hardware.Restore(Gear,Stair,GearDown,false);});
            }
        }
        After(1.3f,[=]{
            PC->SetViewTarget(PreviousTarget);Camera->Destroy();Ship->SetActorTransform(Parked);P->SetActorTransform(Start);
            P->Crew.Hatch=WasOpen;Ship->SetHatch(WasOpen);
            if(Hud) Hud->bShowHUD=WasShown;
        });
        return true;
    }
    auto Scene=[=](const TCHAR* Id,TFunction<void(double)> Step){
        const FString Name(Id);
        After(.05f,[=]{ Recorder->Label.Reset(); Step(0.); });
        After(Perf?1.5f:.8f,[=]{ if(Perf) Recorder->Label=Name; });
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FReviewTravel>(Perf?3.0:.15,Step));
        After(.12f,[=]{
            Recorder->Label.Reset();
            if(!Perf) FScreenshotRequest::RequestScreenshot(Folder/(Name+TEXT(".png")),false,false);
        });
        After(.13f,[]{});
    };
    // The normal pawn continues ticking weather, camera, audio, collision and the HUD.
    auto Pose=[=](ESurveyBody Body,const FTransform& Frame,FVector Eye,FVector Direction,bool Flying){
        P->Station.Access=EStationAccess::Away;
        P->ApplyReference(Body);
        P->SystemFlight.bViewingCityApproach=false;
        P->bFlying=Flying;
        Ship->SetPilotAboard(Flying);
        const FVector Position=Frame.TransformPosition(Eye*100.);
        FVector Up=SurveySystem::LocalCm(Body,Position).GetSafeNormal();
        FVector Forward=Frame.TransformVectorNoScale(Direction).GetSafeNormal();
        P->Heading=FVector::VectorPlaneProject(Forward,Up).GetSafeNormal();
        P->Pitch=FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Forward.Dot(Up),-1.,1.)));
        auto Rotation=FRotationMatrix::MakeFromZX(Up,P->Heading).Rotator();
        P->SetActorLocationAndRotation(Position,Rotation);
        P->Camera->SetRelativeRotation(FRotator(P->Pitch,0.,0.));
        if(Flying) Ship->SetActorLocationAndRotation(Position,Rotation);
        P->UpdateSurveyLamp();
    };
    Scene(TEXT("Ship-quarter"),[=](double T){
        FVector Eye=FMath::Lerp(FVector(12.2,-9.2,-.45),FVector(12.,-9.,-.45),T);
        Pose(ESurveyBody::Meridian,Parked,Eye,-Eye,false);
    });
    Scene(TEXT("Ship-boarding"),[=](double T){
        const FVector Eye=FMath::Lerp(FVector(11.,-7.,-.45),FVector(4.6,2.7,-.45),T);
        Pose(ESurveyBody::Meridian,Parked,Eye,FVector(.65,1.28,-.53)-Eye,false);
    });
    Scene(TEXT("Ship-survey-pod"),[=](double T){
        const FVector Eye(2.65-.28*T,-3.28,-.45);
        Pose(ESurveyBody::Meridian,Parked,Eye,FVector(.76,-1.39,-.01)-Eye,false);
    });
    auto Dock=[=](EStationAccess State,FVector Eye,double Yaw,double Pitch){
        P->ApplyReference(ESurveyBody::Meridian);
        P->Station.Access=State;
        P->bFlying=!P->Station.OnFoot();
        P->Station.ShipM=P->bFlying?Eye:FVector::ZeroVector;
        P->Station.WalkerM=Eye;
        P->Station.ViewPitch=Pitch;
        P->Station.ViewYaw=Yaw;
        P->Station.RelativeMS=FVector::ZeroVector;
        P->ApplyStationPose();
    };
    Scene(TEXT("Ship-berth-88m"),[=](double T){ Dock(EStationAccess::Approach,{-88.,1.6*T,.65},0.,0.); });
    Scene(TEXT("Ship-footwell"),[=](double T){ Dock(EStationAccess::Approach,{-88.,1.6,.65},8.*T,-44.*T); });
    Scene(TEXT("Station-lateral-port"),[=](double T){ Dock(EStationAccess::Approach,{-14.,-1.4*T,.22},0.,0.); });
    Scene(TEXT("Station-lateral"),[=](double T){ Dock(EStationAccess::Approach,{-14.,-1.4+2.8*T,.22},0.,0.); });
    Scene(TEXT("Station-final"),[=](double T){ Dock(EStationAccess::Approach,{-14.+12.1*T,.2,0.},0.,0.); });
    for(ASurveyFieldDistrict* District:P->FieldDistricts)
    {
        if(District->Planet()!=ESurveyBody::Rime) continue;
        for(auto Pair:{TPair<double,double>(600.,82.),{126.43,62.3979},{58.15,40.2238}})
        {
            Scene(*FString::Printf(TEXT("Ship-Coldstep-%.0f"),Pair.Key),[=](double T){
                const double H=Pair.Key+(1.-T)*2.;
                const double A=FMath::DegreesToRadians(Pair.Value);
                Pose(ESurveyBody::Rime,District->GetActorTransform(),{0.,0.,H},{FMath::Cos(A),0.,-FMath::Sin(A)},true);
            });
        }
    }
    if(!ShipOnly)
    {
        auto Port=P->Port.Get();
        Scene(TEXT("Meridian-spaceport"),[=](double T){
            Pose(ESurveyBody::Meridian,Port->GetActorTransform(),{-8.+8.*T,0.,2.09},{-65.,78.,32.},false);
        });
        Scene(TEXT("Meridian-loading"),[=](double T){
            const FVector Eye(-15.+4.*T,15.,1.8);
            Pose(ESurveyBody::Meridian,Port->GetActorTransform(),Eye,FVector(-8.,22.,1.9)-Eye,false);
        });
        Scene(TEXT("Meridian-exchange"),[=](double T){
            auto F=P->Exchange->GetActorTransform();
            FVector Eye(1.8,-12.+7.*T,1.75);
            Pose(ESurveyBody::Meridian,F,Eye,FVector(.3,1.9,1.20)-Eye,false);
        });
        TActorIterator<AQuarryBasaltOutcrop> Rocks(World);
        if(!TestTrue(TEXT("Quarry 04 outcrop installed"),bool(Rocks))) return false;
        const FTransform QuarryFrame=Rocks->GetActorTransform();
        Scene(TEXT("Quarry-core"),[=](double T){
            const FVector Eye(-5.+1.2*T,0.,1.7);
            Pose(ESurveyBody::Meridian,QuarryFrame,Eye,FVector(.31,-.094,1.37)-Eye,false);
        });
        Scene(TEXT("Train-platform"),[=](double T){
            const FTransform F=Port->GetActorTransform();
            const FVector Rail=ASurveyPort::RailPoint(0);
            const FVector Eye=Rail+FVector(-13.2+.2*T,16.23,1.75);
            Pose(ESurveyBody::Meridian,F,Eye,Rail+FVector(0.,0.,1.75)-Eye,false);
        });
        Scene(TEXT("Train-door"),[=](double T){
            const FTransform F=Port->GetActorTransform();
            const FVector Rail=ASurveyPort::RailPoint(0);
            const FVector Eye=Rail+FVector(-6.+5.*T,5.20,1.65);
            Pose(ESurveyBody::Meridian,F,Eye,Rail+FVector(0.,1.6,2.1)-Eye,false);
        });
        After(.05f,[=]{Port->RequestTrip(0); P->bRiding=true;});
        auto Train=[=](double Yaw,double Pitch){
            auto* Car=Cast<USceneComponent>(Port->GetDefaultSubobjectByName(TEXT("ExpressCar")));
            auto F=Car->GetComponentTransform();
            FVector Eye=F.InverseTransformPosition(Port->PassengerEye())*.01;
            Pose(ESurveyBody::Meridian,F,Eye,FRotator(Pitch,Yaw,0.).Vector(),false);
        };
        Scene(TEXT("Train-forward"),[=](double T){Train(3.-3.*T,0.);});
        Scene(TEXT("Train-side"),[=](double T){Train(82.+18.*T,-12.);});
        After(.05f,[=]{P->bRiding=false;});
        for(auto District:P->FieldDistricts)
        {
            const auto Body=District->Planet();
            const auto F=District->GetActorTransform();
            const auto Ground=[=](double X,double Y){
                FVector WorldCm=F.TransformPosition(FVector(X,Y,0)*100.);
                FVector Up=SurveySystem::LocalCm(Body,WorldCm).GetSafeNormal();
                return F.InverseTransformPosition(SurveySystem::WorldCm(Body,Up*SurveyTerrain::GroundRadius(Up,Body))).Z*.01;
            };
            FString City=Body==ESurveyBody::Ferrum?TEXT("Redbank"):Body==ESurveyBody::Rime?TEXT("Coldstep"):TEXT("Ashgate");
            Scene(*(City+TEXT("-approach")),[=](double T){
                FVector Eye(-48.+36.*T,-23.,52.-22.*T);
                Pose(Body,F,Eye,FVector(51.,12.,8.)-Eye,true);
            });
            Scene(*(City+TEXT("-walk")),[=](double T){
                double X=1.+47.*T;
                FVector Eye(X,0.,Ground(X,0.)+1.75);
                Pose(Body,F,Eye,FVector(65.,0.,Ground(65.,0.)+1.7)-Eye,false);
            });
            Scene(*(City+TEXT("-counter")),[=](double T){
                double X=57.+7.*T;
                FVector Eye(X,0.,Ground(X,0.)+1.80);
                Pose(Body,F,Eye,FVector(66.60,0.,Ground(65.,0.)+1.12)-Eye,false);
            });
            if(Body==ESurveyBody::Ferrum)
            {
                for(bool Gallery:{false,true})
                    Scene(Gallery?TEXT("Redbank-gallery"):TEXT("Redbank-road"),[=](double T){
                        double X=78.+50.*T,Y=Gallery?2.:12.+.056*(X-65.);
                        Pose(Body,F,{X,Y,Ground(X,Y)+1.75},{1,.01,0},false);
                    });
                Scene(TEXT("Ferrum-WestBench"),[=](double T){Pose(Body,F,{152.019,23.178-.16*(1-T),4.599},{-.000401,.969958,-.243274},false);});
                Scene(TEXT("Ferrum-EastBench"),[=](double T){Pose(Body,F,{173.037,23.248-.16*(1-T),5.096},{.003732,.969784,-.243936},false);});
            }
            if(Body==ESurveyBody::Rime)
            {
                Scene(TEXT("Rime-FirstJunction"),[=](double T){Pose(Body,F,{152.010,25.322-.16*(1-T),6.488},{.001838,.914609,-.404335},false);});
                Scene(TEXT("Rime-SecondJunction"),[=](double T){Pose(Body,F,{167.958,23.990-.16*(1-T),5.742},{.004117,.880854,-.473370},false);});
            }
            if(Body==ESurveyBody::Cinder)
                Scene(TEXT("Cinder-FlowOverlap"),[=](double T){Pose(Body,F,{160.987,23.931-.16*(1-T),4.056},{.001706,.944661,-.328043},false);});
        }
        Scene(TEXT("Station-wait"),[=](double T){Dock(EStationAccess::OuterLock,{6.5,0.,-.2},42.*T,-5.);});
        auto Walk=[=,this](const TCHAR* Id,FVector A,FVector B,double Heading,double EndHeading,double EndPitch=0.){
            auto From=MakeShared<FVector>(A);
            Scene(Id,[=,this](double T){
                const double Turn=FMath::SmoothStep(.40,1.,T);
                const double Yaw=FMath::Lerp(Heading,EndHeading,Turn);
                Dock(EStationAccess::Interior,*From,Yaw,EndPitch*Turn);
                const FVector Target=FMath::Lerp(A,B,T);
                const FVector Actual=P->StationActor->MoveInside(*From,Target);
                *From=Actual;
                if(T>=1.) TestTrue(FString(Id)+TEXT(" reaches its endpoint"),Actual.Equals(B,.04));
                Dock(EStationAccess::Interior,Actual,Yaw,EndPitch*Turn);
            });
        };
        Walk(TEXT("Station-lock-exit"),{6.5,0.,-.2},{16.,0.,-.2},0.,0.);
        Walk(TEXT("Station-turn"),{16.,0.,-.2},{20.6,0.,-.2},0.,90.,-6.);
        Walk(TEXT("Station-archive"),{20.6,0.,-.2},{20.6,10.2,-.2},90.,90.,-20.);
        Walk(TEXT("Station-return-turn"),{20.6,10.2,-.2},{20.6,0.,-.2},-90.,-165.,-4.);
        Walk(TEXT("Station-return-lock"),{20.6,0.,-.2},{6.5,0.,-.2},180.,180.);
    }
    After(.2f,[=]{
        if(Perf)
        {
            FCoreDelegates::OnEndFrame.Remove(Recorder->Handle);
            FString Csv=TEXT("segment,frame_ms\n");
            for(auto& Frame:Recorder->Frames) Csv+=FString::Printf(TEXT("%s,%.5f\n"),*Frame.Key,Frame.Value);
            FFileHelper::SaveStringToFile(Csv,*(Folder/TEXT("RouteFrames.csv")));
        }
        P->Station=FStationVisit{};
        P->bFlying=false;
        P->ApplyReference(ESurveyBody::Meridian);
        Ship->SetPilotAboard(false);
        Ship->SetActorTransform(Parked);
        P->SetActorTransform(Start);
        P->Pitch=0.;
    });
    return true;
}
#endif
