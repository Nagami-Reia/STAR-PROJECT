#include "SurveyMode.h"
#include "PortFlightOperations.h"
#include "SurveyFilm.h"
#include "SurveyInspection.h"
#include "SurveyScene.h"
#include "SurveySuit.h"
#include "CrewHandContact.h"
#include "CrewStairs.h"
#include "Misc/ConfigCacheIni.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "FerrumSurface.h"
#include "SurveyAtmosphereModel.h"
#include "SurveySettlement.h"
#include "SurveyFieldDistrict.h"
#include "SurveyOrbitalStation.h"
#include "SurveyPort.h"
#include "SurveyShip.h"
#include "SurveyRegolith.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameViewportClient.h"
#include "SurveyTerrain.h"
#include "CollisionQueryParams.h"
#include "SurveyWorld.h"
#include "EngineUtils.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "InputCoreTypes.h"
#include "Misc/ScopeExit.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr double EyeHeight = 175.;
constexpr double ShipHeight = 220.;
constexpr double SurfaceWalkSpeedCmS = 145.;
constexpr double SurfaceRunSpeedCmS = 350.;
constexpr double MouseLookScale = .24;
FVector Surface(const FVector& Direction, double Height)
{
    return Direction.GetSafeNormal() * (SurveyTerrain::GroundRadius(Direction) + Height);
}

// Standing height includes climbable ledges below the feet. Head-high rock walls
// are handled by the body sweep rather than being treated as a new floor.
double WalkingFloor(UWorld* World, const FVector& Eye, double Clearance=EyeHeight, ESurveyBody Body=ESurveyBody::Meridian)
{
    const FVector Centre=SurveySystem::StageCentreM(Body,World)*100., Local=Eye-Centre, Up=Local.GetSafeNormal();
    const double Ground=SurveyTerrain::GroundRadius(Up,Body);
    const FVector Feet=Eye-Up*Clearance;
    FHitResult Hit;
    if (World->LineTraceSingleByChannel(Hit,Feet+Up*32.,Centre+Up*(Ground-3.),ECC_GameTraceChannel1)
        && FVector::DotProduct(Hit.ImpactNormal,Up)>.55)
        return FMath::Max(Ground,(Hit.ImpactPoint-Centre).Size());
    // On a convex edge the body can contact a sloping face while the short
    // foot probe starts inside it. Restore standing height before handling input.
    if (Clearance==EyeHeight && (Feet-Centre).Size()>Ground+1. &&
        World->OverlapBlockingTestByChannel(Eye-Up*66.,FQuat::FindBetweenNormals(FVector::ZAxisVector,Up),
            ECC_GameTraceChannel1,FCollisionShape::MakeCapsule(32.f,75.f)) &&
        World->LineTraceSingleByChannel(Hit,Eye,Feet-Up*4.,ECC_GameTraceChannel1) &&
        !Hit.bStartPenetrating && FVector::DotProduct(Hit.ImpactNormal,Up)>.55)
        return FMath::Max(Ground,(Hit.ImpactPoint-Centre).Size());
    return Ground;
}



}

ASurveyMode::ASurveyMode()
{
    DefaultPawnClass = ASurveyPawn::StaticClass();
    HUDClass = ASurveyHUD::StaticClass();
}
AActor* ASurveyMode::ChoosePlayerStart_Implementation(AController* Player)
{
    if (auto* Existing = Super::ChoosePlayerStart_Implementation(Player)) return Existing;
    return GetWorld()->SpawnActor<APlayerStart>(Surface(FVector::XAxisVector,EyeHeight),FRotator::ZeroRotator);
}
void ASurveyMode::StartPlay()
{
    TSet<ESurveyBody> Existing;
    for (TActorIterator<ASurveyPlanet> It(GetWorld()); It; ++It) Existing.Add(It->BodyId);
    for (int32 I=0; I<SurveySystem::LandableBodies; ++I)
    {
        const auto Body=static_cast<ESurveyBody>(I);
        if (Existing.Contains(Body)) continue;
        const FTransform Transform(SurveySystem::StageCentreM(Body,GetWorld())*100.);
        auto* Planet=GetWorld()->SpawnActorDeferred<ASurveyPlanet>(ASurveyPlanet::StaticClass(), Transform);
        if (!Planet) continue;
        Planet->BodyId=Body;
        Planet->FinishSpawning(Transform);
    }
    if (!TActorIterator<ASurveyStar>(GetWorld()))
        GetWorld()->SpawnActor<ASurveyStar>(ASurveyStar::InitialPosition(), FRotator::ZeroRotator);
    TActorIterator<ASurveyPort> Ports(GetWorld());
    if (Ports) ASurveySettlement::InstallSites(GetWorld(), Ports->GetActorTransform());
    ASurveyFieldDistrict::Install(GetWorld());
    if (!TActorIterator<ASurveyOrbitalStation>(GetWorld()))
    {
        const FTransform Start=SurveyOrbit::FrameM(FStationVisit().PhaseRad,GetWorld());
        GetWorld()->SpawnActor<ASurveyOrbitalStation>(Start.GetLocation()*100.,Start.Rotator());
    }
    Super::StartPlay();
}

