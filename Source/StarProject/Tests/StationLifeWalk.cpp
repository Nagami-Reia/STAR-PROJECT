#include "Misc/AutomationTest.h"
#include "StationLockWalk.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../StationResidence.h"
#include "../StationCity.h"
#include "../SurveyMode.h"
#include "../SurveyOrbitalStation.h"
#include "SurveyTestUI.h"
#include "StationTestAudio.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/TextRenderComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "Widgets/SWindow.h"

namespace
{
using namespace StationLife;
enum class EWalk { Sign, Go, Aisle, Fitting, Stand, Eat, LookOut, Lift, Finish, Train, YardWalk, Sight, Atlas };
struct FStop { EWalk Op; FString Label; FVector At; bool Approach; };
class FStationLifeWalk final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    ASurveyPawn& Pawn;
    ASurveyOrbitalStation& S;
    UStationResidence& R;
    APlayerController& PC;
    TArray<FStop> Route;
    int Leg=0,Phase=0,Zone=0,Frame=0;
    int ChartBefore=0;
    bool Walking=false,F=false,E=false,Film,HUD,Initial=true,DidSave=false,CityRoute=false;
    FStationTestAudio Audio;
    double Age=0.,Dt=0.,Time=0.,MarkTime=0.,StartSpin=0.;
    FTransform Fixed;
    FVector SeatEye,LastAttempt;
    FString Dir,Still,Marks=TEXT("frame,seconds,zone,action\n");
    FString FrameTimes=TEXT("frame,wall_seconds\n");
    FDelegateHandle Hook;
    void Key(FKey K,bool Down) {
        if(PC.IsInputKeyDown(K)!=Down)PC.InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.:0.));
    }
    bool Steer(FVector At,bool Walk,bool Direction=false) {
        const FVector Delta=Direction?At:At-Pawn.GetActorLocation();
        const auto Body=Pawn.GetActorQuat().UnrotateVector(Delta),View=PC.PlayerCameraManager->GetCameraRotation().UnrotateVector(Delta);
        const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(Body.Y,Body.X));
        const double Pitch=FMath::RadiansToDegrees(FMath::Atan2(View.Z,View.Size2D()));
        auto Mouse=[&](FKey K,double V){PC.InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Axis,
            FMath::Clamp(V*.40,-120.*Dt,120.*Dt)/(.07*.16),1));};
        if(Walk && Body.Size2D()<22.)return true;
        Mouse(EKeys::MouseX,Yaw);Mouse(EKeys::MouseY,Pitch);
        if(!Walk)return FMath::Abs(Yaw)<1.2 && FMath::Abs(Pitch)<1.4;
        Walking=FMath::Abs(Yaw)<17.;LastAttempt=At;return false;
    }
    FTransform FrameOfZone() const {return Zone?S.WheelFrame():Fixed;}
    FTransform Deck() const {return MeridianHabitat::DeckFrame(0.,Zone==1?0.:180.)*S.WheelFrame();}
    FVector DeckAt(FVector M) const {return Deck().TransformPosition(M*100.);}
    FVector Lobby(int Stop,double X,double Y) const {
        return S.LandingFrame(Stop).TransformPosition(FVector(X,Y,1.75)*100.);
    }
    void Append(EWalk Operation,FString Text={},FVector P=FVector::ZeroVector,bool Approach=true) {
        Route.Add({Operation,MoveTemp(Text),P,Approach});
    }
    void Aisle() {Append(EWalk::Aisle);}
    void Go(double X,double Y) {Append(EWalk::Go,{},FVector(X,Y,1.75));}
    void Visit(const TCHAR* Id,bool UseApproach=true) {Append(EWalk::Fitting,Id,{},UseApproach);}
    void Sign(const TCHAR* Caption){Append(EWalk::Sign,Caption);}
    void Ride(int To){Append(EWalk::Lift,FString::FromInt(To));}
    void Rail(int To){Append(EWalk::Train,FString::FromInt(To));}
    void Yard(double X,double Y){Append(EWalk::YardWalk,{},FVector(X,Y,1.75));}
    void Look(const TCHAR* Name,FVector Target){Append(EWalk::Sight,Name,Target);}
    void PlanCity(bool Apron) {
        if(Apron){Go(410,150);Go(410,58);}
        Go(410,49);Go(410,44.2);Go(422,44.2);Go(432.05,40.10);Sign(TEXT("MERIDIAN STATION    /    PUBLIC ROUTES"));
        // Walk back to the aisle on this side of the directory before crossing
        // its line. The display case has a solid, three-metre-wide half-span.
        Go(432.05,44.2);Go(438,44.2);Go(439.20,50.2);Append(EWalk::Atlas);Go(438,44.2);
        Sign(TEXT("CENTRAL STATION\nA"));Look(TEXT("central"),{445,50.2,93.1});
        Go(422,44.2);Go(410,44.2);Go(410,51.5);Ride(1);
        Go(92,0);Go(92,-4.6);Go(84.65,-4.6);Sign(TEXT("LANTERN COURT\n22 EAST"));Go(75.,-4.6);
        Sign(TEXT("LANTERN COURT\nLIFT 01"));
        Go(92,-4.6);Go(92,9.6);Visit(TEXT("A22E/CURTAIN01"));
        Go(92,33);Go(98,33);Visit(TEXT("A22E/GARDEN01"));Append(EWalk::LookOut);Append(EWalk::Stand);
        Go(101,59.5);Rail(2);
        Go(98,59.5);Go(94,59.5);Go(94,69.5);Sign(TEXT("KILN MARKET\nFREIGHT"));
        Go(94,92.);Visit(TEXT("B22E/BASALT01"));Go(94,92.);Go(94,120);Go(94,138);
        Go(101.45,136.5);Go(101.45,142.8);
        Visit(TEXT("B22E/TERRACE01"));Look(TEXT("terrace-ship"),{203,2,10});Append(EWalk::Stand);
        Go(102.15,143.);Go(102.15,153.);Yard(110.,0);Yard(113.,0);Yard(113.,-12.);
        Look(TEXT("whole-ship"),{203,2,11});Yard(113.,0);Yard(177.,0);Yard(177.,10.);
        Look(TEXT("section-join"),{196,11,9});Yard(177.,0);Yard(112.,0);Go(100.5,153.);
        Go(94,144);Go(94,81.5);Sign(TEXT("KILN MARKET\nCROSSLINE B"));Go(94,59.5);Go(101,59.5);Rail(1);
        Go(101,59.5);Go(92,59.5);Go(92,0);Ride(0);
        Go(410,51.4);Go(410,57);Go(410,177);Go(417.5,185);Go(405,276);Go(404,295);
        Append(EWalk::Finish);
    }
    FVector CityPoint(FVector P) const {
        return (MeridianHabitat::DeckFrame(P.X,(Zone==1?0.:180.)+FMath::RadiansToDegrees(P.Y/MeridianHabitat::FloorRadius))*S.WheelFrame()).TransformPosition({0,0,P.Z*100.});
    }
    bool Crossline(int To) {
        auto& Line=*S.City;
        const FTransform Platform=MeridianCity::RailFrame(Zone-1)*S.WheelFrame(),Car=Line.TrainFrame();
        auto PlatformPoint=[&](double X,double Y,double Z=1.75){return Platform.TransformPosition(FVector(X,Y,Z)*100.);};
        switch(Phase) {
        case 0:if(Steer(PlatformPoint(-12.9,0),true))++Phase;break;
        case 1:if(Steer(PlatformPoint(-6.6,0),true))++Phase;break;
        case 2:if(Steer(PlatformPoint(-6.6,1.79,1.36),false)){F=true;++Phase;}break;
        case 3:if(Line.OpenAt(Zone))++Phase;break;
        case 4:if(Steer(PlatformPoint(-3.6,0),true))++Phase;break;
        case 5:if(Steer(Car.TransformPosition({0,0,175}),true)){
            Test.TestEqual(TEXT("Walked across the open threshold into the coach"),Pawn.StationRegion(),MeridianCity::PassengerRegion);++Phase;}break;
        case 6:if(Steer(Car.TransformPosition({187,0,143}),false)){F=true;++Phase;}break;
        case 7:if(Steer(Car.TransformPosition({0,-270,175}),true))++Phase;break;
        case 8:Steer(Car.TransformVectorNoScale({-1.,-.28,.08}),false,true);if(Line.OpenAt(To)){Zone=To;++Phase;}break;
        case 9:if(Steer(Car.TransformPosition({0,0,175}),true))++Phase;break;
        case 10:if(Steer(PlatformPoint(-3.75,0),true)) {Test.TestEqual(TEXT("Exited at the named platform"),Pawn.StationRegion(),To);return true;}break;
        }
        return false;
    }
    void BuildRoute() {
        Sign(TEXT("RECEIVING   /   01"));Go(410,51.4);Visit(TEXT("D01/PARCEL01"));Go(410,52);Ride(1);
        Sign(TEXT("A22 EAST"));Aisle();Go(92,-24.6);Sign(TEXT("PERSONAL LOCKERS"));Visit(TEXT("A22E/LOCKER01"));
        Aisle();Go(92,-12.65);Sign(TEXT("SHOWER   /"));Visit(TEXT("A22E/STALL01"));Visit(TEXT("A22E/SHOWER01"));
        Visit(TEXT("A22E/STALL01"),false);Visit(TEXT("A22E/STALL01"),false);
        Visit(TEXT("A22E/SHOWER01"),false);Go(89,-12);
        Aisle();Go(92,-8.9);Visit(TEXT("A22E/BASIN01"));Aisle();Go(92,9.6);
        Visit(TEXT("A22E/CURTAIN01"));Visit(TEXT("A22E/LAMP01"));Visit(TEXT("A22E/BED01"));
        Append(EWalk::Stand);Aisle();Go(92,-1.6);Go(101,-1.6);
        Visit(TEXT("A22E/WINDOW01"));Append(EWalk::LookOut);Append(EWalk::Stand);
        Go(101,-2.);Go(92,0.);Ride(2);
        Sign(TEXT("B22 EAST"));Aisle();Go(92,-43);Sign(TEXT("SERVICE   /   W-17"));Visit(TEXT("B22E/STORES01"));
        Visit(TEXT("B22E/COLD01"));Visit(TEXT("B22E/GALLEYBASIN01"));Visit(TEXT("B22E/TRAYS01"));
        Visit(TEXT("B22E/SERVE01"));Visit(TEXT("B22E/GALLEYWATER01"));
        Aisle();Go(92,10);Sign(TEXT("06   TABLES"));Visit(TEXT("B22E/TABLE01"));Append(EWalk::Eat);Append(EWalk::Stand);
        Aisle();Go(92,19.3);Sign(TEXT("07   RETURN TRAYS"));Visit(TEXT("B22E/RETURN01"));Visit(TEXT("B22E/DISHWASH01"));
        Aisle();Go(92,-1.6);Go(101,-1.6);Visit(TEXT("B22E/WINDOW01"));Append(EWalk::LookOut);Append(EWalk::Stand);
        Go(101,-2.);Go(92,0);Ride(0);Go(410,51.4);Go(410,57);Go(410,177);Append(EWalk::Finish);
    }
    void Record(int32 Width,int32 Height,const TArray<FColor>& Data) {
        const FImageView Image(Data.GetData(),Width,Height);
        if(Film) {
            FrameTimes+=FString::Printf(TEXT("%d,%.7f\n"),Frame,Audio.Elapsed());
            FImageUtils::SaveImageByExtension(*(Dir/TEXT("frames")/FString::Printf(TEXT("%06d.jpg"),Frame++)),Image,90);
        }
        if(!Still.IsEmpty()) {FImageUtils::SaveImageByExtension(*(Dir/(Still+TEXT(".jpg"))),Image,94);Still.Reset();}
    }
    void Advance() {
        const auto& C=Route[Leg];
        UE_LOG(LogTemp,Display,TEXT("Residence walk leg %d op %d %s OK in %.2f s, zone %d"),Leg,int(C.Op),*C.Label,Age,Zone);
        const FString Action=C.Label.Replace(TEXT("\n"),TEXT(" / "));
        if(CityRoute)Marks+=FString::Printf(TEXT("%d,%.3f,%d,%d %s,%.7f\n"),Frame,Time,Zone,int(C.Op),*Action,FPlatformTime::Seconds());
        else Marks+=FString::Printf(TEXT("%d,%.3f,%d,%d %s\n"),Frame,Time,Zone,int(C.Op),*Action);
        ++Leg;Phase=0;Age=0.;MarkTime=Time;
    }
    bool Lift(int To) {
        switch(Phase) {
        case 0:if(Steer(Lobby(Zone,3.40,1.18),true))++Phase;break;
        case 1:if(S.OpenAt(Zone))Phase=3;
            else if(Steer(Lobby(Zone,2.385,1.61)-S.LandingFrame(Zone).GetUnitAxis(EAxis::Z)*33.,false)){F=true;++Phase;}break;
        case 2:if(S.OpenAt(Zone))++Phase;break;
        case 3:if(Steer(Lobby(Zone,3.16,0),true))++Phase;break;
        case 4:if(Steer(S.CarFrame().TransformPosition({-65,0,175}),true))++Phase;break;
        case 5:if(Steer(S.CarFrame().TransformPosition({-162,0,152}),false)){F=true;++Phase;MarkTime=Time;}break;
        case 6:if(Time-MarkTime>.45) {
            if(auto B=SurveyTestUI::FindButton(GEngine->GameViewport->GetWindow().ToSharedRef(),
                 FString::Printf(TEXT("%d    %s"),To+1,MeridianHabitat::Name(To)))){B->SimulateClick();++Phase;}
        }break;
        case 7:Steer(S.CarFrame().TransformPosition({180,0,163}),false);
            if(S.OpenAt(To)){Zone=To;++Phase;}break;
        case 8:if(Steer(Lobby(Zone,3.85,0),true)) {
            Test.TestEqual(TEXT("Physical lift exit reaches selected floor"),Pawn.StationRegion(),Zone?Zone:INDEX_NONE);return true;
        }break;
        }
        return false;
    }
    bool Reading(const FString& Prefix) {
        TInlineComponentArray<UTextRenderComponent*> Signs(&S);
        Signs.Sort([&](const auto& A,const auto& B){return FVector::DistSquared(A.GetComponentLocation(),Pawn.GetActorLocation())<
                FVector::DistSquared(B.GetComponentLocation(),Pawn.GetActorLocation());});
        for(auto* T:Signs)if(T->IsVisible() && T->Text.ToString().StartsWith(Prefix) &&
            FVector::DistSquared(T->GetComponentLocation(),Pawn.GetActorLocation())<FMath::Square(1600.)) {
            const FVector At=T->GetComponentLocation();
            if(CityRoute && T->GetForwardVector().Dot((Pawn.GetActorLocation()-At).GetSafeNormal())<.22)continue;
            if(!Steer(At,false))return false;
            FVector2D Pixel;
            if(!PC.ProjectWorldLocationToScreen(At,Pixel))continue;
            FHitResult Hit;
            if(S.GetWorld()->LineTraceSingleByChannel(Hit,Pawn.GetActorLocation(),At,ECC_Visibility) &&
                FVector::DistSquared(Hit.ImpactPoint,At)>FMath::Square(26.))continue;
            if(CityRoute) {
                if(Phase==0){MarkTime=Time;++Phase;}
                if(Time-MarkTime<.85)return false;
            }
            Test.AddInfo(TEXT("Visible world sign: ")+T->Text.ToString().Replace(TEXT("\n"),TEXT(" / ")));
            Still=FString::Printf(TEXT("%02d-directory"),Leg);return true;
        }
        return false;
    }
    bool Fitting(const FStop& Step) {
        const FDevice* D=R.Layout().Find(*Step.Label);
        if(!D){Test.AddError(TEXT("Missing addressed fitting ")+Step.Label);return true;}
        const auto FrameOf=FrameOfZone();
        if(Phase==0) {
            if(!Step.Approach || Steer(FrameOf.TransformPosition(D->Approach),true))++Phase;
        } else if(Phase==1) {
            if(!Steer(FrameOf.TransformPosition(D->Touch),false))return false;
            const FVector Eye=FrameOf.InverseTransformPosition(Pawn.GetActorLocation());
            const auto* Found=R.Focus(Zone,Eye,FrameOf.InverseTransformVectorNoScale(PC.PlayerCameraManager->GetCameraRotation().Vector()));
            if(!Found || Found->Id!=D->Id)return false;
            F=true;MarkTime=Time;++Phase;
        } else if(Time-MarkTime>.82) {
            const auto& State=R.SavedState();bool Correct=true;
            if(D->Action==EAction::Parcel)Correct=State.FilterLocation==TEXT("IN TRANSIT");
            if(D->Action==EAction::Stock)Correct=State.FilterLocation==D->Id;
            if(D->Action==EAction::Curtain || D->Action==EAction::Reading || D->Action==EAction::Locker)Correct=R.Setting(D->Id);
            if(D->Action==EAction::Reading)Correct&=!R.Setting(TEXT("A22E/LAMP02"));
            if(D->Action==EAction::Hands)Correct=State.HandsClean;
            if(D->Action==EAction::Door && !R.Setting(D->Id))Correct&=R.CabinFilterHz()<3500.f;
            if(D->Action==EAction::Shower && Step.Approach)Correct=State.Shower==D->Id;
            if(D->Action==EAction::Tray)Correct=State.Tray==EStationTray::Clean && State.TraySource==D->Id;
            if(D->Action==EAction::Serve)Correct=State.Tray==EStationTray::Served;
            if(D->Action==EAction::Return)Correct=State.Tray==EStationTray::None && State.TraySource.IsNone();
            if(D->Action==EAction::Sit || D->Action==EAction::Dine || D->Action==EAction::Rest)Correct=State.Seat==D->Id;
            Test.TestTrue(TEXT("Physical F interaction: ")+Step.Label,Correct);
            if(D->Action==EAction::Rest || D->Action==EAction::Shower || D->Action==EAction::Serve || D->Action==EAction::Dine || D->Action==EAction::Sit)
                Still=FString::Printf(TEXT("%02d-%s"),Leg,*Step.Label.Replace(TEXT("/"),TEXT("-")));
            if(D->Action==EAction::Dine && FParse::Param(FCommandLine::Get(),TEXT("ResidenceSave"))) {
                DidSave=Pawn.WriteCheckpoint();
                Test.TestTrue(TEXT("Separate profile saves seated hot meal"),DidSave);
                FFileHelper::SaveStringToFile(FString::Printf(TEXT("%.5f"),State.ClockSeconds),*(Dir/TEXT("saved-meal.txt")));
            }
            return true;
        }
        return false;
    }
