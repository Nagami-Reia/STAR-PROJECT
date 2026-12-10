#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "HabitatTransit.h"
#include "StationLockWalk.h"
#include "SurveyTestUI.h"
#include "../MeridianHabitat.h"
#include "../SurveyMode.h"
#include "../SurveyOrbitalStation.h"
#include "../SurveyPort.h"
#include "../SurveyTerrain.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SWindow.h"

namespace
{
using namespace MeridianHabitat;

struct FViews
{
    FString Dir,Still,Clip;
    int Frame=0;
    bool Film=FParse::Param(FCommandLine::Get(),TEXT("HabitatFilm"));
    FDelegateHandle Handle;
    FViews() {
        Dir=FPaths::ProjectSavedDir()/TEXT("GravityHabitats");
        FParse::Value(FCommandLine::Get(),TEXT("HabitatOutput="),Dir);
        IFileManager::Get().MakeDirectory(*Dir,true);
        Handle=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FViews::Save);
    }
    ~FViews() {UGameViewportClient::OnScreenshotCaptured().Remove(Handle);}
    void Save(int32 W,int32 H,const TArray<FColor>& Data) {
        const FImageView Image(Data.GetData(),W,H);
        if(!Still.IsEmpty()) {FImageUtils::SaveImageByExtension(*(Dir/(Still+TEXT(".jpg"))),Image,94);Still.Reset();}
        if(!Clip.IsEmpty()) FImageUtils::SaveImageByExtension(*(Dir/Clip/FString::Printf(TEXT("%05d.jpg"),Frame++)),Image,92);
    }
    void Shot(const TCHAR* Id,bool WithUI=false) {Still=Id; FScreenshotRequest::RequestScreenshot(WithUI);}
    void Start(const TCHAR* Id) {
        if(Film) {Clip=Id;Frame=0;IFileManager::Get().MakeDirectory(*(Dir/Clip),true);}
    }
    void Pump() {if(!Clip.IsEmpty()) FScreenshotRequest::RequestScreenshot(false);}
};

class FExteriorWatch final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    ASurveyOrbitalStation& Station;
    APlayerController& PC;
    ACameraActor* Camera;
    AActor* Previous;
    FTransform Fixed,Initial;
    bool HUD,Started=false,Finished=false;
    double Elapsed=0.;
    FViews Views;