ASurveyPawn::ASurveyPawn()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Body")));
    Suit=CreateDefaultSubobject<USurveySuit>(TEXT("ExpeditionSuit"));
    Suit->SetupAttachment(RootComponent);
    // The two canvas sleeves were fitted to the pack in mesh space at the chest bind pose.
    const FName Chest(TEXT("chest"));
    auto* Satchels=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SurveySatchels"));
    Satchels->SetupAttachment(Suit,Chest);
    Satchels->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Satchels->SetCanEverAffectNavigation(false);
    const int32 ChestIndex=Suit->GetBoneIndex(Chest);
    if(ChestIndex!=INDEX_NONE)
    {
        Satchels->SetRelativeTransform(Suit->GetSkinnedAsset()->GetRefSkeleton().GetBoneAbsoluteTransform(ChestIndex).Inverse());
        Satchels->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Survey/Crew/SurveySatchels")));
    }
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Tube(TEXT("/Engine/BasicShapes/Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> PoleFinish(TEXT("/Game/Survey/Port/M_Alloy"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> TagFinish(TEXT("/Game/Survey/Port/M_AmberLight"));
    auto Marker=[&](FName Name,UMaterialInterface* Material)
    {
        auto* Parts=CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
        Parts->SetupAttachment(RootComponent);
        Parts->SetAbsolute(true,true,true);
        Parts->SetStaticMesh(Tube.Object);
        Parts->SetMaterial(0,Material);
        Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Parts->SetCanEverAffectNavigation(false);
        return Parts;
    };
    FieldStakes=Marker(TEXT("FieldSurveyStakes"),PoleFinish.Object);
    FieldTags=Marker(TEXT("FieldSurveyTags"),TagFinish.Object);
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("View"));
    Camera->SetupAttachment(RootComponent);
    SurveyLamp=CreateDefaultSubobject<USpotLightComponent>(TEXT("SurveyLamp"));
    SurveyLamp->SetupAttachment(RootComponent);
    SurveyLamp->SetMobility(EComponentMobility::Movable);
    SurveyLamp->SetIntensityUnits(ELightUnits::Candelas);
    SurveyLamp->SetLightColor(FLinearColor(.93f,.96f,1.f));
    SurveyLamp->SetInnerConeAngle(22.f);
    SurveyLamp->SetOuterConeAngle(50.f);
    SurveyLamp->SetCastShadows(true);
    SurveyLamp->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Dust(TEXT("/Game/Survey/M_MineDustSightline"));
    MineDustMaterial=Dust.Object;
    LandingBeam=CreateDefaultSubobject<USpotLightComponent>(TEXT("LandingBeam"));
    LandingBeam->SetupAttachment(RootComponent);
    LandingBeam->SetRelativeLocation(FVector(95.,-145.,-85.));
    LandingBeam->SetMobility(EComponentMobility::Movable);
    LandingBeam->SetIntensityUnits(ELightUnits::Candelas);
    LandingBeam->SetLightColor(FLinearColor(.93f,.96f,1.f));
    LandingBeam->SetInnerConeAngle(12.f);
    LandingBeam->SetOuterConeAngle(24.f);
    LandingBeam->SetAttenuationRadius(165000.f);
    LandingBeam->SetCastShadows(false);
    LandingBeam->SetVisibility(false);
}
void ASurveyPawn::BeginPlay()
{
    Super::BeginPlay();
    Profile=TEXT("MeridianJournal");
    const FString Cmd=FCommandLine::Get();
    FString TestProfile;
    const bool HasTestProfile=FParse::Value(*Cmd,TEXT("SurveyTestProfile="),TestProfile) && !TestProfile.IsEmpty()
        && TestProfile.Len()<48 && TestProfile==FPaths::MakeValidFileName(TestProfile);
    const bool Testing=Cmd.Contains(TEXT("Automation RunTests")) || GetWorld()->WorldType==EWorldType::PIE;
    bCheckpointEnabled=!Testing || HasTestProfile;
    bUseLaunchMenu=!Cmd.Contains(TEXT("Automation RunTests")) && GetWorld()->GetGameViewport()!=nullptr;
    if(HasTestProfile) Profile=TEXT("SurveyTest_")+TestProfile;
    NextSave=30.;
    if(auto* Viewport=GetWorld()->GetGameViewport())
        Viewport->OnCloseRequested().AddWeakLambda(this,[this](FViewport*){WriteCheckpoint();});
    const FVector Start=Surface(FVector(SurveyTerrain::MeanRadius,185.,-525.),EyeHeight+33.);
    SetActorLocationAndRotation(Start,FRotationMatrix::MakeFromZX(Start.GetSafeNormal(),Heading).Rotator());
    TActorIterator<ASurveyPort> Ports(GetWorld());
    if(Ports){ Port=*Ports; AddTickPrerequisiteActor(Port); }
    TActorIterator<ASurveyStar> Stars(GetWorld());
    if(Stars) SourceStar=*Stars;
    RestoreWeather(FWeatherLog{});
    for (TActorIterator<ASurveySettlement> Site(GetWorld()); Site; ++Site)
    {
        if (Site->IsQuarry()) Quarry = *Site;
        else Exchange = *Site;
    }
    for(TActorIterator<ASurveyFieldDistrict> Site(GetWorld()); Site; ++Site) FieldDistricts.Add(*Site);
    TActorIterator<ASurveyOrbitalStation> ResearchStation(GetWorld());
    if(ResearchStation) StationActor=*ResearchStation;
    const FVector Parked = Surface(FVector(SurveyTerrain::MeanRadius,775,0),ShipHeight+33.);
    Ship = GetWorld()->SpawnActor<ASurveyShip>(Parked, FRotationMatrix::MakeFromZX(Parked.GetSafeNormal(),Heading).Rotator());
    GetWorld()->GetSubsystem<USurveyScene>()->ShowBody(BodyFrame);
    StartEnvironmentAudio();
}
FVector ASurveyPawn::ShipPosition() const
{
    return Ship->GetActorLocation();
}
double ASurveyPawn::Altitude() const
{
    const FVector Local = SurveySystem::LocalCm(BodyFrame,GetActorLocation(),GetWorld());
    return BodyFrame == ESurveyBody::DeepSpace ? 0. : Local.Size()-SurveyTerrain::GroundRadius(Local,BodyFrame);
}
double ASurveyPawn::SurfaceClearance() const
{
    const FVector P=GetActorLocation();
    return BodyFrame == ESurveyBody::DeepSpace ? 0. : SurveySystem::LocalCm(BodyFrame,P,GetWorld()).Size()-
        WalkingFloor(GetWorld(),P,bFlying?ShipHeight:EyeHeight,BodyFrame);
}
bool ASurveyPawn::IsWithinBoardingRange(const FVector& WorldPosition) const
{
    if(!IsValid(Ship)) return false;
    if(FVector::DistSquared(WorldPosition,ShipPosition())<FMath::Square(850.)) return true;
    const auto& Extended=Ship->BoardingExtension;
    return Extended.Risers && FVector::DistSquared(WorldPosition,Ship->GetActorTransform().TransformPosition(Extended.Bottom))<FMath::Square(420.);
}
void ASurveyPawn::UpdateSurveyLamp()
{
    uint8 Desired=0;
    double ClearanceM=0.;
    double SurfaceLight=0.,SunElevation=0.;
    float SkyGlare=0.f;
    FVector SkyUp=FVector::ZAxisVector;
    auto& LensSettings=Camera->PostProcessSettings;
    const float ReferenceBias=GetDefault<UCameraComponent>()->PostProcessSettings.AutoExposureBias;
    LensSettings.bOverride_AutoExposureBias=true;
    LensSettings.AutoExposureBias=ReferenceBias-(Station.Attached()?.30f:.12f);
    LensSettings.bOverride_WhiteTemp=true;
    LensSettings.WhiteTemp=Station.Attached()?5050.f:4140.f;
    LensSettings.bOverride_ColorSaturation=true;
    LensSettings.ColorSaturation=FVector4(1.f,1.f,1.f,.94f);
    LensSettings.bOverride_BloomIntensity=true;
    LensSettings.BloomIntensity=.19f;
    LensSettings.bOverride_AmbientOcclusionIntensity=true;
    LensSettings.AmbientOcclusionIntensity=.79f;
    LensSettings.bOverride_AmbientOcclusionRadius=true;
    LensSettings.AmbientOcclusionRadius=32.f;
    LensSettings.bOverride_AmbientOcclusionRadiusInWS=true;
    LensSettings.AmbientOcclusionRadiusInWS=true;
    if (SourceStar && BodyFrame!=ESurveyBody::DeepSpace)
    {
        const FVector Centre=SurveySystem::StageCentreM(BodyFrame,GetWorld())*100.,Local=GetActorLocation()-Centre;
        const double Epoch=USurveyScene::Time(GetWorld());
        const FVector ToStar=SurveyEphemeris::BodyRotation(BodyFrame,Epoch).UnrotateVector(
            -SurveyEphemeris::Planet(BodyFrame,Epoch).PositionM).GetSafeNormal();
        SkyUp=Local.GetSafeNormal();
        SunElevation=SkyUp.Dot(ToStar);
        const auto& Planet=SurveyAtmosphere::GetPlanet(uint8(BodyFrame));
        const double DatumM=Local.Size()*.01-Planet.RadiusKm*1000.;
        if(!Station.Attached() && SurveySystem::IsLandable(BodyFrame))
        {
            // A drive change at low altitude leaves the same sky outside the windshield.
            // Fade the surface bounce as the ship rises out of the local landscape.
            SurfaceLight=1.-FMath::SmoothStep(12000.,30000.,Altitude()*.01);
            const double AtmosphereLight=1.-FMath::SmoothStep(90000.,350000.,DatumM);
            const double ExteriorLight=FMath::SmoothStep(-.05,.25,SunElevation)*SourceStar->VisibleSun*AtmosphereLight;
            // Adapt the camera to the red dwarf while preserving a warm sun and cooler skylight.
            LensSettings.WhiteTemp=FMath::Lerp(4140.f,2810.f,float(ExteriorLight));
        }
        if (!Station.Attached() && BodyFrame==ESurveyBody::Ferrum) FerrumSurface::SetDaylightExposure(*Camera,SunElevation,DatumM);
        else if (!Station.Attached())
        {
            const double Day=FMath::SmoothStep(-.04,.22,SunElevation)*(1.-FMath::SmoothStep(90000.,350000.,DatumM));
            const float Stops=BodyFrame==ESurveyBody::Rime ? 1.60f : BodyFrame==ESurveyBody::Cinder ? 1.53f : 1.30f;
            LensSettings.AutoExposureBias=ReferenceBias-FMath::Lerp(.12f,Stops,float(Day));
        }
        const auto Air=SurveyAtmosphere::Sample(Planet,DatumM,FMath::Asin(FMath::Clamp(Local.GetSafeNormal().Z,-1.,1.)));
        SkyGlare=FMath::Clamp(float(Air.PressurePa/4500.),0.f,1.f)*
            FMath::SmoothStep(-.10f,.09f,float(SunElevation));
        if(!SystemFlight.InTransfer() && SunElevation<.04 && DatumM<12000.)
        {
            ClearanceM=FMath::Max(0.,Altitude()*.01);
            if(ClearanceM<3000.) Desired=bFlying ? 2 : 1;
        }
    }
    if(Ship) Ship->Hardware.SetOpticalSky(SkyUp,Ship->GetActorForwardVector(),SkyGlare);
    if (SourceStar)
    {
        SourceStar->SetSkyGlare(SkyGlare,SkyUp);
        SourceStar->UpdateSkyLighting(GetActorLocation(),SkyUp,SunElevation,SurfaceLight);
    }
    if(Desired!=LampMode)
    {
        LampMode=Desired;
        SurveyLamp->SetVisibility(Desired!=0);
        LandingBeam->SetVisibility(Desired==2);
        if(Desired!=0)
        {
            SurveyLamp->SetRelativeLocation(bFlying ? FVector(100.,145.,-85.) : FVector(10.,20.,-35.));
            SurveyLamp->SetAttenuationRadius(bFlying ? 6500.f : 5800.f);
            SurveyLamp->SetInnerConeAngle(bFlying ? 28.f : 15.f);
            SurveyLamp->SetOuterConeAngle(bFlying ? 52.f : 32.f);
            SurveyLamp->SetIntensity(bFlying ? 360.f : 105.f);
        }
    }
    if(Desired!=0)
    {
        SurveyLamp->SetRelativeRotation(FRotator(FMath::Clamp(Pitch-(bFlying ? 16. : 6.),-82.,65.),0.,0.));
        if (Desired==2)
        {
            const float Candela = FMath::Clamp(float(1.8*ClearanceM*ClearanceM),260.f,650000.f);
            LandingBeam->SetRelativeRotation(FRotator(FMath::Clamp(Pitch-17.,-80.,-26.),0.,0.));
            if(FMath::Abs(LandingBeam->Intensity-Candela)>.025f*Candela) LandingBeam->SetIntensity(Candela);
        }
    }
}
void ASurveyPawn::EndPlay(const EEndPlayReason::Type Reason)
{
    if(Reason==EEndPlayReason::Quit || Reason==EEndPlayReason::EndPlayInEditor || Reason==EEndPlayReason::LevelTransition) WriteCheckpoint();
#if !UE_BUILD_SHIPPING
    if(Film) { Film->Stop(); Film.Reset(); }
#endif
    if(FlightOps) FlightOps->Destroy();
    CloseNavigation();
    Super::EndPlay(Reason);
}
FVector2D ASurveyPawn::LookDelta(APlayerController& InputController,double Seconds)
{
    float MouseX,MouseY;
    InputController.GetInputMouseDelta(MouseX,MouseY);
    const double Step=(InputController.IsInputKeyDown(EKeys::LeftAlt)?15.:65.)*FMath::Clamp(Seconds,0.,.05);
    const int Yaw=int(InputController.IsInputKeyDown(EKeys::Right))-int(InputController.IsInputKeyDown(EKeys::Left));
    const int Tilt=int(InputController.IsInputKeyDown(EKeys::Up))-int(InputController.IsInputKeyDown(EKeys::Down));
    const FVector2D Delta(MouseLookScale*MouseX+Step*Yaw,MouseLookScale*MouseY+Step*Tilt);
    const bool External=bFlying?PilotLog.bChase:Crew.bShoulder;
    bLookingAround=InputController.IsInputKeyDown(EKeys::C) ||
        (bFlying && !External && InputController.IsInputKeyDown(EKeys::RightMouseButton));
    if(bLookingAround)
    {
        // The outside camera can orbit the subject. Inside, the eye remains within neck travel.
        const double Azimuth=FreeLook.X+Delta.X;
        FreeLook.X=External?FMath::UnwindDegrees(Azimuth):FMath::Clamp(Azimuth,-80.,80.);
        FreeLook.Y=FMath::Clamp(FreeLook.Y+Delta.Y,External?-66.:-56.,External?73.:67.);
        return FVector2D::ZeroVector;
    }
    FreeLook*=FMath::Exp(-10.*Seconds);
    return Delta;
}

