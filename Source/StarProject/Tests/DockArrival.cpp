#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyMode.h"
#include "../SurveyOrbitalStation.h"
#include "StationLockWalk.h"
#include "../MeridianStationMesh.h"
#include "../SurveyTerrain.h"
#include "../SurveyVessel.h"
#include "SurveyFlightFixture.h"
#include "HabitatTransit.h"
#include "StationCityFilm.h"
void EnqueueStationCityVisit(FAutomationTestBase&,ASurveyPawn&,ASurveyOrbitalStation&,bool);
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "DynamicRHI.h"
#include "RenderTimer.h"
#include "RHIStats.h"
#include "UnrealClient.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <dxgi1_4.h>
#include <d3d12.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
// Drive the normal pawn from its new-game spawn. Every displacement and change
// of attitude is a consequence of a player input, including both hatch crossings.
enum class EStep {
    Start, Door, Open, In, Seat, Board, Climb, Charge, Launch, Quantum, Release,
    Outboard, Entry, Offset, FinalFix, FinalLook, Glide, OverPad, Settle, Leave,
    Aisle, Hatch, Unlatch, Stairs, Lane, Crosswalk, Gantry, Look, Threshold,
    Gallery, GalleryLook, EnterRoom, RoomLook, Desk, ExitLook, WalkBack, Finish
};
const TCHAR* StepNames[]={TEXT("start"),TEXT("door"),TEXT("open"),TEXT("in"),TEXT("seat"),TEXT("board"),
    TEXT("climb"),TEXT("charge"),TEXT("launch"),TEXT("quantum"),TEXT("release"),TEXT("outboard"),TEXT("entry"),
    TEXT("offset"),TEXT("final-fix"),TEXT("final-look"),TEXT("glide"),TEXT("over-pad"),TEXT("settle"),TEXT("leave"),
    TEXT("aisle"),TEXT("hatch"),TEXT("unlatch"),TEXT("stairs"),TEXT("lane"),TEXT("crosswalk"),TEXT("gantry"),
    TEXT("look"),TEXT("threshold"),TEXT("gallery"),TEXT("gallery-look"),TEXT("enter-room"),TEXT("room-look"),
    TEXT("desk"),TEXT("exit-look"),TEXT("walk-back"),TEXT("finish")};
static_assert(UE_ARRAY_COUNT(StepNames)==int(EStep::Finish)+1);

class FDockArrivalRun final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    ASurveyPawn& Pawn;
    APlayerController& PC;
    AActor& Ship;
    FTransform Station;
    ASurveyOrbitalStation& OrbitalStation;
    EStep Step=EStep::Start;
    TSet<FKey> Held,NextKeys;
    double Age=0.,Dt=0.,Previous=0.;
    FString Dir,Shot,Data=TEXT("step,wall_ms,gpu_ms,local_mib,ship_x,ship_y,ship_z,eye_x,eye_y,eye_z\n");
    bool Film=false,Measure=false,Offset=false,Recording=false,CloseRecorded=false,CityArrival=false;
    bool ClearedReceivingDoor=false;
    int Captures=0,Sample=0;
    double Memory=-1.;
    double WorstFootHeightError=0., WorstInteriorErrorCm=0.;
    double WorstSeatErrorCm=0.;
    FDelegateHandle Handle;
#if PLATFORM_WINDOWS
    IDXGIAdapter3* Adapter=nullptr;
