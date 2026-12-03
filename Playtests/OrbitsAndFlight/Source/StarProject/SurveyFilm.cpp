#include "SurveyFilm.h"
#if !UE_BUILD_SHIPPING
#include "SurveyMode.h"
#include "PortFlightOperations.h"
#include "SurveyScene.h"
#include "SurveyShip.h"
#include "SurveyRegolith.h"
#include "SurveySuit.h"
#include "CrewCabinDeck.h"
#include "CrewStairs.h"
#include "SurveyTerrain.h"
#include "SurveyWorld.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "FrameGrabber.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "Widgets/SViewport.h"

namespace
{
    TAutoConsoleVariable<int32> FilmEnabled(TEXT("survey.Film"),0,
        TEXT("Record the viewport, spatial telemetry and game mix with the profiling hotkeys."));
    struct FFilmFrame : IFramePayload { int32 Number=0; FString Data; };
    double Clock() { return FPlatformTime::ToSeconds64(FPlatformTime::Cycles64()); }

    void Line(FArchive& File,const FString& Text)
    {
        FTCHARToUTF8 Bytes(*Text);
        File.Serialize((void*)Bytes.Get(),Bytes.Length());
    }

    void Vector(FString& Row,FVector V) { Row+=FString::Printf(TEXT(",%.6f,%.6f,%.6f"),V.X,V.Y,V.Z); }
    void Rotation(FString& Row,FQuat Q) { Row+=FString::Printf(TEXT(",%.8f,%.8f,%.8f,%.8f"),Q.X,Q.Y,Q.Z,Q.W); }
    void XYZ(FString& Header,const FString& Name) { for(const TCHAR* Axis:{TEXT("_x"),TEXT("_y"),TEXT("_z")}) Header+=TEXT(",")+Name+Axis; }
    void Quat(FString& Header,const FString& Name) { XYZ(Header,Name); Header+=TEXT(",")+Name+TEXT("_w"); }
    FString Columns()
    {
        FString H=TEXT("frame,qpc_s,t_s,frame_ms,epoch_s,body,place,station,drive,camera_mode,gear_down,hatch,seat,suit_lod,sun_fraction,light_lux,ground_radius_cm");
        for(auto N:{TEXT("eye"),TEXT("pilot"),TEXT("ship")}) {XYZ(H,N); Quat(H,FString(N)+TEXT("_q"));}
        XYZ(H,TEXT("velocity_ms")); XYZ(H,TEXT("origin_cm")); XYZ(H,TEXT("pelvis")); XYZ(H,TEXT("up"));
        for(const FString S:{FString(TEXT("l")),FString(TEXT("r"))})
        {
            XYZ(H,TEXT("boot_")+S); XYZ(H,TEXT("toe_")+S); XYZ(H,TEXT("glove_")+S);
            XYZ(H,TEXT("grip_")+S); XYZ(H,TEXT("boot_local_")+S);
            H+=TEXT(",stance_")+S+TEXT(",surface_")+S+TEXT(",gap_cm_")+S+TEXT(",grip_active_")+S+TEXT(",anchor_")+S;
        }
        return H+TEXT(",gait,recorded_gait,contact_count,impact_ms,star_elevation_deg,exposure_bias,tile_count,duty_phase,duty_contract,flight_rig,relay,link,signal,pulses,range_m,gear_travel,suit_active,skin_k,spar,crew_reserve,normal_g,entry_heat_wm2,impact_kj,direct_lux,planetshine_lux,moving_grains,traffic,watch_phase,watch_sun,primary_wh,reserve_wh,tender_wh,engine_frame,reach_l,reach_r,tip_blend_l,tip_blend_r,impact_count,latest_contact_ms,camera_fade,motion_take,motion_seconds,pelvis_support_cm,jump_gather,suit_grounded,duty_fuel_kg,core_k,cooler_wh,probe_mm,glass_k,ice_mg,liquid_mg,radiator_port_k,radiator_starboard_k,chase_boom_cm,cabin_deck_l,cabin_deck_r,service_contacts,service_contact_kj,gun_rounds,radar_stores,ir_stores,chaff,flares,air_track,air_sight,air_warning,air_diversions,air_contact_hp,air_contacts_cleared,air_missiles_in_flight\n");
    }
}