void ASurveyPawn::DisturbGround(FVector ContactCm,FVector Up,double Speed,FVector SoleCenter,FVector Facing)
{
    if(!Ship || !SurveySystem::IsLandable(BodyFrame) || Station.Attached() || bFlying || bRiding) return;
    const FVector Local=SurveySystem::LocalCm(BodyFrame,ContactCm,GetWorld());
    if(FMath::Abs(Local.Size()-SurveyTerrain::GroundRadius(Local.GetSafeNormal(),BodyFrame))>10.) return;
    const auto Air=WeatherHere();
    Ship->Grains->Disturb(BodyFrame,ContactCm,Up,Speed,Air.DensityKgM3,Air.Wind,Air.GravityMS2);
    if(BodyFrame!=ESurveyBody::Meridian || !SurveyTerrain::IsGradedMeridianGround(Local))
        Ship->Grains->LeavePrint(BodyFrame,SoleCenter,Facing,Up,Air.Wind.Size());
}

void ASurveyPawn::ServiceParkedLaunch(double Seconds)
{
    if(!Ship || (Ship->PropellantKg>=SurveyLaunch::TankKg && Ship->Airframe.Spar>=1.)) return;
    bool Connected=Station.Access==EStationAccess::Berthed;
    const bool Resting=!bFlying || (bGearContact && Ship->Hardware.Gear>.95 && PilotLog.Throttle<.02 &&
        PilotLog.Spin.Size()<.08 && SystemFlight.VelocityMS.Size()<.45 && Ship->Hardware.LiftExhaust<.08);
    if(!Connected && Resting && !SystemFlight.InTransfer() && !Station.Attached() && SurveySystem::IsLandable(BodyFrame))
    {
        const FVector Hull=Ship->GetActorLocation();
        auto InApron=[&](FVector Dock){return FVector::DistSquared(Hull,Dock)<FMath::Square(8500.);};
        if(BodyFrame==ESurveyBody::Meridian)
        {
            Connected=(Quarry && InApron(Quarry->ServicePoint())) || (Exchange && InApron(Exchange->ServicePoint()));
            for(int I=0;Port && I<19 && !Connected;++I) Connected=InApron(Port->PadPosition(I));
        }
        else if(auto* District=CurrentDistrict()) Connected=InApron(District->PadPoint());
    }
    if(Connected)
    {
        Ship->PropellantKg=FMath::Min(SurveyLaunch::TankKg,Ship->PropellantKg+12.*Seconds);
        Ship->Airframe.Service(Seconds);
    }
}