#endif
    FVector Local(FVector P) const {return Station.InverseTransformPosition(P)*.01;}
    FVector World(FVector M) const {return Station.TransformPosition(M*100.);}
    void Axis(FKey K,double Degrees,double Sensitivity)
    {
        const double Mouse=FMath::Clamp(Degrees,-80.*Dt,80.*Dt)/(.07*Sensitivity);
        PC.InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Axis,Mouse,1));
    }
    bool Face(FVector Direction,bool Level=false)
    {
        const FVector LocalDir=Ship.GetActorQuat().UnrotateVector(Direction.GetSafeNormal());
        const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(LocalDir.Y,LocalDir.X));
        const double Pitch=FMath::RadiansToDegrees(FMath::Atan2(LocalDir.Z,LocalDir.Size2D()));
        Axis(EKeys::MouseX,Yaw,.45); Axis(EKeys::MouseY,Pitch,.45);
        double Roll=0.;
        const double RollRate=FSurveyFlightFixture::RollRate(Pawn);
        if(Level) {
            const FVector Up=Ship.GetActorQuat().UnrotateVector(Station.GetUnitAxis(EAxis::Z));
            Roll=FMath::RadiansToDegrees(FMath::Atan2(Up.Y,Up.Z));
            double FreeRoll=RollRate;
            const double Residual=Roll-SurveyFlight::Roll(FreeRoll,0,1.);
            if(FMath::Abs(Residual)>FMath::Max(1.45,45.*Dt)) NextKeys.Add(Residual>0.?EKeys::E:EKeys::Q);
        }
        return FMath::Abs(Yaw)<.35 && FMath::Abs(Pitch)<.22 && FMath::Abs(Roll)<1.9 && (!Level || FMath::Abs(RollRate)<3.);
    }
    bool Fly(FVector Target,double Tolerance)
    {
        const FVector Delta=World(Target)-Ship.GetActorLocation();
        const double Distance=Delta.Size()*.01;
        FVector Velocity=FSurveyFlightFixture::Velocity(Pawn);
        const double Speed=Velocity.Size()*.01;
        if(Distance<Tolerance) return Tolerance>=1. || Speed<1.;
        Face(Delta);
        if(Ship.GetActorForwardVector().Dot(Delta.GetSafeNormal())>.98) {
            // Reserve the distance needed to coast down from the current speed
            // before changing from cruise to normal or precision thrust.
            const double Limit=Pawn.CruiseLimitMS((Ship.GetActorLocation().Size()-SurveyTerrain::MeanRadius)*.01);
            const double Stop=SurveyFlight::Thrust(Velocity,FVector::ZeroVector,Limit,false,false,60.).Size()*.01+Speed*Dt;
            NextKeys.Add(EKeys::W);
            if(Distance>180.+Stop) NextKeys.Add(EKeys::LeftShift);
            else if(Distance<5.+Stop) NextKeys.Add(EKeys::LeftAlt);
        }
        return false;
    }
    bool OnFoot(FVector Target,bool Walk)
    {
        const FVector Eye=Pawn.GetActorLocation();
        if(Walk && WaitForStationLock(OrbitalStation,Eye,Target.Y<Local(Eye).Y,[&](FKey K){NextKeys.Add(K);}))return false;
        const FVector Direction=World(Target)-PC.PlayerCameraManager->GetCameraLocation();
        const FVector Relative=Pawn.GetActorQuat().UnrotateVector(Direction);
        const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(Relative.Y,Relative.X));
        const FVector InView=PC.PlayerCameraManager->GetCameraRotation().UnrotateVector(Direction);
        const double Pitch=FMath::RadiansToDegrees(FMath::Atan2(InView.Z,InView.Size2D()));
        // The camera manager publishes the preceding view. Damp the closed loop
        // to avoid alternating pitch around a stationary walking observation.
        Axis(EKeys::MouseX,Yaw*.32,.16); Axis(EKeys::MouseY,Pitch*.32,.16);
        if(!Walk) return FMath::Abs(Yaw)<1. && FMath::Abs(Pitch)<1.;
        if(Relative.Size2D()<55.) return true;
        if(FMath::Abs(Yaw)<22.) NextKeys.Add(EKeys::W);
        return false;
    }
    void Apply()
    {
        for(FKey K:Held) if(!NextKeys.Contains(K)) PC.InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Released,0.));
        for(FKey K:NextKeys) if(!Held.Contains(K)) PC.InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Pressed,1.));
        Held=NextKeys;
    }
    void SaveImage(int32 W,int32 H,const TArray<FColor>& Pixels)
    {
        const FImageView View(Pixels.GetData(),W,H);
        if(!Shot.IsEmpty()) {
            if(!FImageUtils::SaveImageByExtension(*(Dir/(Shot+TEXT(".jpg"))),View,95)) Test.AddError(TEXT("Failed saving dock still"));
            Shot.Reset();
        }
        if(Film && Recording) {
            const FString Path=Dir/FString::Printf(TEXT("film/%05d.jpg"),Captures++);
            if(!FImageUtils::SaveImageByExtension(*Path,View,92)) Test.AddError(TEXT("Failed saving dock footage"));
        }
    }
    void Still(const TCHAR* Name)
    {
        auto& Cam=*PC.PlayerCameraManager;
        const FVector Eye=Local(Cam.GetCameraLocation());
        const FRotator Rot=(Station.GetRotation().Inverse()*Cam.GetCameraRotation().Quaternion()).Rotator();
        Test.AddInfo(FString::Printf(TEXT("%s eye_m %s local_rotation %s fov %.3f viewport %s exposure_bias %.3f auto_exposure %d"),
            Name,*Eye.ToString(),*Rot.ToString(),Cam.GetFOVAngle(),*GEngine->GameViewport->Viewport->GetSizeXY().ToString(),
            Cam.GetCameraCacheView().PostProcessSettings.AutoExposureBias,
            IConsoleManager::Get().FindConsoleVariable(TEXT("r.DefaultFeature.AutoExposure"))->GetInt()));
        if(!Measure) {Shot=Name;FScreenshotRequest::RequestScreenshot(false);}
    }
    void Next()
    {
        UE_LOG(LogTemp,Display,TEXT("Dock route %s -> %s after %.2fs ship %s eye %s"),
            StepNames[int(Step)],StepNames[int(Step)+1],Age,*Local(Ship.GetActorLocation()).ToString(),*Local(Pawn.GetActorLocation()).ToString());
        Age=0.;Step=static_cast<EStep>(int(Step)+1);
    }
    void CheckTouchdown()
    {
        const auto Frame=Ship.GetActorTransform();
        const FVector Up=Station.GetUnitAxis(EAxis::Z);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(DockSkidProbe),true,&Ship);
        Query.AddIgnoredActor(&Pawn);
        double MinGap=DBL_MAX,MaxGap=-DBL_MAX;
        for(double X : {-575.5,284.5}) for(double Y : {-119.,119.}) {
            const FVector Sole=Frame.TransformPosition({X,Y,-220.});
            FHitResult Hit;
            if(!Pawn.GetWorld()->LineTraceSingleByChannel(Hit,Sole+Up*35.,Sole-Up*40.,ECC_GameTraceChannel1,Query) ||
                Hit.GetActor()!=&OrbitalStation) {Test.AddError(TEXT("Missing orbital deck below a skid"));return;}
            const double Gap=(Sole-Hit.ImpactPoint).Dot(Up);
            MinGap=FMath::Min(MinGap,Gap);MaxGap=FMath::Max(MaxGap,Gap);
        }
        Test.AddInfo(FString::Printf(TEXT("Four independent skid probes: min %.2f cm max %.2f cm"),MinGap,MaxGap));
        Test.TestTrue(TEXT("All four soles rest on the flat berth"),MinGap>=-.5 && MaxGap<=.5);
    }
    void Sight(const TCHAR* Name,FVector Mark)
    {
        const FVector From=PC.PlayerCameraManager->GetCameraLocation(),To=World(Mark);
        FVector2D Screen;
        const bool InFront=PC.ProjectWorldLocationToScreen(To,Screen);
        FHitResult Hit;
        const bool Blocked=Pawn.GetWorld()->LineTraceSingleByChannel(Hit,From,To-(To-From).GetSafeNormal()*12.,
            ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(DockMarkSight),true,&Pawn));
        Test.AddInfo(FString::Printf(TEXT("Sight %s at %s front=%d screen_px=%s intervening=%s"),
            Name,StepNames[int(Step)],InFront,*Screen.ToString(),Blocked?*GetNameSafe(Hit.GetActor()):TEXT("clear")));
    }
    bool End()
    {
        NextKeys.Reset();Apply();
        UGameViewportClient::OnScreenshotCaptured().Remove(Handle);
        if(Measure) Test.TestTrue(TEXT("Saved dock timing"),FFileHelper::SaveStringToFile(Data,*(Dir/TEXT("frames.csv"))));
        Test.AddInfo(FString::Printf(TEXT("Recorded %d continuous live frames"),Captures));
#if PLATFORM_WINDOWS
        if(Adapter) Adapter->Release();
#endif
        return true;
    }