public:
    FExteriorWatch(FAutomationTestBase& T,ASurveyOrbitalStation& S,APlayerController& C):Test(T),Station(S),PC(C) {
        Fixed=S.GetActorTransform(); Previous=C.GetViewTarget(); HUD=C.GetHUD()->bShowHUD; C.GetHUD()->bShowHUD=false;
        Camera=S.GetWorld()->SpawnActor<ACameraActor>();
        Camera->GetCameraComponent()->SetFieldOfView(78.f);
        const FVector Eye(4520,1920,890);
        Camera->SetActorTransform(FTransform(FRotationMatrix::MakeFromXZ(-Eye,FVector::ZAxisVector).ToQuat(),Eye*100.)*Fixed);
        PC.SetViewTarget(Camera);
    }
    bool Update() override {
        const double Dt=Station.GetWorld()->GetDeltaSeconds();Elapsed+=Dt;
        if(Finished) {
            if(!Views.Still.IsEmpty() && Elapsed<2.) return false;
            Test.TestTrue(TEXT("Exterior viewport delivered the final frame"),Views.Still.IsEmpty());
            PC.SetViewTarget(Previous);PC.GetHUD()->bShowHUD=HUD;Camera->Destroy();return true;
        }
        if(!Started && Elapsed>.65) {Started=true;Elapsed=0.;Initial=Station.WheelFrame();Views.Start(TEXT("exterior-motion"));Views.Shot(TEXT("exterior-start"));}
        else if(Started && Elapsed>=8.) {
            const FVector Start=Initial.InverseTransformVectorNoScale(Station.WheelFrame().GetUnitAxis(EAxis::Y));
            const double Delta=FMath::Atan2(Start.Z,Start.Y),Measured=Delta/Elapsed;
            Test.TestTrue(TEXT("Dock-side view: +Y (screen left) moves down and -Y moves up"),Delta<0. && Delta>-.8);
            Test.TestTrue(TEXT("Measured centrifugal acceleration at the actual deck is 9.81 m/s2"),
                FMath::IsNearlyEqual(Measured*Measured*FloorRadius,9.81,.06));
            Test.TestTrue(TEXT("Spindle and city datum remain fixed during rotation"),Fixed.Equals(Station.GetActorTransform(),.001));
            Test.AddInfo(FString::Printf(TEXT("Measured rotor %.7f rad/s, %.4f rpm, period %.3f s, deck %.4f m/s2"),
                Measured,-Measured*60./(2*UE_DOUBLE_PI),-2*UE_DOUBLE_PI/Measured,Measured*Measured*FloorRadius));
            Views.Shot(TEXT("exterior-end"));Finished=true;Elapsed=0.;return false;
        }
        Views.Pump();return false;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHabitatWindowTest,"StarProject.Orbit.HabitatGlazing",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FHabitatWindowTest::RunTest(const FString&)
{
    using namespace MeridianHabitat;
    auto* W=GEngine->GameViewport->GetWorld(); TActorIterator<ASurveyOrbitalStation> It(W);
    TActorIterator<ASurveyPort> Port(W); if(!It || !Port) return false;
    auto& S=**It; const auto Frame=S.WheelFrame();
    const FVector City=Port->StationExit(true).GetSafeNormal();
    TestTrue(TEXT("Station datum is 220 km above civic centre"),S.GetActorLocation().Equals(
        City*(SurveyTerrain::GroundRadius(City)+22000000.),.02));
    auto* Glass=S.WindowMesh(); auto* Section=Glass->GetProcMeshSection(0);
    if(!TestNotNull(TEXT("Cooked two-sided pressure glazing"),Section) || !TestNotNull(TEXT("Glass material"),Glass->GetMaterial(0)))return false;
    const double Reference=2000.*FMath::DegreesToRadians(132.);
    for(int Sector=0;Sector<2;++Sector) for(double Face : {-1.,1.}) for(int Row=0;Row<3;++Row) {
        const double Center=180.*Sector,Bottom=Sill+Row*RowPitch,Mid=FloorRadius-Bottom-.5*WindowHeight;
        double Low=DBL_MAX,High=-DBL_MAX;
        for(const auto& V:Section->ProcVertexBuffer) {
            const FVector P=V.Position*.01;
            if(P.X*Face<0 || (Sector==0?P.Y<0:P.Y>0))continue;
            const double R=FMath::Sqrt(P.Y*P.Y+P.Z*P.Z);
            if(FMath::Abs(R-Mid)<2.45) {Low=FMath::Min(Low,R);High=FMath::Max(High,R);}
        }
        TestEqual(TEXT("Window height from rendered vertices (m)"),High-Low,4.5,.006);
        auto Clear=[&](double Deg) {
            const FVector P=Radial(Center+Deg)*Mid;
            auto X=[&](double Axial){return Frame.TransformPosition((P+FVector(Axial*Face,0,0))*100.);};
            FHitResult Ray;
            return !W->LineTraceSingleByChannel(Ray,X(103.5),X(350.),ECC_Visibility,FCollisionQueryParams(NAME_None,true)) &&
                Glass->LineTraceComponent(Ray,X(103.5),X(107.),FCollisionQueryParams(NAME_None,true));
        };
        double ArcLength=0.;
        for(double L=-HalfArc;L<HalfArc;L+=FloorStep) {
            const double M=L+.5*FloorStep;
            if(!Clear(M)) continue;
            double Ends[2];
            for(int Side=0;Side<2;++Side) {
                double Edge=L+Side*FloorStep,Inside=M;
                if(!Clear(Edge)) for(int I=0;I<8;++I) {
                    const double Probe=(Edge+Inside)*.5;
                    if(Clear(Probe)) Inside=Probe;else Edge=Probe;
                } else Inside=Edge;
                Ends[Side]=Inside;
            }
            ArcLength+=Mid*FMath::DegreesToRadians(Ends[1]-Ends[0]);
        }
        AddInfo(FString::Printf(TEXT("Half %c, axial face %+.0f, window %d: %.1f m clear of %.1f m outer arc (%.2f%%), height %.3f m"),
            Sector?'B':'A',Face,Row+1,ArcLength,Reference,100.*ArcLength/Reference,High-Low));
        TestTrue(TEXT("Each individual band clears 85 percent of the entire half-disc outer arc"),ArcLength>.85*Reference);
        const FVector R=Radial(Center+.25)*Mid;
        FHitResult Body;
        TestTrue(TEXT("Transparent pressure pane physically blocks a shoulder"),
            W->SweepSingleByChannel(Body,Frame.TransformPosition((R+FVector(102.*Face,0,0))*100.),
            Frame.TransformPosition((R+FVector(108.*Face,0,0))*100.),FQuat::Identity,ECC_GameTraceChannel1,
            FCollisionShape::MakeSphere(31.f)) && Body.GetComponent()==Glass);
    }
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FExteriorWatch>(*this,S,*W->GetFirstPlayerController()));
    return true;
}