void ASurveyPawn::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC || !Ship) return;
    if(bFirstTick)
    {
        bFirstTick=false;
        USurveyInspection::Install(*PC);
        GConfig->GetFloat(TEXT("StarProject.Audio"),TEXT("Master"),MasterLevel,GGameUserSettingsIni);
        GConfig->GetFloat(TEXT("StarProject.Audio"),TEXT("Voice"),VoiceLevel,GGameUserSettingsIni);
        SetSurveyAudio(MasterLevel,VoiceLevel);
        if(bUseLaunchMenu)
        {
            // The desk pauses the level on its first tick. Sample the actual apron sky before that pause.
            if(SourceStar) SourceStar->IlluminateAt(GetActorLocation());
            UpdateSurveyLamp();
            UpdateCrewView(0.,true);
            OpenFrontDesk();
            return;
        }
        bSurveyStarted=true;
        ContinueCheckpoint();
    }
    if (bFrontDeskOpen) { Ship->StopFlightBody(); Ship->StopWalking(); return; }
    if (!bFlying) bOrbitMap=false;
    if (!PortDuty.DispatchOpen() && !NavigationPanel.IsValid() && bFlying && PC->WasInputKeyJustPressed(EKeys::O)) bOrbitMap=!bOrbitMap;
    if (bOrbitMap && PC->WasInputKeyJustPressed(EKeys::Escape)) { bOrbitMap=false; return; }
    if (!PortDuty.DispatchOpen() && !PowerWatch.Open() && !NavigationPanel.IsValid() && PC->WasInputKeyJustPressed(EKeys::Escape)) { Ship->StopFlightBody(); OpenFrontDesk(); return; }
    const bool ManualSave=!NavigationPanel.IsValid() && PC->WasInputKeyJustPressed(EKeys::F5);
    const bool ScheduledSave=bCheckpointEnabled && GetWorld()->GetTimeSeconds()>=NextSave;
    ON_SCOPE_EXIT
    {
        // The window coating, exposure and dust projection need the pose rendered this frame.
        UpdateSurveyLamp();
        UpdateDustView();
        if((ManualSave || ScheduledSave) && WriteCheckpoint() && ManualSave)
        {
#if !UE_BUILD_SHIPPING
            if(Film) return;
#endif
            Report(TEXT("Checkpoint saved"));
        }
    };
