#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyOrbitalStation.h"
#include "../SurveyVessel.h"
#include "../MeridianBerth.h"
#include "../MeridianHabitat.h"
#include "SurveyTestUI.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/RectLightComponent.h"
#include "GameFramework/HUD.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SWindow.h"

namespace
{
struct FBerthPictures {
    FString Dir,Pending;
    FDelegateHandle Handle;
    FBerthPictures() {
        Dir=FPaths::ProjectSavedDir()/TEXT("StationBerthing");
        FParse::Value(FCommandLine::Get(),TEXT("HabitatOutput="),Dir);
        IFileManager::Get().MakeDirectory(*Dir,true);
        Handle=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FBerthPictures::Receive);
    }
    ~FBerthPictures(){UGameViewportClient::OnScreenshotCaptured().Remove(Handle);}
    void Shot(const TCHAR* Name) {Pending=Name;FScreenshotRequest::RequestScreenshot(false);}
    void Receive(int32 W,int32 H,const TArray<FColor>& Data) {
        if(!Pending.IsEmpty()){FImageUtils::SaveImageByExtension(*(Dir/(Pending+TEXT(".jpg"))),FImageView(Data.GetData(),W,H),94);Pending.Reset();}
    }
};
void Key(APlayerController& PC,FKey K,bool On) {
    if(PC.IsInputKeyDown(K)!=On)PC.InputKey(FInputKeyEventArgs::CreateSimulated(K,On?IE_Pressed:IE_Released,On?1.f:0.f));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationAirlockTest,"StarProject.Orbit.StationAirlock",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FStationAirlockTest::RunTest(const FString&)
{
    using namespace MeridianBerth;
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> It(W);
    auto* P=Cast<ASurveyPawn>(W->GetFirstPlayerController()->GetPawn());if(!It || !P)return false;
    auto* S=*It;auto* PC=W->GetFirstPlayerController();
    const auto Fixed=S->GetActorTransform();auto Photos=MakeShared<FBerthPictures>();
    auto Place=[=](double Y){P->TeleportDeveloper(Fixed.TransformPosition(FVector(410.,Y,91.775)*100.),Fixed.GetUnitAxis(EAxis::X));};
    S->RestoreAirlock(0.,false);Place(OutsideGate);
    S->SetAirlockTarget(true);
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
        [=,this,Step=0,Age=0.,Previous=0.]() mutable {
        Age+=W->GetDeltaSeconds();const double Pa=S->LockPressure();bool F=false,G=false;
        if(Age>35.){AddError(TEXT("Airlock cycle timeout ")+S->AirlockReadout());return true;}
        if(S->LockDoor(false)>.001 && S->LockDoor(true)>.001){AddError(TEXT("Both gates unsealed simultaneously"));return true;}
        if((S->LockDoor(true)>.001 && Pa<CabinPa-.1) || (S->LockDoor(false)>.001 && Pa>.1)) {AddError(TEXT("Door opened across pressure difference"));return true;}
        auto Next=[&]{++Step;Age=0.;};
        if(Step==0 && Age>.5) {
            TestTrue(TEXT("Occupant in outer threshold holds open the leaf at exterior pressure"),S->LockDoor(false)==1. && Pa==0.);
            Place((InsideGate+OutsideGate)*.5);Next();
        } else if(Step==1 && Pa>42000.) {
            if(Previous<=42000.) {
                Photos->Shot(TEXT("Airlock-Filling"));TestTrue(TEXT("Gas pressure rises with both doors shut"),Pa>Previous && S->LockDoor(true)==0. && S->LockDoor(false)==0.);
            }
            if(Pa>72000.) {G=true;Next();}
        } else if(Step==2 && Pa<20000.) {
            TestTrue(TEXT("G reverses the active fill valve"),!S->LockInteriorTarget() && Pa<Previous);
            F=true;Next();
        } else if(Step==3 && S->LockDoor(true)==1.) {
            TestEqual(TEXT("F equalizes to habitat pressure"),Pa,CabinPa);G=true;Next();
        } else if(Step==4 && Pa>12000. && Pa<32000.) {Photos->Shot(TEXT("Airlock-Venting"));Next();}
        else if(Step==5 && S->LockDoor(false)==1.) {
            TestEqual(TEXT("Exterior deck is accessible only after venting"),Pa,0.);
            TestTrue(TEXT("Station stays at its city datum"),S->GetActorTransform().Equals(Fixed,.001));
            Key(*PC,EKeys::F,false);Key(*PC,EKeys::G,false);P->ResetDeveloperPosition();return true;
        }
        Key(*PC,EKeys::F,F);Key(*PC,EKeys::G,G);Previous=Pa;return false;
    }));return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationBerthingTest,"StarProject.Orbit.StationBerthing",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FStationBerthingTest::RunTest(const FString&)
{
    using namespace MeridianBerth;
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> It(W);
    auto* PC=W->GetFirstPlayerController();auto* P=Cast<ASurveyPawn>(PC->GetPawn());if(!P || !It)return false;
    auto* S=*It;const auto Fixed=S->GetActorTransform();auto Photos=MakeShared<FBerthPictures>();
    auto Start=[=](int Port,FVector Off,FRotator Tilt) {
        P->ClearBerth();P->CancelTransit();P->StopQuantum();P->bFlying=true;P->bInCabin=false;P->bWingsExtended=P->bHatchOpen=false;
        P->AccessPose=P->WingDeployment=0.f;P->SetDeckStatus(EDeckStatus::Flight);
        P->PositionDockPilot(FTransform(Tilt,ShipCentre(Port)+Off*100.)*Fixed);
        P->UpdateVesselMechanisms(0.f);P->UpdateViewMount();
    };
    Start(0,{1.12,3.2,.45},FRotator(0,3.,0));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
        [=,this,Step=0,Age=0.,Inspection=static_cast<ACameraActor*>(nullptr),ViewAge=0.,Shot=0,HadHUD=false]() mutable {
        const double Dt=W->GetDeltaSeconds();Age+=Dt;
        const auto Eye=Fixed.InverseTransformPosition(P->GetActorLocation())*.01;
        const auto Hull=P->Ship->GetActorTransform();
        const auto ShipEye=Hull.InverseTransformPosition(P->GetActorLocation())*.01;
        const auto A=Measure(Step<19?0:1,Fixed,Hull,P->HullVelocity);
        TSet<FKey> Keys;
        auto Next=[&]{AddInfo(FString::Printf(TEXT("Stage %d complete at %.2fs"),Step,Age));++Step;Age=0.;};
        auto Select=[&](int Stop) {
            if(auto Button=SurveyTestUI::FindButton(GEngine->GameViewport->GetWindow().ToSharedRef(),
                FString::Printf(TEXT("%d    %s"),Stop+1,MeridianHabitat::Name(Stop)))){Button->SimulateClick();return true;}return false;
        };
        if(Age>44.) {
            AddError(FString::Printf(TEXT("Stage %d timeout: eye %s ship-eye %s error %s region %d captured %d auto %d lift %d msg %s"),
                Step,*Eye.ToString(),*ShipEye.ToString(),*A.Error.ToString(),P->WheelRegion,P->ClampedPort,P->AutoPort,S->LiftStop(),*P->Notice));
            Photos->Shot(TEXT("Berth-Blocked"));return true;
        }
        switch(Step) {
        case 0: if(Age<.35)Keys.Add(EKeys::N);else if(P->NavigationPanel.IsValid()){
            TestEqual(TEXT("Short N opens navigation with no docking request"),P->AutoPort,INDEX_NONE);P->CloseNavigation();Next();}break;
        case 1:
            if(Age<.1)Photos->Shot(TEXT("Manual-Docking-HUD"));
            Keys.Add(EKeys::LeftAlt);Keys.Add(EKeys::A);
            if(P->Notice.Contains(TEXT("rejected"))) {TestEqual(TEXT("Misaligned physical contact rejected"),P->ClampedPort,INDEX_NONE);Next();}break;
        case 2: {
            if(FMath::Abs(A.Attitude.Yaw)>.25)PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX,IE_Axis,
                FMath::Clamp(-A.Attitude.Yaw*.42,-60.*Dt,60.*Dt)/(.07*.45),1));
            Keys.Add(EKeys::LeftAlt);
            if(FMath::Abs(A.Error.X)>.13)Keys.Add(A.Error.X>0?EKeys::S:EKeys::W);
            if(FMath::Abs(A.Error.Z)>.09)Keys.Add(A.Error.Z>0?EKeys::LeftControl:EKeys::SpaceBar);
            if(A.AxesReady() && FMath::Abs(A.Attitude.Yaw)<.4 && FMath::Abs(A.Error.X)<.16 && FMath::Abs(A.Error.Z)<.13)Next();
            break;}
        case 3:
            Keys.Add(EKeys::LeftAlt);if(P->ClampedPort==INDEX_NONE)Keys.Add(EKeys::A);
            else if(S->BridgeWalkable(0)) {
                if(!Inspection) {
                    Inspection=W->SpawnActor<ACameraActor>();
                    const auto Q=FRotationMatrix::MakeFromXZ({-4.,.13,-1.65},FVector::ZAxisVector).ToQuat();
                    Inspection->SetActorTransform(FTransform(Q,Sill(0)+FVector(400,101,270))*Fixed);
                    Inspection->GetCameraComponent()->SetFieldOfView(68);
                    HadHUD=PC->GetHUD()->bShowHUD;PC->GetHUD()->bShowHUD=false;PC->SetViewTarget(Inspection);
                }
                ViewAge+=Dt;
                if(ViewAge<.72)break;
                if(Shot==0){Photos->Shot(TEXT("Berth-Mated"));++Shot;break;}
                if(!Photos->Pending.IsEmpty())break;
                if(Shot==1) {
                    const auto Q=FRotationMatrix::MakeFromXZ({0,1.,-.145},FVector::ZAxisVector).ToQuat();
                    Inspection->SetActorTransform(FTransform(Q,Sill(0)+FVector(0,-194,155))*Fixed);
                    Inspection->GetCameraComponent()->SetFieldOfView(76);
                    ++Shot;ViewAge=0.;break;
                }
                if(Shot==2){Photos->Shot(TEXT("Berth-Threshold"));++Shot;break;}
                PC->SetViewTarget(P);PC->GetHUD()->bShowHUD=HadHUD;Inspection->Destroy();
                const auto* Lamp=FindObjectFast<URectLightComponent>(S,TEXT("BridgeLight0"));
                TestTrue(TEXT("Extended bridge lights its own sill"),Lamp && Lamp->IsVisible() && Lamp->Intensity>0.f);
                for(double Y:{.04,1.,1.985,2.125,2.31,2.48}) {
                    const FVector Centre=Sill(0)+FVector(0,Y*100.,100.);
                    auto Contact=[&](FVector Delta) {
                        FHitResult ContactHit;
                        return W->LineTraceSingleByChannel(ContactHit,Fixed.TransformPosition(Centre),
                            Fixed.TransformPosition(Centre+Delta),ECC_GameTraceChannel1);
                    };
                    TestTrue(*FString::Printf(TEXT("Continuous threshold at %.3f m"),Y),Contact({0,0,-123}));
                    if(Y<=2.31)TestTrue(*FString::Printf(TEXT("Sealed bridge at %.3f m"),Y),
                        Contact({132,0,0}) && Contact({-132,0,0}) && Contact({0,0,148}));
                }
                TestEqual(TEXT("Manual thrust captured axial dock without holding N"),P->ClampedPort,0);
                TestTrue(TEXT("Freight billing stops while latched at the axial port"),
                    P->Contracts().Get().Schema != 0 && P->Contracts().Get().ActiveTrip.Id == 0);
                FString Profile;
                if(FParse::Value(FCommandLine::Get(),TEXT("SurveyTestProfile="),Profile))TestTrue(TEXT("Saved hard dock restores its collar and pilot"),
                    P->WriteCheckpoint() && P->ContinueCheckpoint() && P->ClampedPort==0 && S->BridgeWalkable(0));
                Keys.Add(EKeys::X);Next();}break;
        case 4: if(P->InCabin()) {
            if(ShipEye.X>2.27)Keys.Add(EKeys::S);else Next();}break;
        case 5: if(Eye.Y>120.12)Keys.Add(EKeys::A);else {
            TestTrue(TEXT("Walked through the real port hatch, bridge and collar into axial lobby"),!P->InCabin() && Eye.Z<25.85 && Eye.Z>25.61);
            TestTrue(TEXT("Restoring a hard dock and walking into the station do not start a trip"),
                P->Contracts().Get().ActiveTrip.Id == 0);
            Photos->Shot(TEXT("Axial-Lobby"));Next();}break;
        case 6: if(Eye.X>276.0)Keys.Add(EKeys::S);else {Keys.Add(EKeys::F);Next();}break;
        case 7: if(S->OpenAt(MeridianHabitat::AxialHub))Next();break;
        case 8: if(P->WheelRegion!=0 || P->WheelEye.X>-55.)Keys.Add(EKeys::S);else {Keys.Add(EKeys::F);Next();}break;
        case 9: if(P->NavigationPanel.IsValid() && Select(MeridianHabitat::HabitatA))Next();break;
        case 10: if(S->OpenAt(MeridianHabitat::HabitatA)) {Keys.Add(EKeys::W);if(P->WheelRegion==1)Next();}break;
        case 11: if(P->WheelRegion!=0 || P->WheelEye.X>-55.)Keys.Add(EKeys::S);else {Keys.Add(EKeys::F);Next();}break;
        case 12: if(P->NavigationPanel.IsValid() && Select(MeridianHabitat::AxialHub))Next();break;
        case 13: if(S->OpenAt(MeridianHabitat::AxialHub)){Keys.Add(EKeys::W);if(P->WheelRegion==INDEX_NONE && Eye.X>=PortX(0)-.07)Next();}break;
        case 14: if(!P->InCabin())Keys.Add(EKeys::D);else {TestTrue(TEXT("Returned across collar and reboarded the same ship"),P->ClampedPort==0);Next();}break;
        case 15: if(ShipEye.Y<-.15)Keys.Add(EKeys::D);else if(ShipEye.X<4.16)Keys.Add(EKeys::W);else {Keys.Add(EKeys::F);Next();}break;
        case 16: if(P->IsFlying()){Keys.Add(EKeys::N);if(P->bReleasing)Next();}break;
        case 17: if(P->ClampedPort==INDEX_NONE) {
            const auto* Lamp=FindObjectFast<URectLightComponent>(S,TEXT("BridgeLight0"));
            TestTrue(TEXT("Stowed bridge light is off"),Lamp && !Lamp->IsVisible());
            TestTrue(TEXT("Released ship clears the stowed gangway"),S->CollarStowed(0) && A.Error.Y>9.5);Next();}break;
        case 18: Start(1,{9.,49.,3.4},FRotator(6.,17.,-8.));Next();break;
        case 19: Keys.Add(EKeys::N);if(P->AutoPort==1)Next();break;
        case 20: if(P->AutoPort!=INDEX_NONE)Keys.Add(EKeys::W);else Next();break;
        case 21: Keys.Add(EKeys::N);if(P->AutoPort==1)Next();break;
        case 22: if(P->ClampedPort==1 && S->BridgeWalkable(1)) {
            TestTrue(TEXT("Long N captured the tender port at the correct position and orientation"),
                A.Error.Size()<.001 && Hull.GetRotation().AngularDistance(Fixed.GetRotation())<.0001);
            TestTrue(TEXT("Unused port remains physically sealed"),S->CollarStowed(0));Photos->Shot(TEXT("Tender-Hard-Dock"));Next();}break;
        case 23: if(Age>.35){Keys.Add(EKeys::X);Next();}break;
        case 24: if(P->InCabin()) {
            if(ShipEye.X>2.27)Keys.Add(EKeys::S);else Next();}break;
        case 25: if(Eye.Y>120.12)Keys.Add(EKeys::A);else {
            TestTrue(TEXT("Walked from the tender through the second passage"),!P->InCabin() &&
                FMath::Abs(Eye.X-PortX(1))<.3 && FMath::Abs(Eye.Z-HubFloor-1.75)<.05);
            Photos->Shot(TEXT("Tender-Arrival"));Next();}break;
        case 26: if(!P->InCabin())Keys.Add(EKeys::D);else {
            TestEqual(TEXT("Reboarded the tender through its extended bridge"),P->ClampedPort,1);
            TestTrue(TEXT("Axial hall remains on the original datum throughout both trips"),Fixed.Equals(S->GetActorTransform(),.001));
            Next();}break;
        default: if(Age>.25){P->ResetDeveloperPosition();return true;}
        }
        for(auto K:{EKeys::N,EKeys::W,EKeys::S,EKeys::D,EKeys::A,EKeys::LeftAlt,EKeys::LeftControl,EKeys::SpaceBar,EKeys::X,EKeys::F})
            Key(*PC,K,Keys.Contains(K));
        return false;
    }));return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAxialPassagesTest,"StarProject.Orbit.AxialPassages",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FAxialPassagesTest::RunTest(const FString&)
{
    using namespace MeridianBerth;
    auto* W=GEngine->GameViewport->GetWorld();TActorIterator<ASurveyOrbitalStation> It(W);
    if(!It)return false;
    auto* Station=*It;
    auto* Glass=FindObjectFast<UProceduralMeshComponent>(Station,TEXT("AxialPressureGlass"));
    auto* Shell=FindObjectFast<UProceduralMeshComponent>(Station,TEXT("AxialPassageShell"));
    if(!TestNotNull(TEXT("Fixed pressure glazing"),Glass) || !TestNotNull(TEXT("Axial hull"),Shell))return false;
    TestTrue(TEXT("Passage and window parent is the fixed hub"),Glass->GetAttachParent()==Station->GetRootComponent() &&
             Shell->GetAttachParent()==Station->GetRootComponent());
    TestEqual(TEXT("Axial hull has the cooked satin composite"),GetNameSafe(Shell->GetMaterial(0)),FString(TEXT("M_AxialComposite")));
    TestTrue(TEXT("Pressure glass shares the observation window material"),
        Glass->GetMaterial(0) && Glass->GetMaterial(0)==Station->WindowMesh()->GetMaterial(0));
    const auto* Panes=Glass->GetProcMeshSection(0);
    if(!Panes || !TestEqual(TEXT("36 side panes and a single panorama"),Panes->ProcIndexBuffer.Num(),37*8*3))return false;
    const FTransform Fixed=Station->GetActorTransform();
    auto World=[&](FVector P){return Fixed.TransformPosition((P+FVector(0,0,HubFloor))*100.);};
    auto Trace=[&](FVector From,FVector To,ECollisionChannel Channel=ECC_GameTraceChannel1) {
        FHitResult Hit;W->LineTraceSingleByChannel(Hit,World(From),World(To),Channel);return Hit.GetComponent();
    };
    auto CheckWindow=[&](FVector Centre,FVector Normal,FVector Along,double Width,double Height) {
        for(double U:{-.43,0.,.43}) {
            const auto P=Centre+Along*(Width*U);
            if(Trace(P-Normal*.48,P+Normal*.48)!=Glass || Trace(P-Normal*.48,P+Normal*.48,ECC_Visibility))
                AddError(TEXT("Window must stop bodies and pass sight lines at ")+P.ToString());
        }
        for(double U:{-1.,1.}) {
            const FVector Corner=Centre+Along*(U*(Width*.5-.08))+FVector(0,0,Height*.5-.08);
            if(Trace(Corner-Normal*.48,Corner+Normal*.48)!=Shell)AddError(TEXT("Missing cut corner ")+Corner.ToString());
        }
    };
    for(int Port=0;Port<PortCount;++Port) {
        const double X=PortX(Port);
        TestEqual(TEXT("Face to mating datum in metres"),Sill(Port).Y*.01-LobbyFaceY,75.);
        for(double D:{-1.,1.})for(int Bay=0;Bay<WindowBays;++Bay)
            CheckWindow({X+D*1.65,BayY(Bay),SideGlassZ},{D,0,0},{0,1,0},SideGlassWidth,SideGlassHeight);
        FHitResult Hit;
        for(double DX:{-.71,0.,.71})if(W->SweepSingleByChannel(Hit,World({X+DX,LobbyFaceY-1.,1.05}),
            World({X+DX,CollarY-.75,1.05}),Fixed.GetRotation(),ECC_GameTraceChannel1,FCollisionShape::MakeCapsule(32.,90.)))
            AddError(TEXT("Passage obstructed at ")+Fixed.InverseTransformPosition(Hit.ImpactPoint).ToString());
        for(double Y=LobbyFaceY-.96;Y<CollarY-.3;Y+=.125) {
            const FVector At(X,Y,1.75);
            if(Trace(At,{X,Y,-.12})!=Shell || Station->GravityAt(World(At)).Zone!=ESurveyGravity::Dock)
                { AddError(TEXT("Unsupported step ")+At.ToString());break; }
        }
        if(Trace({X,CollarY-.62,1.6},{X,CollarY+.50,1.6})==nullptr)AddError(TEXT("Unoccupied collar has no shutter"));
    }
    CheckWindow({295.,LobbyFaceY,GalleryGlassZ},{0,1,0},{1,0,0},GalleryGlassWidth,GalleryGlassHeight);
    struct FShot {const TCHAR* Name;FVector Eye,Target;float Fov;};
    static const FShot Views[]={
        {TEXT("Axial-Overview"),{260,239,20},{295,172,1.2},61},
        {TEXT("Axial-Panorama"),{295,148,4.5},{295,126,1.62},72},
        {TEXT("Axial-Cladding"),{294,184,5.6},{282,170,.92},72},
        {TEXT("Axial-Walk"),{282.36,193,1.7},{281.74,180,1.52},86},
        {TEXT("Axial-Gallery"),{295,117.8,1.75},{295,126,1.94},101},
        {TEXT("Axial-Collars"),{295,219,5.2},{295,201,1.25},90},
        {TEXT("Axial-Sill"),{278,207,2.6},{282,200,1.46},46},
        {TEXT("Axial-Supports"),{307,206,-9.5},{286,159,-4},66}
    };
    auto* PC=W->GetFirstPlayerController();auto* Previous=PC->GetViewTarget();
    auto* Camera=W->SpawnActor<ACameraActor>();const bool Hud=PC->GetHUD()->bShowHUD;
    PC->GetHUD()->bShowHUD=false;PC->SetViewTarget(Camera);
    auto Photos=MakeShared<FBerthPictures>();
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
        [=,this,Index=0,Age=0.,Sent=false]() mutable {
            if(Index==UE_ARRAY_COUNT(Views) || Age>5.) {
                if(Age>5.)AddError(TEXT("Missing rendered view"));
                PC->SetViewTarget(Previous);PC->GetHUD()->bShowHUD=Hud;Camera->Destroy();return true;
            }
            const auto& V=Views[Index];
            if(Age==0.) {
                const auto Q=FRotationMatrix::MakeFromXZ(V.Target-V.Eye,FVector::ZAxisVector).ToQuat();
                Camera->SetActorTransform(FTransform(Q,(V.Eye+FVector(0,0,HubFloor))*100.)*Fixed);
                Camera->GetCameraComponent()->SetFieldOfView(V.Fov);
            }
            Age+=W->GetDeltaSeconds();
            if(!Sent && Age>.75){Photos->Shot(V.Name);Sent=true;}
            else if(Sent && Photos->Pending.IsEmpty()){++Index;Age=0.;Sent=false;}
            return false;
        }));
    return true;
}
#endif