TSharedPtr<FSurveyFilm> FSurveyFilm::Start(ASurveyPawn& P)
{
    if(!FilmEnabled.GetValueOnGameThread()) return {};
    auto* Client=P.GetWorld()->GetGameViewport();
    const auto Widget=Client?Client->GetGameViewportWidget():nullptr;
    const auto SceneView=Widget?StaticCastSharedPtr<FSceneViewport>(Widget->GetViewportInterface().Pin()):nullptr;
    if(!SceneView || SceneView->GetSizeXY().GetMin()<=0) return {};
    TSharedPtr<FSurveyFilm> Film=MakeShared<FSurveyFilm>();
    Film->Pilot=&P; Film->Viewport=Client;
    Film->Directory=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Films")/
        FString::Printf(TEXT("Take-%lld"),FDateTime::UtcNow().GetTicks()));
    IFileManager::Get().MakeDirectory(*(Film->Directory/TEXT("Frames")),true);
    Film->Telemetry.Reset(IFileManager::Get().CreateFileWriter(*(Film->Directory/TEXT("frames.csv"))));
    if(!Film->Telemetry) return {};
    Line(*Film->Telemetry,Columns());
    Film->Grabber=MakeUnique<FFrameGrabber>(SceneView.ToSharedRef(),SceneView->GetSizeXY(),PF_B8G8R8A8,3);
    Film->Grabber->StartCapturingFrames();
    Film->StartTime=Film->Previous=Clock();
    UAudioMixerBlueprintLibrary::StartRecordingOutput(&P,10.f);
    Film->Delegate=Client->OnDrawn().AddRaw(Film.Get(),&FSurveyFilm::OnDraw);
    return Film;
}

FSurveyFilm::~FSurveyFilm() { Stop(); }