#if CSV_PROFILER && !UE_BUILD_SHIPPING
    static const bool bMeasureRoute=FParse::Param(FCommandLine::Get(),TEXT("SurveyFrameTrace"));
    if (bMeasureRoute)
    {
        if (PC->WasInputKeyJustPressed(EKeys::F7) && !Film) Film=FSurveyFilm::Start(*this);
        if (PC->WasInputKeyJustPressed(EKeys::F8) && Film) { Film->Stop(); Film.Reset(); }
        if (PC->WasInputKeyJustPressed(EKeys::F7) && !FCsvProfiler::IsCapturing())
            FCsvProfiler::Get()->BeginCapture(-1,FPaths::ProjectSavedDir()/TEXT("Profiling/CSV"));
        if (PC->WasInputKeyJustPressed(EKeys::F8) && FCsvProfiler::IsCapturing())
            FCsvProfiler::Get()->EndCapture();
    }
#endif
    if(!PowerWatch.Open() || !PowerWatch.bPaused) AdvanceSurveyClock(FMath::Clamp(double(Dt),0.,.5));
    MixEnvironmentAudio(Dt);
    if(StationActor) StationActor->PositionFor(Station,GetActorLocation()*.01);
    if(NavigationPanel.IsValid())
    {
        Ship->StopWalking();
        Ship->StopFlightBody();
        if(Station.Attached()) TickStation(*PC,Dt,false);
        else if(SystemFlight.InTransfer()) TickTransfer(*PC,Dt,false);
        if(!bFlying) UpdateCrewView(Dt,true);
        return;
    }
    if(UpdatePowerWatch(*PC,Dt)) return;
    if(UpdatePortDuty(*PC,Dt)) return;
    if(PC->WasInputKeyJustPressed(EKeys::Tab)){Ship->StopFlightBody(); AcquireTime=0.; OpenDispatch();return;}
    if(PC->WasInputKeyJustPressed(EKeys::N) && !Station.OnFoot()){Ship->StopFlightBody();OpenNavigation();return;}
    if(PC->WasInputKeyJustPressed(EKeys::F9)){if(!ContinueCheckpoint()) Report(TEXT("No valid checkpoint"));return;}
    if(PC->WasInputKeyJustPressed(EKeys::F1))
    {
        if(bFlying) PilotLog.bChase=!PilotLog.bChase;
        else Crew.bShoulder=!Crew.bShoulder;
        FreeLook=FVector2D::ZeroVector;
        SystemFlight.bViewingCityApproach=false;
    }
    if (Station.Attached())
    {
        TickStation(*PC,Dt,true);
        UpdateCrewView(Dt,Station.OnFoot());
        return;
    }
    if (bFlying) HandleDriveKeys(*PC);
    if (SystemFlight.InTransfer())
    {
        if (PC->WasInputKeyJustPressed(EKeys::M))
            MarkPosition(FlightText(TEXT("Mark.Space")).ToString(), GetActorLocation(), TEXT(""));
        TickTransfer(*PC,Dt,true);
        UpdateCrewView(Dt,false);
        return;
    }
    if(PC->WasInputKeyJustPressed(EKeys::R)){ if(bFlying) Scan(); else if(Crew.Place==ECrewPlace::Ground) PulseScanner(); }
    if(Crew.Place==ECrewPlace::Ground && !bFlying) TickSampler(*PC,Dt);
    if(!bFlying && Crew.Place==ECrewPlace::Ground && !bRiding && PC->WasInputKeyJustPressed(EKeys::F) && AcquireTime<=0.)
    {
        if(auto* Desk=NearbyDesk())
        {
            ReachForControl(Desk->GetActorTransform().TransformPosition(FVector(65.,193.7,129.)));
            CrewHandContact::OnTouch(*this,[this,Desk]{if(!NavigationPanel.IsValid() && NearbyDesk()==Desk)InteractWithSurveySite();});
        }
        else if(BodyFrame!=ESurveyBody::Meridian && !FieldAction().IsEmpty())
        {
            ReachForControl({});
            CrewHandContact::OnTouch(*this,[this]{if(!NavigationPanel.IsValid() && !bFlying)InteractWithSurveySite();});
        }
        else if(InteractWithSurveySite()) ReachForControl({});
        if (NavigationPanel.IsValid()) return;
    }
    if (PC->WasInputKeyJustPressed(EKeys::G))
        if (auto* Desk = NearbyDesk())
        {
            ReachForControl(Desk->GetActorTransform().TransformPosition(FVector(-235.,253.5,121.)));
            CrewHandContact::OnTouch(*this,[this,Desk]{if(NearbyDesk()==Desk)Desk->SwitchLockerValve();});
        }
    if(PC->WasInputKeyJustPressed(EKeys::M)) MarkPosition(FString::Printf(TEXT("Field mark %d"),Marks.Num()+1),GetActorLocation(),TEXT(""));
    const float RealDt=Dt;
    Dt = FMath::Min(Dt,.05f);
    const FVector Centre=SurveySystem::StageCentreM(BodyFrame,GetWorld())*100.;
    FVector P = GetActorLocation()-Centre, Up = P.GetSafeNormal();
    // A scripted relocation supplies a new pilot pose between ticks. Discard the
    // old local solver's momentum before processing input at the destination.
    if (bFlying && Ship->HasLocalDynamics() && !GetActorLocation().Equals(Ship->GetActorLocation(),1.))
    {
        Ship->StopFlightBody();
        SystemFlight.VelocityMS=FVector::ZeroVector;
        PilotLog.Spin=FVector::ZeroVector;
        PilotLog.Throttle=0.;
    }
    const FVector2D Look=LookDelta(*PC,Dt);
    if(SystemFlight.bViewingCityApproach && (!Look.IsNearlyZero() || PC->IsInputKeyDown(EKeys::W) ||
        PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::S) || PC->IsInputKeyDown(EKeys::D) ||
        PC->WasInputKeyJustPressed(EKeys::F) ||
        PC->WasInputKeyJustPressed(EKeys::Z))) SystemFlight.bViewingCityApproach=false;
    if (!bFlying)
    {
        const bool OnHull=Crew.Place==ECrewPlace::Cabin || Crew.Place==ECrewPlace::Stairs || Crew.Place==ECrewPlace::Gangway;
        const FVector DeckUp=Crew.Place==ECrewPlace::Stairs?
            CrewStairs::StairUp(Crew.Stair,Ship->BoardingExtension,Up,Ship->GetActorUpVector()):OnHull?Ship->GetActorUpVector():Up;
        const FVector WalkUp=bRiding && Port?Port->CarFrame().GetUnitAxis(EAxis::Z):DeckUp;
        FVector Tangent=FVector::VectorPlaneProject(Heading,WalkUp).GetSafeNormal();
        if(Tangent.IsNearlyZero())
        {
            FVector Side;
            WalkUp.FindBestAxisVectors(Tangent,Side);
        }
        Heading=Tangent.RotateAngleAxis(Look.X,WalkUp);
        Pitch=FMath::Clamp(Pitch+Look.Y,-85.,85.);
    }
    if(!bFlying && BodyFrame==ESurveyBody::Meridian && Crew.Place==ECrewPlace::Ground && Port && RideExpress(*PC,RealDt))
    { UpdateCrewView(RealDt,true); return; }
    if(CrewInput(*PC,FMath::Min(RealDt,.12f))) {UpdateCrewView(Dt,true); return;}
    if(bFlying) {TickLocalFlight(*PC,RealDt,Centre+P,Look); UpdateCrewView(Dt,false); return;}
    auto Axis=[PC](FKey A,FKey B) { return int(PC->IsInputKeyDown(A))-int(PC->IsInputKeyDown(B)); };
    const FVector Right=FVector::CrossProduct(Up,Heading).GetSafeNormal();
    const FVector Move=Heading*Axis(EKeys::W,EKeys::S)+Right*Axis(EKeys::D,EKeys::A);
    const bool Run=PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
    FVector Velocity=SystemFlight.VelocityMS*100.;
    const auto Air=WeatherHere();
    DesiredFootVelocity=Move.GetClampedToMaxSize(1.)*(Run?SurfaceRunSpeedCmS:SurfaceWalkSpeedCmS);
    const FVector Eye=Ship->Walk(BodyFrame,Centre+P,DesiredFootVelocity,
        PC->WasInputKeyJustPressed(EKeys::SpaceBar),RealDt,Velocity,Air.DensityKgM3,Air.Wind);
    Up=(Eye-Centre).GetSafeNormal();
    Heading=FVector::VectorPlaneProject(Heading,Up).GetSafeNormal();
    SetActorLocationAndRotation(Eye,FRotationMatrix::MakeFromZX(Up,Heading).Rotator());
    VerticalSpeed=Velocity.Dot(Up)*.01;
    JumpSpeed=Velocity.Dot(Up);
    SystemFlight.PositionM=Eye*.01;
    SystemFlight.VelocityMS=Velocity*.01;
    SystemFlight.CabinUp=Up;
    UpdateCrewView(RealDt,Ship->BootSupported());

}
ASurveySettlement* ASurveyPawn::NearbyDesk() const
{
    if (bFlying || bRiding) return nullptr;
    const FVector P = GetActorLocation();
    for (ASurveySettlement* Site : {Exchange.Get(), Quarry.Get()})
        if (Site && FVector::DistSquared(P, Site->ServicePoint()) <= FMath::Square(220.)) return Site;
    return nullptr;
}