public:
    FDockArrivalRun(FAutomationTestBase& T,ASurveyPawn& P,APlayerController& C,AActor& Vessel,ASurveyOrbitalStation& S,bool ContinueToCity=false)
        :Test(T),Pawn(P),PC(C),Ship(Vessel),Station(S.GetActorTransform()),OrbitalStation(S),CityArrival(ContinueToCity)
    {
        Film=FParse::Param(FCommandLine::Get(),TEXT("DockFilm")); Measure=FParse::Param(FCommandLine::Get(),TEXT("DockMeasure"));
        Offset=FParse::Param(FCommandLine::Get(),TEXT("DockOffset"));
        Dir=FPaths::ProjectSavedDir()/TEXT("DockArrival");FParse::Value(FCommandLine::Get(),TEXT("DockOutput="),Dir);
        IFileManager::Get().MakeDirectory(*Dir,true);
        if(Film) IFileManager::Get().MakeDirectory(*(Dir/TEXT("film")),true);
        Handle=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FDockArrivalRun::SaveImage);
#if PLATFORM_WINDOWS
        if(Measure && FString(GDynamicRHI->GetName())==TEXT("D3D12")) {
            auto* Device=static_cast<ID3D12Device*>(GDynamicRHI->RHIGetNativeDevice());
            IDXGIFactory4* Factory=nullptr;
            if(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&Factory)))) {
                Factory->EnumAdapterByLuid(Device->GetAdapterLuid(),IID_PPV_ARGS(&Adapter));Factory->Release();
            }
        }