namespace
{
enum class EVisit { Gallery, CallPlate, Call, WaitOpen, Align, Board, Panel, Choose, Ride, Exit,
    Window, Aim, Watch, Jump, ReturnAlongGlass, Quarters, SeeQuarters, Bypass, Cross, Opposite,
    CrossBack, ClearCar, ReturnCall, Finish, Promenade, Settle, ReturnGallery, ReturnApron };
class FResidenceVisit final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    ASurveyPawn& Pawn;
    ASurveyOrbitalStation& Station;
    APlayerController& PC;
    EVisit Step=EVisit::Gallery;
    int From=0,To=1;
    double Age=0.,Dt=0.,WatchAngle=0.,Peak=0.,MinOnTrip=DBL_MAX,RouteLength=0.;
    FVector LocalEye,PreviousCar;
    FQuat LocalView;
    FTransform Fixed;
    bool Walking=false,SawClose=false,SawTravel=false,SawOpening=false,SealedView=false;
    bool CalledFromOtherStop=false,EmptyCarTravelled=false;
    bool CheckSaving=false;
    FViews Views;
    void Next(EVisit S) {
        UE_LOG(LogTemp,Display,TEXT("Habitat route %d -> %d stop %d region %d after %.2fs"),int(Step),int(S),From,Pawn.StationRegion(),Age);
        Step=S;Age=0.;
    }
    void Key(FKey K,bool Down) {
        if(PC.IsInputKeyDown(K)!=Down)
            PC.InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.:0.));
    }
    bool Look(FVector D,bool Move) {
        const FVector Body=Pawn.GetActorQuat().UnrotateVector(D);
        const FVector View=PC.PlayerCameraManager->GetCameraRotation().UnrotateVector(D);
        const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(Body.Y,Body.X));
        const double Pitch=FMath::RadiansToDegrees(FMath::Atan2(View.Z,View.Size2D()));
        auto Axis=[&](FKey K,double A){PC.InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Axis,
            FMath::Clamp(A*.32,-105.*Dt,105.*Dt)/(.07*.16),1));};
        Axis(EKeys::MouseX,Yaw);Axis(EKeys::MouseY,Pitch);
        if(!Move)return FMath::Abs(Yaw)<.9 && FMath::Abs(Pitch)<.9;
        if(Body.Size2D()<23.)return true;
        Walking=FMath::Abs(Yaw)<20.;return false;
    }
    bool Go(FVector At) {return Look(At-Pawn.GetActorLocation(),true);}
    FVector Lobby(double X,double Y,double Z=EyeM) const {return Station.LandingFrame(From).TransformPosition(FVector(X,Y,Z)*100.);}
    FVector Deck(double X,double Angle=0.,double Along=0.,double Z=EyeM) const {
        const double Center=From==1?0.:180.;
        return (DeckFrame(X,Center+Angle)*Station.WheelFrame()).TransformPosition(FVector(0,Along,Z)*100.);
    }
    FVector InWheel() const {return Station.WheelFrame().InverseTransformPosition(Pawn.GetActorLocation())*.01;}
    double BootHeight() const {const FVector P=InWheel();return FloorRadius-FMath::Sqrt(P.Y*P.Y+P.Z*P.Z)-EyeM;}
    FString Suffix() const { return From==1?TEXT("A"):TEXT("B"); }
    void CheckCheckpoint(const FTransform& Frame) {
        if(!CheckSaving) return;
        const int Region=Pawn.StationRegion();
        const FVector Eye=Frame.InverseTransformPosition(Pawn.GetActorLocation());
        if(!Test.TestTrue(TEXT("Save in an isolated residential test profile"),Pawn.WriteCheckpoint())) return;
        Pawn.TeleportDeveloper(Fixed.TransformPosition(FVector(410,59,91.775)*100.),-Fixed.GetUnitAxis(EAxis::Y));
        Test.TestTrue(TEXT("Reload restores the passenger to the same moving frame and position"),
            Pawn.ContinueCheckpoint() && Pawn.StationRegion()==Region &&
            Frame.InverseTransformPosition(Pawn.GetActorLocation()).Equals(Eye,.2));
    }