FString FSurveyFilm::ReadFrame(int32 Number,double Now,double FrameMS) const
{
    const auto& P=*Pilot.Get();
    const auto& S=*P.Suit.Get();
    const auto& Ship=*P.Ship.Get();
    auto* W=P.GetWorld();
    const auto* Scene=W->GetSubsystem<USurveyScene>();
    const auto* Ops=P.FlightOps.Get();
    const auto& Duty=P.PortDuty;
    const bool OnDuty=Ops && Duty.DispatchOpen() && Duty.Phase!=EPortFlightPhase::Dispatch;
    const FVector Position=OnDuty?Ops->CrewShipPosition():P.GetActorLocation();
    const FQuat Attitude=OnDuty?Ops->CrewShipAttitude():P.GetActorQuat();
    const FVector Radial=SurveySystem::LocalCm(P.BodyFrame,Position,W);
    FVector Up=SurveySystem::IsPlanet(P.BodyFrame)?Radial.GetSafeNormal():P.GetActorUpVector();
    if(P.Station.Attached()) Up=SurveyOrbit::FrameM(P.Station.PhaseRad,W).GetRotation().GetUpVector();
    else if(P.Crew.Place==ECrewPlace::Cabin || P.Crew.Place==ECrewPlace::Pilot) Up=Ship.GetActorUpVector();
    auto* PC=Cast<APlayerController>(P.GetController());
    FVector Eye=Position; FRotator Aim=P.GetActorRotation();
    if(PC) PC->GetPlayerViewPoint(Eye,Aim);
    const auto* Star=P.SourceStar.Get();
    const bool Surface=SurveySystem::IsPlanet(P.BodyFrame);
    const double Ground=Surface?SurveyTerrain::GroundRadius(Radial.GetSafeNormal(),P.BodyFrame):0.;
    const int32 SuitLOD=S.GetPredictedLODLevel();
    FString Row=FString::Printf(TEXT("%d,%.8f,%.8f,%.5f,%.7f,%d,%d,%d,%d,%d,%d,%.5f,%.5f,%d,%.8f,%.5f,%.4f"),
        Number,Now,Now-StartTime,FrameMS,Scene->Seconds,int32(P.BodyFrame),int32(P.Crew.Place),int32(P.Station.Access),
        int32(P.SystemFlight.Drive),int32(OnDuty?Duty.bChase:P.bFlying?P.bLocalChase:P.Crew.bShoulder),int32(OnDuty?Duty.bGearDown:Ship.Hardware.bGearDown),
        P.Crew.Hatch,P.Crew.Seat,SuitLOD,Star?Star->VisibleSun:0.,Star?Star->Sunlight->Intensity:0.,Ground);
    Vector(Row,Eye); Rotation(Row,Aim.Quaternion()); Vector(Row,Position); Rotation(Row,Attitude);
    Vector(Row,OnDuty?Position:Ship.GetActorLocation()); Rotation(Row,OnDuty?Attitude:Ship.GetActorQuat());
    Vector(Row,OnDuty?Ops->GetActorTransform().TransformVectorNoScale(Duty.VelocityMS):P.SystemFlight.VelocityMS);
    Vector(Row,FVector(W->OriginLocation)); Vector(Row,S.GetBoneLocation(TEXT("pelvis"))); Vector(Row,Up);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(FilmSoles),true,&P);
    bool CabinFoot[2]{};
    for(int32 Side=0;Side<2;++Side)
    {
        const FVector Boot=S.BootSurface(Side),Toe=S.BootSurface(Side,true);
        const bool Stair=P.Crew.Place==ECrewPlace::Stairs;
        int32 Marker=Stair?int((Toe-Boot).Dot(Up)<-.5):
            S.CabinPad[Side].IsSet()?S.CabinMarker[Side]:S.WasRecorded && S.FootLatched[Side]?S.AnchorMarker[Side]:int((Toe-Boot).Dot(Up)<0.);
        const FTransform Hull=Ship.GetActorTransform();
        FVector DeckPoint;
        auto StairSurface=[&](FVector Probe)
        {
            if(CrewCabinDeck::Contact(Hull,Probe,DeckPoint) && FMath::Abs((Probe-DeckPoint).Dot(Up))<60.) return true;
            FVector Local;
            if(!CrewStairs::TreadContact(Hull.InverseTransformPosition(Probe),Ship.BoardingExtension,Local))return false;
            DeckPoint=Hull.TransformPosition(Local);
            return true;
        };
        bool OnTread=Stair && StairSurface(Marker?Toe:Boot);
        if(Stair && !OnTread && StairSurface(Marker?Boot:Toe))
        {
            Marker=1-Marker;
            OnTread=true;
        }
        const FVector Contact=Marker?Toe:Boot;
        FHitResult Hit;
        const FVector A=Contact+Up*18.,B=Contact-Up*50.;
        CabinFoot[Side]=(P.Crew.Place==ECrewPlace::Cabin || P.Crew.Place==ECrewPlace::Gangway) &&
            CrewCabinDeck::Contact(Ship.GetActorTransform(),Contact,DeckPoint) && FMath::Abs((Contact-DeckPoint).Dot(Up))<60.;
        const bool OnHull=OnTread || CabinFoot[Side];
        const bool Touch=OnHull || W->LineTraceSingleByChannel(Hit,A,B,ECC_GameTraceChannel1,Query) ||
            W->LineTraceSingleByChannel(Hit,A,B,ECC_Visibility,Query);
        if(OnHull)Hit.ImpactPoint=DeckPoint;
        const auto* Component=Hit.GetComponent();
        Vector(Row,Boot);Vector(Row,Toe);Vector(Row,FMath::Lerp(S.GloveSurface(Side),S.GloveSurface(Side,true),S.RecordedPoint[Side]));
        Vector(Row,S.RecordedGrips[Side].Get(FVector::ZeroVector));
        Vector(Row,OnHull?Hull.InverseTransformPosition(Contact):
            Component?Component->GetComponentTransform().InverseTransformPosition(Contact):Contact);
        const bool Stance=Stair?CrewStairs::PlantedOnStair(P.Crew.Stair,Side,P.Crew.Hatch,Ship.BoardingExtension):
            S.WasRecorded?S.FootLatched[Side]:S.Stance[Side];
        Row+=FString::Printf(TEXT(",%d,%u,%.4f,%d,%d"),int32(Stance),OnHull?Ship.GetUniqueID():Component?Component->GetUniqueID():0u,
            Touch?(Contact-Hit.ImpactPoint).Dot(Up):999.,int32(S.RecordedGrips[Side].IsSet() && S.RecordedReach[Side]>=.95),Marker);
    }
    int32 Tiles=0;
    for(TActorIterator<ASurveyPlanet> It(W);It;++It) if(It->BodyId==P.BodyFrame) { Tiles=It->FineCount(); break; }
    const double Elevation=Star?FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Up.Dot((Star->VisiblePosition()-Eye).GetSafeNormal()),-1.,1.))):0.;
    const double Exposure=PC && PC->PlayerCameraManager?PC->PlayerCameraManager->GetCameraCacheView().PostProcessSettings.AutoExposureBias:0.;
    Row+=FString::Printf(TEXT(",%d,%d,%u,%.4f,%.4f,%.4f,%d,%d,%d,%d,%d,%.4f,%.4f,%d,%.2f,%.4f,%d"),
        S.LastMode,int32(S.WasRecorded),Ship.ContactCount,Ship.LastImpactMS,Elevation,Exposure,Tiles,
        int(Duty.Phase),int(Duty.Contract),Duty.Rig,Duty.Leg,Duty.Link,Duty.Integrity,Duty.Pulses,
        OnDuty?Ops->RemainingRange():0.,OnDuty?Ops->GearTravel():Ship.Hardware.Gear,int(!OnDuty && !P.PowerWatch.Open()));
    Row+=FString::Printf(TEXT(",%.4f,%.6f,%.6f,%.5f,%.3f,%.4f,%.6f,%.6f,%d,%s,%d,%.8f,%.6f,%.6f,%.6f,%llu,%.6f,%.6f,%.6f,%.6f,%u,%.5f,%.5f,%s,%.5f,%.5f,%.5f,%d,%.5f,%.5f,%.5f,%.5f,%.5f,%.7f,%.7f,%.5f,%.5f,%.4f,%d,%d,%d,%.5f"),
        Ship.Airframe.SkinK,Ship.Airframe.Spar,Ship.Airframe.CrewReserve,Ship.Airframe.NormalG,Ship.Airframe.HeatFluxWM2,
        Ship.Airframe.ImpactKJ,Star?Star->DirectLux:0.,Star?Star->ReflectedLux:0.,Ship.Grains->MovingGrains(),OnDuty?*Ops->TrafficTrack(Duty):TEXT(""),
        int(P.PowerWatch.Phase),P.WatchSolar,P.PowerWatch.PrimaryWh,P.PowerWatch.ReserveWh,P.PowerWatch.TenderWh,static_cast<unsigned long long>(GFrameCounter),
        S.RecordedReach[0],S.RecordedReach[1],S.RecordedPoint[0],S.RecordedPoint[1],Ship.ImpactCount,Ship.LatestContactMS,
        PC && PC->PlayerCameraManager?PC->PlayerCameraManager->FadeAmount:0.f,
        *S.Motion.CurrentTake().ToString(),S.Motion.CurrentSeconds(),S.RecordedPelvisDrop,Ship.JumpGather(),int(Ship.BootSupported()),
        Duty.FuelKg,Duty.Samples.CoreK,Duty.Samples.BatteryWh,Duty.Samples.PenetrationM*1000.,
        Duty.Samples.Window.PaneK,Duty.Samples.Window.IceKg*1.e6,Duty.Samples.Window.LiquidKg*1.e6,
        P.Station.Thermal.PanelK.IsValidIndex(0)?P.Station.Thermal.PanelK[0]:284.,
        P.Station.Thermal.PanelK.IsValidIndex(7)?P.Station.Thermal.PanelK[7]:284.,OnDuty?Ops->CameraBoom():0.,int(CabinFoot[0]),int(CabinFoot[1]),Duty.HullContactCount,Duty.HullContactKJ);
    const auto& A=Duty.Air;const auto& Stock=A.Stores;
    return Row+FString::Printf(TEXT(",%d,%d,%d,%d,%d,%.4f,%d,%d,%d,%d,%d,%d\n"),Stock.Rounds,Stock.Radar,Stock.Infrared,
        Stock.Chaff,Stock.Flares,A.Track,int(A.Sighted),int(A.Warning),A.Deflections,A.Condition,A.Defeated,A.Shots.Num());
}