#endif
    }
    bool Update() override
    {
        Dt=Pawn.GetWorld()->GetDeltaSeconds(); Age+=Dt;NextKeys.Reset();
        const double Now=FPlatformTime::Seconds();
        const FVector P=Local(Ship.GetActorLocation()),Eye=Local(Pawn.GetActorLocation());
        const FVector Cabin=Ship.GetActorTransform().InverseTransformPosition(Pawn.GetActorLocation());
        if(Measure && Step>=EStep::Release && Step<EStep::Finish) {
#if PLATFORM_WINDOWS
            DXGI_QUERY_VIDEO_MEMORY_INFO Info{};
            if(Adapter && Sample++%12==0 && SUCCEEDED(Adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&Info)))
                Memory=Info.CurrentUsage/1048576.;
#endif
            Data+=FString::Printf(TEXT("%s,%.4f,%.4f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n"),StepNames[int(Step)],
                (Now-Previous)*1000.,FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()),Memory,P.X,P.Y,P.Z,Eye.X,Eye.Y,Eye.Z);
        }
        Previous=Now;
        if(Step>=EStep::Outboard && Step<=EStep::Settle) {
            const FVector Seat=Ship.GetActorTransform().TransformPosition(SurveyVessel::SeatEye);
            WorstSeatErrorCm=FMath::Max(WorstSeatErrorCm,FVector::Dist(Seat,PC.PlayerCameraManager->GetCameraLocation()));
        }
        if(Step>=EStep::Lane && Step<=EStep::Threshold) WorstFootHeightError=FMath::Max(WorstFootHeightError,FMath::Abs(Eye.Z-91.75));
        if(Step>=EStep::Gallery && Step<=EStep::WalkBack && Eye.Y<MeridianStation::GalleryEntryY-.5)
            WorstInteriorErrorCm=FMath::Max(WorstInteriorErrorCm,FMath::Abs(Eye.Z-91.775)*100.);
        if(Age>65.) {
            const FVector Sight=PC.PlayerCameraManager->GetCameraRotation().UnrotateVector(World({416,160,94.3})-PC.PlayerCameraManager->GetCameraLocation());
            UE_LOG(LogTemp,Warning,TEXT("Dock sight error %s"),*Sight.Rotation().ToString());
            Test.AddError(FString::Printf(TEXT("Timed out at %s, ship_m %s cabin_cm %s heading %s"),StepNames[int(Step)],*P.ToString(),*Cabin.ToString(),
                *Station.InverseTransformVector(Ship.GetActorForwardVector()).ToString()));
            return End();
        }
        switch(Step) {
        case EStep::Start: if(Age>.3) Next();break;
        case EStep::Door: if(Cabin.Y< -391.) NextKeys.Add(EKeys::D);else Next();break;
        case EStep::Open: if(Age<.22) NextKeys.Add(EKeys::F);if(Age>2.45) Next();break;
        case EStep::In: if(Cabin.Y< -20.) NextKeys.Add(EKeys::D);else if(Pawn.InCabin()) Next();break;
        case EStep::Seat: if(Cabin.X<420.) NextKeys.Add(EKeys::W);else Next();break;
        case EStep::Board: if(Pawn.IsFlying()) Next();else NextKeys.Add(EKeys::F);break;
        case EStep::Climb:
            if(Ship.GetActorLocation().Size()<SurveyTerrain::MeanRadius+1100000.) {
                NextKeys.Add(EKeys::SpaceBar);NextKeys.Add(EKeys::LeftShift);
            } else Next();break;
        case EStep::Charge:
            Face(Pawn.BeaconPosition(ASurveyPawn::StationBeacon)-Ship.GetActorLocation());
            if(Pawn.QuantumPhase()==EQuantumPhase::Idle) NextKeys.Add(EKeys::B);
            if(Pawn.QuantumPhase()==EQuantumPhase::Ready) Next();break;
        case EStep::Launch: if(Pawn.QuantumPhase()==EQuantumPhase::Travelling) Next();else NextKeys.Add(EKeys::LeftMouseButton);break;
        case EStep::Quantum:
            if(Pawn.QuantumPhase()==EQuantumPhase::Idle) {
                Test.TestTrue(TEXT("Q2 restores manual flight at 15 km"),Pawn.IsFlying() && FMath::IsNearlyEqual(P.Size(),15000.,5.));Next();
            }break;
        case EStep::Release: if(Age>.8) {Still(TEXT("01-Q2"));Next();}break;
        case EStep::Outboard: if(Fly({860,1200,-2200},18.)) Next();break;
        case EStep::Entry: if(Fly({820,1050,410},10.)) Next();break;
        case EStep::Offset: if(Fly({Offset?535.:410.,780,222},4.)) Next();break;
        case EStep::FinalFix: if(Fly({Offset?469.:410.,555,158},.8)) Next();break;
        case EStep::FinalLook:
            if(Face(World({410,300,92.2})-Ship.GetActorLocation(),true) && Age>1.) {
                Sight(TEXT("deck 01"),{404,360,90.04});Sight(TEXT("gantry board"),{410,175.51,118.65});
                Recording=Film; Still(TEXT("02-Final"));Next();
            }break;
        case EStep::Glide:
            if(!CloseRecorded && P.Y<410.) {
                CloseRecorded=true;Sight(TEXT("deck 01"),{404,360,90.04});Sight(TEXT("gantry board"),{410,175.51,118.65});
                Still(TEXT("04-ShortFinal"));
            }
            if(Fly({410,300,105},.8)) Next();
            break;
        case EStep::OverPad: if(Face(-Station.GetUnitAxis(EAxis::Y),true) && Age>1.4) Next();break;
        case EStep::Settle:
            if(!Pawn.IsShipLanded()) {NextKeys.Add(EKeys::LeftControl);NextKeys.Add(EKeys::LeftAlt);}
            else if(Age>6.) {
                Test.TestTrue(TEXT("Four skids support vessel in Dock 01 berth"),FVector::Dist(P,{410,300,92.2})<2.);
                CheckTouchdown();
                Next();
            }break;
        case EStep::Leave: if(Pawn.InCabin()) Next();else NextKeys.Add(EKeys::F);break;
        case EStep::Aisle: if(Cabin.X>224.) NextKeys.Add(EKeys::S);else Next();break;
        case EStep::Hatch: if(Cabin.Y> -75.) NextKeys.Add(EKeys::A);else Next();break;
        case EStep::Unlatch:
            if(const auto* Leaf=FindObjectFast<UProceduralMeshComponent>(&Ship,TEXT("PortHatch")))
                Test.TestFalse(TEXT("Port hatch remains open through quantum transit and docking"),Leaf->IsVisible());
            Next();break;
        case EStep::Stairs:
            if(Cabin.Y> -420.) NextKeys.Add(EKeys::A);
            else {Test.TestTrue(TEXT("Walked down the port stairs onto deck"),!Pawn.InCabin() && !Pawn.IsFlying() && FMath::Abs(Eye.Z-91.75)<.25);Next();}break;
        case EStep::Lane: if(OnFoot({405,276,91.75},true)) Next();break;
        case EStep::Crosswalk: if(OnFoot({417.5,185,91.75},true)) Next();break;
        case EStep::Gantry: if(OnFoot({413,173,91.75},true)) Next();break;
        case EStep::Look: if(OnFoot({416,160,94.3},false) && Age>1.) {Still(TEXT("03-Gantry"));Next();}break;
        case EStep::Threshold: if(OnFoot({410,MeridianStation::GalleryEntryY,91.75},true)) Next();break;
        case EStep::Gallery: if(OnFoot({409.2,128.,91.775},true)) Next();break;
        case EStep::GalleryLook:
            if(OnFoot({410,MeridianStation::ReceivingDoorY,92.50},false) && Age>.7) {Still(TEXT("05-TransferGallery"));Next();}
            break;
        case EStep::EnterRoom:
            if(!ClearedReceivingDoor)ClearedReceivingDoor=OnFoot({410.,53.9,91.775},true);
            else if(OnFoot({408.35,51.4,91.775},true))Next();
            break;
        case EStep::RoomLook:
            if(OnFoot({410.6,37.,92.30},false) && Age>.7) {Still(TEXT("06-Receiving"));Next();}
            break;
        case EStep::Desk:
            if(OnFoot({410,40.6,91.775},true)) {
                Test.TestTrue(TEXT("Walked from the landing to the receiving desk"),!Pawn.IsFlying() && !Pawn.InCabin() &&
                    FVector::Dist(Eye,{410,40.6,91.775})<.65);
                Still(TEXT("07-ManifestDesk"));
                if(CityArrival)return End();
                Next();
            }break;
        case EStep::ExitLook:
            if(OnFoot({410,MeridianStation::ReceivingDoorY,93.43},false) && Age>.7) {Still(TEXT("08-DockExit"));Next();}
            break;
        case EStep::WalkBack: if(OnFoot({410,162.,91.75},true)) Next();break;
        case EStep::Finish:
            if(Age>1.) {
                Test.AddInfo(FString::Printf(TEXT("Maximum deck walking eye height error %.2f cm"),WorstFootHeightError*100.));
                Test.TestTrue(TEXT("Continuous deck support on marked pedestrian route"),WorstFootHeightError<.16);
                Test.AddInfo(FString::Printf(TEXT("Maximum moving cockpit camera / seat discrepancy %.3f cm"),WorstSeatErrorCm));
                Test.TestTrue(TEXT("Cockpit camera stays at pilot eye through cruise and final"),WorstSeatErrorCm<1.);
                Test.AddInfo(FString::Printf(TEXT("Maximum gallery and room eye-height error %.3f cm"),WorstInteriorErrorCm));
                Test.TestTrue(TEXT("Suited walker stays on the finished floor"),WorstInteriorErrorCm<1.);
                Test.TestTrue(TEXT("Walked back out of both portals to the dock"),!Pawn.IsFlying() && !Pawn.InCabin() &&
                    FVector::Dist(Eye,{410,162.,91.75})<.65);
                Test.TestTrue(TEXT("Station stayed fixed above the city for the full visit"),
                    Station.Equals(OrbitalStation.GetActorTransform(),.01));
                if(FParse::Param(FCommandLine::Get(),TEXT("HabitatVisit"))) EnqueueHabitatVisit(Test,Pawn,OrbitalStation);
                return End();
            }break;
        }
        Apply();
        if(Film && Recording) FScreenshotRequest::RequestScreenshot(false);
        return false;
    }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDockArrival,"StarProject.Orbit.DockArrival",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FDockArrival::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    auto* PC=W?W->GetFirstPlayerController():nullptr;auto* Pawn=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    if(!TestNotNull(TEXT("Production pilot"),Pawn)) return false;
    TActorIterator<ASurveyOrbitalStation> Station(W);
    if(!Station) {AddError(TEXT("Dock 01 missing"));return false;}
    for(TActorIterator<AActor> It(W);It;++It) if(FindObjectFast<UProceduralMeshComponent>(*It,TEXT("SurveyVesselHull"))) {
        Pawn->CloseNavigation();
        Pawn->ResetDeveloperPosition();
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDockArrivalRun>(*this,*Pawn,*PC,**It,**Station));
        return true;
    }
    AddError(TEXT("Survey ship missing"));return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStationCityVoyage,"StarProject.Orbit.StationCityVoyage",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FStationCityVoyage::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport->GetWorld();
    auto* PC=World->GetFirstPlayerController();
    auto* Pawn=PC?Cast<ASurveyPawn>(PC->GetPawn()):nullptr;
    TActorIterator<ASurveyOrbitalStation> Station(World);
    if(!Pawn || !Station)return false;
    for(TActorIterator<AActor> Ship(World);Ship;++Ship)if(FindObjectFast<UProceduralMeshComponent>(*Ship,TEXT("SurveyVesselHull"))) {
        const FTransform Datum=Station->GetActorTransform();
        const auto Recorder=MakeShared<FStationCityFilm>(*this,*Pawn,*PC);
        auto& Queue=FAutomationTestFramework::Get();
        Queue.EnqueueLatentCommand(MakeShared<FDockArrivalRun>(*this,*Pawn,*PC,**Ship,**Station,true));
        EnqueueStationCityVisit(*this,*Pawn,**Station,false);
        Queue.EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>([this,Pawn,Datum,Recorder]{
            const FVector Eye=Datum.InverseTransformPosition(Pawn->GetActorLocation())*.01;
            const FVector Berth=Datum.InverseTransformPosition(Pawn->ShipPosition())*.01;
            TestTrue(TEXT("Walked back to the player's own berthed vessel"),!Pawn->IsFlying() && !Pawn->InCabin() &&
                Pawn->StationRegion()==INDEX_NONE && FVector::Dist(Eye,Berth)<22.);
            Recorder->Close();
        },.1f));
        return true;
    }
    AddError(TEXT("Player vessel missing from normal game entry"));return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDockCoverStudy,"StarProject.Orbit.DockServiceCover",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FDockCoverStudy::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport?GEngine->GameViewport->GetWorld():nullptr;
    if(!W) return false;
    TActorIterator<ASurveyOrbitalStation> It(W); if(!It) return false;
    auto* PC=W->GetFirstPlayerController();
    auto* Previous=PC->GetViewTarget();
    auto* Camera=W->SpawnActor<ACameraActor>();
    const FTransform Frame=It->GetActorTransform();
    const FVector Target(419.65,165.33,91.48);
    const bool HUD=PC->GetHUD()->bShowHUD;PC->GetHUD()->bShowHUD=false;
    auto Place=[=](FVector Eye) {
        Camera->SetActorLocationAndRotation(Frame.TransformPosition(Eye*100.),
            Frame.GetRotation()*FRotationMatrix::MakeFromXZ(Target-Eye,FVector::ZAxisVector).ToQuat());
    };
    Camera->GetCameraComponent()->SetFieldOfView(60.);
    Place({419.25,167.55,91.8});PC->SetViewTarget(Camera);
    auto Later=[](float S,TFunction<void()> Fn) {
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Fn),S));
    };
    Later(.8,[=]{FScreenshotRequest::RequestScreenshot(TEXT("DockInspectionFace.png"),false,false);});
    Later(.4,[=]{Place({417.65,166.75,91.77});});
    Later(.8,[=]{FScreenshotRequest::RequestScreenshot(TEXT("DockInspectionBevel.png"),false,false);});
    Later(.4,[=]{PC->SetViewTarget(Previous);PC->GetHUD()->bShowHUD=HUD;Camera->Destroy();});
    return true;
}
#endif