public:
    FResidenceVisit(FAutomationTestBase& T,ASurveyPawn& P,ASurveyOrbitalStation& S):Test(T),Pawn(P),Station(S),
        PC(*CastChecked<APlayerController>(P.GetController())),Fixed(S.GetActorTransform()) {
        FString Profile;
        CheckSaving=FParse::Param(FCommandLine::Get(),TEXT("HabitatCheckpoints")) &&
            FParse::Value(FCommandLine::Get(),TEXT("SurveyTestProfile="),Profile) && !Profile.IsEmpty();
    }
    bool Update() override {
        Dt=Pawn.GetWorld()->GetDeltaSeconds();Age+=Dt;Walking=false;
        if(Age>85.) {
            const FVector L=Station.LandingFrame(From).InverseTransformPosition(Pawn.GetActorLocation())*.01;
            Test.AddError(FString::Printf(TEXT("Visit timed out at leg %d from %d to %d, phase %d region %d, landing-local %s, rotor-local %s"),
                int(Step),From,To,int(Station.LiftPhase()),Pawn.StationRegion(),*L.ToString(),*InWheel().ToString()));
            Key(EKeys::W,false);Key(EKeys::F,false);Key(EKeys::SpaceBar,false);return true;
        }
        bool Interact=false,Hop=false;
        FKey LockKey;
        if((Step==EVisit::Gallery || Step==EVisit::ReturnApron) && WaitForStationLock(Station,Pawn.GetActorLocation(),
           Step==EVisit::Gallery,[&](FKey K){LockKey=K;})) {
            Key(EKeys::W,false);Key(EKeys::F,LockKey==EKeys::F);Key(EKeys::G,LockKey==EKeys::G);
            return false;
        }
        Key(EKeys::G,false);
        switch(Step) {
        case EVisit::Gallery:
            if(Go(Fixed.TransformPosition(FVector(410,52,91.775)*100.))) Next(EVisit::CallPlate);break;
        case EVisit::CallPlate: if(Go(Lobby(3.35,1.14))) Next(EVisit::Call);break;
        case EVisit::Call:
            if(From==0 && Age<=Dt*1.2) Views.Shot(TEXT("receiving-call"));
            if(Station.OpenAt(From)) Next(EVisit::Align);
            else if(Age>.2) {
                CalledFromOtherStop=Station.LiftStop()!=From; EmptyCarTravelled=false;
                Interact=true;Next(EVisit::WaitOpen);
            }break;
        case EVisit::WaitOpen:
            if(CalledFromOtherStop && Station.LiftPhase()==EStationLiftPhase::Travelling) {
                EmptyCarTravelled=true;
                FHitResult Door;
                Test.TestTrue(TEXT("Landing stays physically sealed while the empty lift approaches"),
                    Pawn.GetWorld()->LineTraceSingleByChannel(Door,Lobby(3.2,0,1.6),Lobby(1.5,0,1.6),ECC_Visibility) && Door.GetActor()==&Station);
            }
            if(Station.OpenAt(From)) {
                if(CalledFromOtherStop) Test.TestTrue(TEXT("Called an empty lift from another landing"),EmptyCarTravelled);
                Next(EVisit::Align);
            }break;
        case EVisit::Align: if(Go(Lobby(3.15,0))) Next(EVisit::Board);break;
        case EVisit::Board:
            if(Go(Station.CarFrame().TransformPosition({-60,0,175}))) {
                Test.TestEqual(TEXT("Passenger crossed the open physical threshold on foot"),Pawn.StationRegion(),0);
                CheckCheckpoint(Station.CarFrame());
                Next(EVisit::Panel);
            }break;
        case EVisit::Panel:
            if(Look(Station.CarFrame().TransformPosition({-162,0,152})-Pawn.GetActorLocation(),false) && Age>.4) {
                Interact=true;Next(EVisit::Choose);
            }break;
        case EVisit::Choose:
            if(From==Dock && Age>=.1 && Age-Dt<.1) Views.Shot(TEXT("lift-directory"),true);
            if(Age>.3) {
                if(auto Button=SurveyTestUI::FindButton(GEngine->GameViewport->GetWindow().ToSharedRef(),
                    FString::Printf(TEXT("%d    %s"),To+1,MeridianHabitat::Name(To)))) {
                    Button->SimulateClick();SawClose=SawTravel=SawOpening=false;MinOnTrip=DBL_MAX;RouteLength=0.;
                    if(From==Dock) Views.Start(TEXT("transfer-motion"));
                    PreviousCar=Station.CarFrame().GetLocation(); Next(EVisit::Ride);
                }
            }break;
        case EVisit::Ride: {
            const auto Phase=Station.LiftPhase();
            const auto Car=Station.CarFrame();
            const bool FacingDoor=Look(Car.TransformPosition({189,22,162})-Pawn.GetActorLocation(),false);
            SawClose|=Phase==EStationLiftPhase::Closing;
            SawOpening|=Phase==EStationLiftPhase::Opening;
            if(Phase==EStationLiftPhase::Travelling) {
                if(FacingDoor && !SealedView && From==Dock) {Views.Shot(TEXT("sealed-lift"));SealedView=true;}
                SawTravel=true;
                const FVector Eye=Car.InverseTransformPosition(Pawn.GetActorLocation());
                MinOnTrip=FMath::Min(MinOnTrip,Eye.Z);
                Test.TestTrue(TEXT("Passenger stays inside the moving car"),FMath::Abs(Eye.X)<191. && FMath::Abs(Eye.Y)<231. && FMath::Abs(Eye.Z-175.)<.15);
                FHitResult Door;
                Test.TestTrue(TEXT("Moving car presents a physical closed door"),Pawn.GetWorld()->LineTraceSingleByChannel(Door,
                    Car.TransformPosition({80,0,161}),Car.TransformPosition({215,0,161}),ECC_Visibility) && Door.GetActor()==&Station);
            }
            const FVector Now=Station.CarFrame().GetLocation();
            RouteLength+=FVector::Dist(PreviousCar,Now)*.01; PreviousCar=Now;
            if(Station.OpenAt(To)) {
                Test.TestTrue(TEXT("Doors closed, car physically travelled and reopened at its selected stop"),
                    SawClose && SawTravel && SawOpening && MinOnTrip>174. && RouteLength>1700.);
                Test.AddInfo(FString::Printf(TEXT("Lift %d -> %d travelled %.1f m with passenger before opening"),From,To,RouteLength));
                From=To;Next(EVisit::Exit);
            }break;
        }
        case EVisit::Exit:
            if(Go(Lobby(3.75,0))) {
                Views.Clip.Reset();
                Test.TestEqual(TEXT("Walked out onto selected landing"),Pawn.StationRegion(),From==0?INDEX_NONE:From);
                Next(From==0?EVisit::ReturnGallery:EVisit::Promenade);
            }break;
        case EVisit::Promenade: if(Go(Deck(94.7))) Next(EVisit::Window);break;
        case EVisit::Window: if(Go(Deck(96.5,3.08))) Next(EVisit::Aim);break;
        case EVisit::Aim: {
            const auto Bay=DeckFrame(96.5,(From==1?0.:180.)+3.08)*Station.WheelFrame();
            if(Look(Bay.TransformVectorNoScale({1.,-.38,.21}),false) && Age>.7) Next(EVisit::Settle);
            break;
        }
        case EVisit::Settle:
            // Sample the view after the final simulated mouse input has been consumed.
            if(Age>.35) {
                LocalEye=InWheel(); LocalView=Station.WheelFrame().GetRotation().Inverse()*PC.PlayerCameraManager->GetCameraRotation().Quaternion();
                WatchAngle=Station.SpinRadians();
                if(From==1) Views.Start(TEXT("window-motion"));
                Views.Shot(*(TEXT("window-")+Suffix()+TEXT("-start")));Next(EVisit::Watch);
            }break;
        case EVisit::Watch:
            if(Age>=8.) {
                const auto View=Station.WheelFrame().GetRotation().Inverse()*PC.PlayerCameraManager->GetCameraRotation().Quaternion();
                const double Turn=FMath::Abs(FMath::FindDeltaAngleRadians(WatchAngle,Station.SpinRadians()));
                Test.TestTrue(TEXT("Window, feet and gaze are steady in the rotating room"),FVector::Dist(LocalEye,InWheel())<.025 &&
                    FMath::RadiansToDegrees(View.AngularDistance(LocalView))<.22);
                Test.TestTrue(TEXT("Fixed exterior turns relative to the passenger's window"),Turn>.53 && Turn<.64);
                Test.AddInfo(FString::Printf(TEXT("Window %s: exterior rotates %.2f deg in %.2f s, room-local eye drift %.3f cm, gaze drift %.4f deg"),
                    *Suffix(),FMath::RadiansToDegrees(Turn),Age,FVector::Dist(LocalEye,InWheel())*100.,FMath::RadiansToDegrees(View.AngularDistance(LocalView))));
                Views.Shot(*(TEXT("window-")+Suffix()+TEXT("-end")));Views.Clip.Reset();Peak=0.;Next(EVisit::Jump);
            }break;
        case EVisit::Jump:
            Hop=Age<=Dt*1.5;Peak=FMath::Max(Peak,BootHeight());
            if(Age>1.3) {
                Test.AddInfo(FString::Printf(TEXT("Habitat %s: jump apex %.3f m, returned height %.3f m"),*Suffix(),Peak,BootHeight()));
                Test.TestTrue(TEXT("450 cm/s jump follows one-g arc and lands on the rotating floor"),
                    Peak>.97 && Peak<1.09 && FMath::Abs(BootHeight())<.035);
                Next(EVisit::ReturnAlongGlass);
            }break;
        case EVisit::ReturnAlongGlass: if(Go(Deck(96.5))) Next(EVisit::Quarters);break;
        case EVisit::Quarters: if(Go(Deck(94.6,0.,7.6))) Next(EVisit::SeeQuarters);break;
        case EVisit::SeeQuarters:
            if(Look(Deck(86.15,0.,11.,1.40)-Pawn.GetActorLocation(),false) && Age>.8) {
                CheckCheckpoint(Station.WheelFrame());
                Views.Shot(*(TEXT("quarters-")+Suffix()));Next(EVisit::Bypass);
            }break;
        case EVisit::Bypass: if(Go(Deck(88.,0.,-4.2))) Next(EVisit::Cross);break;
        case EVisit::Cross: if(Go(Deck(76.,0.,-4.2))) Next(EVisit::Opposite);break;
        case EVisit::Opposite:
            if(Go(Deck(-102.6))) {
                Test.TestTrue(TEXT("Opposite axial observation gallery accessible across the concourse"),InWheel().X< -102.);
                Views.Shot(*(TEXT("opposite-face-")+Suffix())); Next(EVisit::CrossBack);
            }break;
        case EVisit::CrossBack: if(Go(Deck(76.,0.,-4.2))) Next(EVisit::ClearCar);break;
        case EVisit::ClearCar: if(Go(Deck(88.,0.,-4.2))) Next(EVisit::ReturnCall);break;
        case EVisit::ReturnCall:
            To=From==1?2:0;Next(EVisit::CallPlate);break;
        case EVisit::ReturnGallery:
            if(Go(Fixed.TransformPosition(FVector(410,51.4,91.775)*100.)))Next(EVisit::ReturnApron);break;
        case EVisit::ReturnApron:
            if(Go(Fixed.TransformPosition(FVector(410,177.,91.775)*100.)))Next(EVisit::Finish);break;
        case EVisit::Finish:
            Test.TestTrue(TEXT("Round trip crossed the Dock 01 gantry back onto the fixed apron"),
                Pawn.StationRegion()==INDEX_NONE && Fixed.Equals(Station.GetActorTransform(),.001) &&
                Fixed.InverseTransformPosition(Pawn.GetActorLocation()).Y>17600.);
            if(Age<=Dt*1.5) Views.Shot(TEXT("return-dock"));
            if(Age>.2) {Key(EKeys::W,false);return true;}break;
        }
        Key(EKeys::W,Walking);Key(EKeys::F,Interact);Key(EKeys::SpaceBar,Hop);
        Views.Pump();return false;
    }
};
}

void EnqueueHabitatVisit(FAutomationTestBase& Test,ASurveyPawn& Pawn,ASurveyOrbitalStation& Station)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FResidenceVisit>(Test,Pawn,Station));
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHabitatTransitTest,"StarProject.Orbit.ResidentialLift",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FHabitatTransitTest::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> It(W);
    auto* Pilot=Cast<ASurveyPawn>(W->GetFirstPlayerController()->GetPawn());
    if(!It || !Pilot) return false;
    // Fast interior fixture. DockArrival -HabitatVisit uses the identical
    // walk from a real landing, without repositioning the passenger.
    Pilot->TeleportDeveloper(It->GetActorTransform().TransformPosition(FVector(410,59,91.775)*100.),
        -It->GetActorRightVector());
    It->RestoreLanding(MeridianHabitat::HabitatB);
    EnqueueHabitatVisit(*this,*Pilot,**It);
    return true;
}
#endif