public:
    FStationLifeWalk(FAutomationTestBase& T,ASurveyPawn& P,ASurveyOrbitalStation& Station,bool IsCity=false,bool Apron=false)
        :Test(T),Pawn(P),S(Station),R(*Station.Residence),PC(*CastChecked<APlayerController>(P.GetController())),
         Film(FParse::Param(FCommandLine::Get(),TEXT("StationLifeFilm"))),HUD(PC.GetHUD()->bShowHUD),Fixed(S.GetActorTransform()) {
        FParse::Value(FCommandLine::Get(),TEXT("HabitatOutput="),Dir);
        CityRoute=IsCity;
        if(IsCity){PlanCity(Apron);Marks=TEXT("frame,seconds,zone,action,wall_clock\n");}else BuildRoute();
        IFileManager::Get().MakeDirectory(*(Dir/TEXT("frames")),true);
        Hook=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FStationLifeWalk::Record);
        if(Film)Test.TestTrue(TEXT("Game master mix ready for the film"),Audio.Start(&Pawn,260.f));
    }
    ~FStationLifeWalk() {
        UGameViewportClient::OnScreenshotCaptured().Remove(Hook);
        Key(EKeys::W,false);Key(EKeys::F,false);Key(EKeys::E,false);Key(EKeys::F8,false);
        PC.GetHUD()->bShowHUD=HUD;
        FFileHelper::SaveStringToFile(Marks,*(Dir/TEXT("walk.csv")));
        if(Film)FFileHelper::SaveStringToFile(FrameTimes,*(Dir/TEXT("frame-times.csv")));
    }
    bool Update() override {
        Dt=Pawn.GetWorld()->GetDeltaSeconds();Age+=Dt;Time+=Dt;Walking=F=E=false;
        if(Initial){Initial=false;if(HUD)Key(EKeys::F8,true);return false;}
        Key(EKeys::F8,false);
        if(Leg>=Route.Num()) {
            if(Film)Audio.Finish(Dir/TEXT("StationMix.wav"),Test);return true;
        }
        const auto Step=Route[Leg];
        const double RailLimit=3.*(MeridianCity::RideSeconds+2.*MeridianCity::GateSeconds)+MeridianCity::DwellSeconds+35.;
        const bool FixedWalk=Step.Op==EWalk::Go && Zone==0;
        if(Age>(Step.Op==EWalk::Train?RailLimit:Step.Op==EWalk::Lift?85.:FixedWalk?66.:32.)) {
            const auto LE=FrameOfZone().InverseTransformPosition(Pawn.GetActorLocation());
            const auto* D=R.Layout().Find(*Step.Label);
            const auto Dirn=FrameOfZone().InverseTransformVectorNoScale(PC.PlayerCameraManager->GetCameraRotation().Vector());
            const auto* Focus=R.Focus(Zone,LE,Dirn);
            Test.AddError(FString::Printf(TEXT("Leg %d op %d %s phase %d, region %d, eye %s, target distance %.2f cm, focus %s, notice %s"),
                Leg,int(Step.Op),*Step.Label,Phase,Pawn.StationRegion(),*(Zone?Deck().InverseTransformPosition(Pawn.GetActorLocation())*.01:LE*.01).ToString(),
                D?FVector::Dist(LE,D->Touch):FVector::Dist(LastAttempt,Pawn.GetActorLocation()),Focus?*Focus->Id.ToString():TEXT("-"),*Pawn.Notice));
            Still=TEXT("blocked");FScreenshotRequest::RequestScreenshot(false);Leg=Route.Num();return false;
        }
        bool Done=false;
        FKey Valve;
        if(FixedWalk && WaitForStationLock(S,Pawn.GetActorLocation(),Step.At.Y<Fixed.InverseTransformPosition(Pawn.GetActorLocation()).Y*.01,
            [&](FKey K){Valve=K;})) {
            Key(EKeys::W,false);Key(EKeys::F,Valve==EKeys::F);Key(EKeys::G,Valve==EKeys::G);return false;
        }
        Key(EKeys::G,false);
        switch(Step.Op) {
        case EWalk::Atlas:
            if(Phase==0 && Steer(Fixed.TransformPosition(FVector(440.64,50.2,91.48)*100.),false)){
                ChartBefore=S.City->ChartSelection();F=true;++Phase;MarkTime=Time;
            }else if(Phase==1 && Time-MarkTime>.75) {
                Test.TestTrue(TEXT("F advances the public chart to another actual atlas body"),S.City->ChartSelection()!=ChartBefore);
                Still=TEXT("live-atlas");Done=true;
            }
            break;
        case EWalk::Sign:Done=Reading(Step.Label);break;
        case EWalk::Go:Done=Steer(Zone?(CityRoute?CityPoint(Step.At):DeckAt(Step.At)):Fixed.TransformPosition(FVector(Step.At.X,Step.At.Y,91.775)*100.),true);break;
        case EWalk::Train:Done=Crossline(FCString::Atoi(*Step.Label));break;
        case EWalk::YardWalk:Done=Steer((MeridianCity::YardFrame()*S.WheelFrame()).TransformPosition(Step.At*100.),true);break;
        case EWalk::Sight:{
            FTransform Site=Zone?MeridianCity::YardFrame()*S.WheelFrame():Fixed;
            if(Steer(Site.TransformPosition(Step.At*100.),false)) {
                if(Phase==0){MarkTime=Time;++Phase;}
                if(Time-MarkTime>1.8){Still=Step.Label;Done=true;}
            }break;}
        case EWalk::Aisle:{
            const FVector P=Deck().InverseTransformPosition(Pawn.GetActorLocation())*.01;
            Done=Steer(DeckAt({92.,P.Y,1.75}),true);break;
        }
        case EWalk::Fitting:Done=Fitting(Step);break;
        case EWalk::Lift:Done=Lift(FCString::Atoi(*Step.Label));break;
        case EWalk::Eat:
            if(Phase==0){E=true;++Phase;}else if(Age>.7){Test.TestTrue(TEXT("Seated E consumes the served meal"),R.SavedState().Tray==EStationTray::Used);Done=true;}break;
        case EWalk::Stand:
            if(Phase==0){F=true;++Phase;}else if(Age>.7) {
                Test.TestTrue(TEXT("Rose onto assigned deck"),R.SavedState().Seat.IsNone() && Pawn.StationRegion()==Zone);
                Done=true;
            }break;
        case EWalk::LookOut:
            if(Phase==0){StartSpin=S.SpinRadians();SeatEye=S.WheelFrame().InverseTransformPosition(Pawn.GetActorLocation());++Phase;}
            Steer(Deck().TransformVectorNoScale(Age<2.?FVector(1.,-.32,.16):FVector(1.,.38,.08)),false,true);
            if(Age>4.2) {
                const FVector View=PC.PlayerCameraManager->GetCameraLocation();
                const FVector Sky=View+Deck().GetUnitAxis(EAxis::X)*840.;
                FHitResult Pane;
                Test.TestFalse(TEXT("Seated eye has a clear sight line through the lower pressure window"),
                    Pawn.GetWorld()->LineTraceSingleByChannel(Pane,View,Sky,ECC_Visibility));
                Test.TestTrue(TEXT("Window seat remains fixed during free look and rotation"),
                    FVector::Dist(SeatEye,S.WheelFrame().InverseTransformPosition(Pawn.GetActorLocation()))<.3 &&
                    FMath::Abs(FMath::FindDeltaAngleRadians(StartSpin,S.SpinRadians()))>.25);Done=true;
            }break;
        case EWalk::Finish:
            Test.TestTrue(TEXT("Uninterrupted route returned to the fixed Dock 01 with navigation HUD hidden"),
                 Pawn.StationRegion()==INDEX_NONE && Fixed.Equals(S.GetActorTransform(),.001) && !PC.GetHUD()->bShowHUD &&
                 Fixed.InverseTransformPosition(Pawn.GetActorLocation()).Y>17600.);
            Still=TEXT("return-dock");Done=true;break;
        }
        if(Done)Advance();
        if(DidSave && FParse::Param(FCommandLine::Get(),TEXT("ResidenceStopAtMeal")))Leg=Route.Num();
        Key(EKeys::W,Walking);Key(EKeys::F,F);Key(EKeys::E,E);
        if(Film || !Still.IsEmpty())FScreenshotRequest::RequestScreenshot(Step.Op==EWalk::Lift && Phase==6);
        return false;
    }
};
}
void EnqueueStationCityVisit(FAutomationTestBase& Test,ASurveyPawn& P,ASurveyOrbitalStation& S,bool Apron) {
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FStationLifeWalk>(Test,P,S,true,Apron));
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationCityWalkTest,"StarProject.Orbit.StationCityWalk",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FStationCityWalkTest::RunTest(const FString&) {
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> S(W);
    auto* P=Cast<ASurveyPawn>(W->GetFirstPlayerController()->GetPawn());if(!S || !P || !S->City->Ready())return false;
    P->TeleportDeveloper(S->GetActorTransform().TransformPosition(FVector(410,177,91.775)*100.),-S->GetActorRightVector());
    EnqueueStationCityVisit(*this,*P,**S,true);return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationLifeWalkTest,"StarProject.Orbit.StationLifeWalk",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FStationLifeWalkTest::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> S(W);
    auto* P=Cast<ASurveyPawn>(W->GetFirstPlayerController()->GetPawn());if(!S || !P || !S->Residence->Ready())return false;
    P->TeleportDeveloper(S->GetActorTransform().TransformPosition(FVector(410,59,91.775)*100.),-S->GetActorRightVector());
    S->Residence->Restore(FStationLifeState());
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FStationLifeWalk>(*this,*P,**S));return true;
}
#endif