void FSurveyFilm::OnDraw()
{
    if(!Pilot.IsValid() || !Pilot->Ship || !Pilot->Suit || !Grabber) return;
    WriteAvailableFrames();
    const double Now=Clock();
    auto Frame=MakeShared<FFilmFrame,ESPMode::ThreadSafe>();
    if(bPrimeReadback)
    {
        bPrimeReadback=false;
        Frame->Number=INDEX_NONE;
        Grabber->CaptureThisFrame(Frame);
        Previous=Now;
        return;
    }
    Frame->Number=Next++;
    Frame->Data=ReadFrame(Frame->Number,Now,(Now-Previous)*1000.);
    Previous=Now;
    Grabber->CaptureThisFrame(Frame);
}

void FSurveyFilm::WriteAvailableFrames()
{
    for(auto& Frame:Grabber->GetCapturedFrames())
    {
        auto* Payload=Frame.GetPayload<FFilmFrame>();
        if(!Payload || Payload->Number==INDEX_NONE) continue;
        Line(*Telemetry,Payload->Data);
        FString Path=Directory/TEXT("Frames")/FString::Printf(TEXT("%06d.jpg"),Payload->Number);
        const FIntPoint Size=Frame.BufferSize;
        Writes.RemoveAll([](const UE::Tasks::FTask& Task){return Task.IsCompleted();});
        if(Writes.Num()>=12) Writes[0].Wait();
        Writes.Add(UE::Tasks::Launch(UE_SOURCE_LOCATION,
            [Path=MoveTemp(Path),Size,Pixels=MoveTemp(Frame.ColorBuffer)]()
            {
                if(!FImageUtils::SaveImageByExtension(*Path,FImageView(Pixels.GetData(),Size.X,Size.Y),88))
                    UE_LOG(LogTemp,Error,TEXT("Could not store film frame %s"),*Path);
            },UE::Tasks::ETaskPriority::BackgroundNormal));
    }
}

void FSurveyFilm::Stop()
{
    if(!Grabber) return;
    if(Viewport.IsValid()) Viewport->OnDrawn().Remove(Delegate);
    if(Pilot.IsValid()) UAudioMixerBlueprintLibrary::StopRecordingOutput(Pilot.Get(),EAudioRecordingExportType::WavFile,TEXT("GameAudio"),Directory);
    Grabber->StopCapturingFrames();
    FlushRenderingCommands();
    WriteAvailableFrames();
    Grabber.Reset();
    for(auto& Task:Writes) Task.Wait();
    Writes.Reset(); Telemetry.Reset();
    FFileHelper::SaveStringToFile(FString::Printf(TEXT("%d frames requested\n"),Next),*(Directory/TEXT("closed.txt")));
}
#endif
