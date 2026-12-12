#include "SurveyMode.h"
#include "SurveyFreight.h"
#include "SurveyOrbitalStation.h"
#include "MeridianCommsArray.h"
#include "SurveyOrbitSystem.h"
#include "MeridianStationMesh.h"
#include "SurveyVessel.h"
#include "Widgets/Text/STextBlock.h"
#include "SurveyAtmosphereModel.h"
#include "SurveySettlement.h"
#include "SurveyPort.h"
#include "SurveyRover.h"
#include "Engine/Canvas.h"
#include "Engine/GameViewportClient.h"
#include "SurveyTerrain.h"
#include "CollisionQueryParams.h"
#include "SurveyWorld.h"
#include "EngineUtils.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "InputCoreTypes.h"
#include "Misc/ScopeExit.h"
#include "Misc/App.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr double EyeHeight = 175.;
constexpr double ShipHeight = 220.;
FVector Surface(const FVector& Direction, double Height)
{
    return Direction.GetSafeNormal() * (SurveyTerrain::GroundRadius(Direction) + Height);
}

// Standing height includes climbable ledges below the feet. Head-high rock walls
// are handled by the body sweep rather than being treated as a new floor.
double WalkingFloor(UWorld* World, const FVector& Eye, double Clearance=EyeHeight)
{
    const FVector Up=Eye.GetSafeNormal();
    const double Ground=SurveyTerrain::GroundRadius(Up);
    const FVector Feet=Eye-Up*Clearance;
    FHitResult Hit;
    if (World->LineTraceSingleByChannel(Hit,Feet+Up*32.,Up*(Ground-3.),ECC_GameTraceChannel1)
        && FVector::DotProduct(Hit.ImpactNormal,Up)>.55)
        return FMath::Max(Ground,Hit.ImpactPoint.Size());
    // On a convex edge the body can contact a sloping face while the short
    // foot probe starts inside it. Restore standing height before handling input.
    if (Clearance==EyeHeight && Feet.Size()>Ground+1. &&
        World->OverlapBlockingTestByChannel(Eye-Up*66.,FQuat::FindBetweenNormals(FVector::ZAxisVector,Up),
            ECC_GameTraceChannel1,FCollisionShape::MakeCapsule(32.f,75.f)) &&
        World->LineTraceSingleByChannel(Hit,Eye,Feet-Up*4.,ECC_GameTraceChannel1) &&
        !Hit.bStartPenetrating && FVector::DotProduct(Hit.ImpactNormal,Up)>.55)
        return FMath::Max(Ground,Hit.ImpactPoint.Size());
    return Ground;
}

// Sample the middle of each skid sole in the vessel's actual pose.
struct FSkidContact
{
    double MinGap=DBL_MAX, MaxGap=-DBL_MAX;
    bool Aligned=false;
};

FSkidContact SampleSkids(UWorld* World,const FVector& Center,const FQuat& Frame)
{
    FSkidContact Contact;
    FVector Ground[4];
    int Index=0;
    for(double X : {-575.5,284.5})
        for(double Y : {-119.,119.})
        {
            const FVector Sole=Center+Frame.RotateVector(FVector(X,Y,-ShipHeight));
            const FVector Up=Sole.GetSafeNormal();
            const double Radius=WalkingFloor(World,Sole+Up*180.,0.);
            Ground[Index++]=Up*Radius;
            const double Gap=Sole.Size()-Radius;
            Contact.MinGap=FMath::Min(Contact.MinGap,Gap);
            Contact.MaxGap=FMath::Max(Contact.MaxGap,Gap);
        }
    const FVector Along=(Ground[2]-Ground[0])+(Ground[3]-Ground[1]);
    const FVector Across=(Ground[1]-Ground[0])+(Ground[3]-Ground[2]);
    FVector Normal=FVector::CrossProduct(Along,Across).GetSafeNormal();
    if(Normal.Dot(Center)<0.) Normal=-Normal;
    Contact.Aligned=Frame.GetUpVector().Dot(Normal)>=FMath::Cos(FMath::DegreesToRadians(2.))
        && Contact.MaxGap-Contact.MinGap<=8.;
    return Contact;
}

double PedestrianFloor(UWorld* World,const AActor& Vessel,const FVector& Eye)
{
    const double Ground=WalkingFloor(World,Eye);
    if(FVector::DistSquared(Eye,Vessel.GetActorLocation())>FMath::Square(1200.)) return Ground;
    const FVector Up=Eye.GetSafeNormal(),Feet=Eye-Up*EyeHeight;
    FHitResult Hit;
    // The leading half of the boot reaches the next tread before the torso touches the sill.
    if(World->SweepSingleByChannel(Hit,Feet+Up*60.,Feet-Up*170.,FQuat::Identity,
        ECC_GameTraceChannel3,FCollisionShape::MakeSphere(12.f)) && Hit.GetActor()==&Vessel)
        return FMath::Max(Ground,Hit.ImpactPoint.Size());
    return Ground;
}

FVector SweepRock(UWorld* World,const FVector& Start,const FVector& End,bool Flying, ECollisionChannel Channel=ECC_GameTraceChannel1,FVector BodyUp=FVector::ZeroVector)
{
    const FVector Up=BodyUp.IsNearlyZero()?Start.GetSafeNormal():BodyUp;
    // Keep shoe-height chips traversable. The upper part of the capsule blocks boulders.
    const FVector Offset=Flying ? FVector::ZeroVector : Up*(-66.);
    const FCollisionShape Shape=Flying ? FCollisionShape::MakeSphere(160.f) : FCollisionShape::MakeCapsule(32.f,75.f);
    FHitResult Hit;
    const FVector Delta=End-Start;
    const FQuat Rotation=FQuat::FindBetweenNormals(FVector::ZAxisVector,Up);
    if (Delta.IsNearlyZero() || !World->SweepSingleByChannel(Hit,Start+Offset,End+Offset,Rotation,Channel,Shape))
        return End;
    if (Hit.bStartPenetrating && Hit.PenetrationDepth > 0.)
    {
        const FVector Resolved = Start + Hit.Normal * (Hit.PenetrationDepth + 1.);
        FHitResult Retry;
        if (!World->SweepSingleByChannel(Retry,Resolved+Offset,Resolved+Offset+Delta,Rotation,Channel,Shape))
            return Resolved + Delta;
        return Resolved;
    }
    const FVector Contact=Start+Delta*FMath::Max(0.,double(Hit.Time)-.002);
    const FVector Remaining=End-Contact;
    const FVector Slide=Remaining-FMath::Min(0.,FVector::DotProduct(Remaining,Hit.Normal))*Hit.Normal;
    if (!Slide.IsNearlyZero() && !World->SweepSingleByChannel(Hit,Contact+Offset,Contact+Offset+Slide,Rotation,Channel,Shape))
        return Contact+Slide;
    return Contact;
}

AActor* MakeBody(UWorld* World)
{
    auto* Body = World->SpawnActor<AActor>();
    auto* Root = NewObject<USceneComponent>(Body);
    Body->SetRootComponent(Root);
    Root->RegisterComponent();
    return Body;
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
    if (!TActorIterator<ASurveyPlanet>(GetWorld()))
        GetWorld()->SpawnActor<ASurveyPlanet>();
    if (!TActorIterator<ASurveyStar>(GetWorld()))
        GetWorld()->SpawnActor<ASurveyStar>(ASurveyStar::InitialPosition(), FRotator::ZeroRotator);
    TActorIterator<ASurveyPort> Ports(GetWorld());
    if (Ports) {
        ASurveySettlement::InstallSites(GetWorld(), **Ports);
        TActorIterator<ASurveyOrbitalStation> Existing(GetWorld());
        auto* Station = Existing ? *Existing : GetWorld()->SpawnActor<ASurveyOrbitalStation>();
        if (Station) Station->InitializeOrbit(**Ports);
    }
    auto* System=GetWorld()->SpawnActor<ASurveyOrbitSystem>();
    if(System&&System->LoadAtlas())AMeridianCommsArray::Deploy(GetWorld(),*System);
    else UE_LOG(LogTemp,Error,TEXT("Could not initialize the orbital atlas"));
    Super::StartPlay();
}

ASurveyPawn::ASurveyPawn()
{
    PrimaryActorTick.bCanEverTick = true;
    // Resolve movement against this frame's port and collision geometry before UE samples the camera.
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Body")));
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("View"));
    Camera->SetupAttachment(RootComponent);
}
void ASurveyPawn::BeginPlay()
{
    Super::BeginPlay();
    TActorIterator<ASurveyOrbitalStation> Stations(GetWorld());
    // Station detail reads the finished view in PostUpdateWork. Flight never waits on it.
    if(Stations) OrbitalStation=*Stations;
    if(TActorIterator<ASurveyOrbitSystem> Systems(GetWorld());Systems&&Systems->Meridian()!=INDEX_NONE)
    {OrbitSystem=*Systems;AddTickPrerequisiteActor(OrbitSystem);}
    for(TActorIterator<AMeridianCommsArray> Arrays(GetWorld());Arrays;++Arrays)
    {
        if(Arrays->Elements().Id==AMeridianCommsArray::AtlasId)CommsArray=*Arrays;
        if(OrbitSystem)ArrayActors.Add(OrbitSystem->Find(Arrays->Elements().Id),*Arrays);
        AddTickPrerequisiteActor(*Arrays);
    }
    Profile=TEXT("MeridianJournal");
    const FString Cmd=FCommandLine::Get();
    FString TestProfile;
    const bool HasTestProfile=FParse::Value(*Cmd,TEXT("SurveyTestProfile="),TestProfile) && !TestProfile.IsEmpty()
        && TestProfile.Len()<48 && TestProfile==FPaths::MakeValidFileName(TestProfile);
    const bool Testing=Cmd.Contains(TEXT("Automation RunTests")) || GetWorld()->WorldType==EWorldType::PIE;
    bCheckpointEnabled=!Testing || HasTestProfile;
    if(HasTestProfile) Profile=TEXT("SurveyTest_")+TestProfile;
    NextSave=30.;
    if(auto* Viewport=GetWorld()->GetGameViewport())
        Viewport->OnCloseRequested().AddWeakLambda(this,[this](FViewport*){WriteCheckpoint();});
    SetActorLocation(Surface(FVector::XAxisVector,EyeHeight+33.));
    TActorIterator<ASurveyPort> Ports(GetWorld());
    if(Ports) Port=*Ports;
    TActorIterator<ASurveyFreight> Networks(GetWorld());
    Freight=Networks ? *Networks : GetWorld()->SpawnActor<ASurveyFreight>();
    if(Freight) Freight->Initialize();
    for (TActorIterator<ASurveySettlement> Site(GetWorld()); Site; ++Site)
    {
        if (Site->IsQuarry()) Quarry = *Site;
        else Exchange = *Site;
    }
    BuildQuantumBeacons();
    Ship = MakeBody(GetWorld());
    Ship->SetActorLocation(Surface(FVector(SurveyTerrain::MeanRadius,775,0),ShipHeight+33.));
    if(Port){
        const FVector Stand=Port->PadPosition(0),Up=Stand.GetSafeNormal();
        Ship->SetActorLocation(Stand+Up*ShipHeight);
        SetActorLocation(Stand+Up*EyeHeight+FVector::CrossProduct(Up,Heading).GetSafeNormal()*-460.+Heading*220.);
    }
    if(!Port) SetActorLocation(Surface(ShipPosition()+FVector::CrossProduct(ShipPosition().GetSafeNormal(),Heading).GetSafeNormal()*-460.+Heading*220.,EyeHeight));
    Ship->SetActorRotation(FRotationMatrix::MakeFromZX(Ship->GetActorLocation().GetSafeNormal(),Heading).Rotator());
    SurveyVessel::Build(*Ship,LadderStages,HatchDoor,HatchArmour,Wings,LandingSkids);
    UpdateVesselMechanisms(0.f);
    if (Port)
    {
        // The south wall of Hangar 01 is 49 m from its centre. Park on the
        // outdoor ground beyond it, clear of the ship and its approach.
        const FVector GroundDir = (Port->PadPosition(0) - Port->GetActorRightVector() * 8500.).GetSafeNormal();
        const FVector Ground = GroundDir * SurveyTerrain::GroundRadius(GroundDir);
        Rover = GetWorld()->SpawnActor<ASurveyRover>();
        if (Rover && !Rover->ParkNear(Ground, Port->GetActorForwardVector(), *this))
        {
            Rover->Destroy();
            Rover = nullptr;
            UE_LOG(LogTemp, Warning, TEXT("TR-06 could not find clear ground outside Hangar 01."));
        }
    }
    InstallCockpitProjection();
    RefreshSkidContact();
}
double ASurveyPawn::Altitude() const
{
    return GroundClearanceAt(GetActorLocation());
}
FVector ASurveyPawn::PlanetCenterAt(FVector Point) const
{
    return OrbitSystem?OrbitSystem->Position(OrbitSystem->NearestPlanet(Point),OrbitSystem->Seconds()):FVector::ZeroVector;
}
double ASurveyPawn::GroundClearanceAt(FVector Point) const
{
    return OrbitSystem?OrbitSystem->HeightCm(Point,OrbitSystem->NearestPlanet(Point)):Point.Size()-SurveyTerrain::GroundRadius(Point);
}
SurveyAtmosphere::FSample ASurveyPawn::ExteriorSample(FVector Point) const
{
    const int I=OrbitSystem?OrbitSystem->NearestPlanet(Point):INDEX_NONE;
    const FVector Offset=Point-PlanetCenterAt(Point);
    const auto& Planet=SurveyAtmosphere::GetPlanet(OrbitSystem?OrbitSystem->Orbits()[I].Profile:0);
    return SurveyAtmosphere::Sample(Planet,(Offset.Size()*.00001-Planet.RadiusKm)*1000.,FMath::Asin(Offset.GetSafeNormal().Z));
}
void ASurveyPawn::CarryOrbitFrame(double Before,double Now)
{
    if(!Ship||!OrbitSystem||DrivePhase==EQuantumPhase::Travelling)return;
    const int Planet=OrbitSystem->NearestPlanet(ShipPosition());
    if(Planet==OrbitSystem->Meridian())return;
    const FVector Center=OrbitSystem->Position(Planet,Before);
    const double Range=(OrbitSystem->Orbits()[Planet].RadiusKm+60000.)*1.e5;
    if(FVector::DistSquared(ShipPosition(),Center)>Range*Range)return;
    const FVector Delta=OrbitSystem->Position(Planet,Now)-Center;
    Ship->AddActorWorldOffset(Delta);
    if(FVector::DistSquared(GetActorLocation(),Center)<Range*Range)AddActorWorldOffset(Delta);
}
double ASurveyPawn::SurfaceClearance() const
{
    const FVector P=GetActorLocation();
    if(!PlanetCenterAt(P).IsZero())return GroundClearanceAt(P);
    return P.Size()-WalkingFloor(GetWorld(),P,bFlying?ShipHeight:EyeHeight);
}
void ASurveyPawn::EndPlay(const EEndPlayReason::Type Reason)
{
    if(Reason==EEndPlayReason::Quit || Reason==EEndPlayReason::EndPlayInEditor || Reason==EEndPlayReason::LevelTransition) WriteCheckpoint();
    CloseNavigation();
    Super::EndPlay(Reason);
}
void ASurveyPawn::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC || !Ship) return;
    UpdateVesselMechanisms(Dt);
    if(bFirstTick){bFirstTick=false;ContinueCheckpoint();}
    if(Freight) Freight->Stream(GetActorLocation(),ShipPosition());
    if (IsValid(Freight) && Delivery.Get().Schema == 0) Delivery.Initialize(Freight->Sites());
    const double RealSeconds = FApp::GetDeltaTime();
    if (NavigationPanel.IsValid())
    {
        Delivery.Observe(Dt, RealSeconds, false, 0., false, false, false, IsShipLanded());
        return;
    }
    const bool AirborneAtStart = !IsShipLanded();
    const FVector VelocityAtStart = HullVelocity;
    const EQuantumPhase PhaseAtStart = DrivePhase;
    const bool Restoring = PC->WasInputKeyJustPressed(EKeys::F9);
    bool QuantumMotion = false;
    double ManualKm = 0.;
    const float SimulationSeconds = Dt;
    ON_SCOPE_EXIT
    {
        if (!Restoring)
        {
            const bool Operating = AirborneAtStart || !IsShipLanded();
            const bool Jump = PhaseAtStart != EQuantumPhase::Travelling && DrivePhase == EQuantumPhase::Travelling;
            Delivery.Observe(SimulationSeconds, RealSeconds, Operating, ManualKm, QuantumMotion, Jump,
                Jump && DriveRoute.IsTransfer(), IsShipLanded(), DeckStatus == EDeckStatus::Landing,
                DeckStatus == EDeckStatus::AlignGear || (AirborneAtStart && IsShipLanded()));
            if (AirborneAtStart && !IsShipLanded() && !QuantumMotion && SimulationSeconds >= .004f)
                Delivery.ObserveCargoAcceleration(SimulationSeconds,
                    FVector::Dist(VelocityAtStart, HullVelocity) * .01 / SimulationSeconds);
        }
    };
    if (bDrivingRover)
    {
        QuantumMotion = TickQuantum(false, false, 0, Dt);
        if (!QuantumMotion) ManualKm = CoastVessel(Dt);
        TickRover(*PC, Dt);
        return;
    }
    if(PC->WasInputKeyJustPressed(EKeys::F10)){OpenDeveloperMenu();return;}
    if(bCheckpointEnabled && GetWorld()->GetTimeSeconds()>=NextSave){NextSave=GetWorld()->GetTimeSeconds()+30.;WriteCheckpoint();}
    FVector P=GetActorLocation();
    const FVector Center=PlanetCenterAt(P);
    const bool Away=!Center.IsZero();
    const double BodyRadius=Away?(P-Center).Size()-GroundClearanceAt(P):SurveyTerrain::MeanRadius;
    FVector Up=(P-Center).GetSafeNormal();
    float Dx,Dy;
    PC->GetInputMouseDelta(Dx,Dy);
    const FVector2D InputRate=FVector2D(Dx,-Dy)/FMath::Max(Dt,.001f);
    MouseCue=FMath::Lerp(MouseCue,bFlying ? (InputRate*.006).GetClampedToMaxSize(1.) : FVector2D::ZeroVector,1.-FMath::Exp(-Dt*15.));
    const FTransform Hull=Ship->GetActorTransform();
    const FVector LocalEye=Hull.InverseTransformPosition(P);
    const bool NearDoor=SurveyVessel::NearExteriorDoor(LocalEye);
    if(PC->WasInputKeyJustPressed(EKeys::H))
    {
        if(bFlying) bHatchOpen=!bHatchOpen;
        else if((NearDoor && LocalEye.Y< -255.) || (bInCabin && LocalEye.Y< -50. && FMath::Abs(LocalEye.X-220.)<75.)) bHatchOpen=false;
    }
    if(bFlying && PC->WasInputKeyJustPressed(EKeys::K) && (DeckStatus!=EDeckStatus::Landed || bWingsExtended))
        bWingsExtended=!bWingsExtended;
    const int BeaconCycle=int(PC->WasInputKeyJustPressed(EKeys::MouseScrollDown))-int(PC->WasInputKeyJustPressed(EKeys::MouseScrollUp));
    const bool InTransit=TickQuantum(bFlying && PC->IsInputKeyDown(EKeys::B),
        bFlying && PC->IsInputKeyDown(EKeys::LeftMouseButton),BeaconCycle,Dt);
    QuantumMotion = InTransit;
    if(bFlying && (PC->WasInputKeyJustPressed(EKeys::X) || PC->WasInputKeyJustPressed(EKeys::F)))
    {
        EnterCabin(SurveyVessel::AisleEye);
        return;
    }
    if(bFlying && InTransit) return;
    if(!bFlying)
    {
        if(!InTransit) ManualKm = CoastVessel(Dt);
        const FTransform NewHull=Ship->GetActorTransform();
        if(bInCabin || (bExteriorSuit && LocalEye.SizeSquared()<FMath::Square(1800.)))
        {
            P=NewHull.TransformPosition(LocalEye);
            SuitDrift=InTransit?FVector::ZeroVector:(P-GetActorLocation())/FMath::Max(double(Dt),1.e-6);
            SetActorLocation(P);
        }
        if(bExteriorSuit || (!bInCabin && NearDoor && !IsShipLanded() &&
            SurfaceClearance()>EyeHeight+70.))
        {
            bExteriorSuit=true;
            MoveSuit(*PC,Dt,Dx,Dy);
            return;
        }
    }
    const bool AimLocked=bFlying && DeckStatus==EDeckStatus::Landed;
    // Read the same hull frame that carries the pilot's camera. In this frame
    // +Y is screen right and +Z is screen up, even when inverted or vertical.
    FQuat FlightFrame=Ship->GetActorQuat();
    double AppliedMouseBank=MouseBank;
    if(bFlying)
    {
        double RollDelta=SurveyFlight::Roll(RollRate,int(PC->IsInputKeyDown(EKeys::E))-int(PC->IsInputKeyDown(EKeys::Q)),Dt);
        if(!AimLocked && Dt>UE_SMALL_NUMBER)
        {
            const FVector AimAxis(0.,-Dy,Dx);
            const FVector BeforeUp=FlightFrame.UnrotateVector(Up);
            FlightFrame*=FQuat::MakeFromRotationVector(AimAxis*FMath::DegreesToRadians(.45));
            // A diagonal turn can also twist the horizon. Cancel that twist
            // about the new nose, independently of the requested sightline.
            // The horizon is a line (modulo pi) and vanishes at vertical.
            const FVector AfterUp=FlightFrame.UnrotateVector(Up);
            const FVector2D BeforeHorizon(BeforeUp.Z,BeforeUp.Y), AfterHorizon(AfterUp.Z,AfterUp.Y);
            const double HorizonWeight=FMath::SmoothStep(0.,.2,FMath::Min(BeforeHorizon.Size(),AfterHorizon.Size()));
            const double Twist=FMath::Atan2(FVector2D::CrossProduct(AfterHorizon,BeforeHorizon),
                FVector2D::DotProduct(AfterHorizon,BeforeHorizon));
            const double LineTwist=.5*FMath::Atan2(FMath::Sin(2.*Twist),FMath::Cos(2.*Twist));
            FlightFrame*=FQuat(FVector::ForwardVector,HorizonWeight*LineTwist);
            const double NextBank=FMath::Lerp(MouseBank,FMath::Clamp(.25*Dx/Dt,-12.,12.),1.-FMath::Exp(-Dt/.24));
            RollDelta+=NextBank-MouseBank;
            AppliedMouseBank=NextBank;
        }
        FlightFrame*=FQuat(FVector::ForwardVector,FMath::DegreesToRadians(-RollDelta));
        FlightFrame.Normalize();
    }
    else
    {
        Heading=FVector::VectorPlaneProject(Heading,Up).GetSafeNormal().RotateAngleAxis(Dx*.16,Up);
        Pitch=FMath::Clamp(Pitch+Dy*.16,-85.,85.);
    }
    if(bInCabin)
    {
        if(PC->WasInputKeyJustPressed(EKeys::F5)) WriteCheckpoint();
        if(PC->WasInputKeyJustPressed(EKeys::F9)){ContinueCheckpoint();return;}
        TickCabin(*PC,Dt,Dx);
        return;
    }
    if(TravelTarget!=INDEX_NONE){
        AdvanceInteriorTrip(Dt);
        SetActorRotation(FRotationMatrix::MakeFromZX(GetActorLocation().GetSafeNormal(),Heading).Rotator());
        Camera->SetRelativeRotation(FRotator(Pitch,0,0));
        return;
    }
    const bool Use=PC->WasInputKeyJustPressed(EKeys::F);
    const bool UseShip=Use && (bFlying || (!bRiding && NearDoor));
    if (Use && !UseShip && !bFlying && !bRiding && IsValid(Rover) &&
        P.Size() - WalkingFloor(GetWorld(), P) <= EyeHeight + 12. && Rover->CanBoard(P, *this))
    {
        bDrivingRover = true;
        RoverYaw = RoverPitch = JumpSpeed = VerticalSpeed = 0.;
        RoverExitSide = Rover->GetActorTransform().InverseTransformPosition(P).Y < 0. ? -1. : 1.;
        TickRover(*PC, 0.f);
        return;
    }
    if(Use && !UseShip && UseFreightTerminal())return;
    if(Use && !UseShip && Port && !bRiding){
        const int Stop=Port->NearbyInteriorStop(GetActorLocation());
        if(Stop!=INDEX_NONE){OpenTransitPanel(Stop);return;}
    }
    if(PC->WasInputKeyJustPressed(EKeys::N)){OpenNavigation();return;}
    if(PC->WasInputKeyJustPressed(EKeys::F5) && WriteCheckpoint()) Report(TEXT("Checkpoint saved"));
    if(PC->WasInputKeyJustPressed(EKeys::F9)){if(!ContinueCheckpoint()) Report(TEXT("No valid checkpoint"));return;}
    if(PC->WasInputKeyJustPressed(EKeys::R)) Scan();
    if(Use && !UseShip) UseSurveyDesk();
    if (PC->WasInputKeyJustPressed(EKeys::G))
        if (auto* Desk = NearbyDesk()) Desk->SwitchLockerValve();
    if(PC->WasInputKeyJustPressed(EKeys::M)) MarkPosition(FString::Printf(TEXT("Field mark %d"),Marks.Num()+1),GetActorLocation(),TEXT(""));
    const float RealDt=Dt;
    // Flight sweeps the whole displacement. Use elapsed time so cruise speed also holds on slow frames.
    if(!bFlying) Dt=FMath::Min(Dt,.05f);
    if(Port && !bFlying && !bRiding && PC->WasInputKeyJustPressed(EKeys::T)){
        const int Stop=Port->NearbyInteriorStop(P);
        if(Stop!=INDEX_NONE && Port->Stops()[Stop].Network.ToString().StartsWith(TEXT("Metro"))){
            TravelTarget=Port->RequestMetro(Stop);TravelTime=0.;
            return;
        }
        bRiding=Port->RequestTrip(Port->NearbyStation(P));
    }
    if(bRiding)
    {
        JumpSpeed=0.;
        if(Port->IsMoving())
        {
            SetActorLocation(Port->PassengerEye());
            SetActorRotation(FRotationMatrix::MakeFromZX(Up,Heading).Rotator());
            Camera->SetRelativeRotation(FRotator(Pitch,0,0));
            return;
        }
        P=Port->StationExit(Port->CityBound());
        bRiding=false;
    }
    auto Axis = [PC](FKey A, FKey B) { return int(PC->IsInputKeyDown(A))-int(PC->IsInputKeyDown(B)); };
    if(UseShip) bHatchOpen=!bHatchOpen;
    const FVector MoveStart=P;
    const double OldFloor=bFlying?0.:Away?BodyRadius:PedestrianFloor(GetWorld(),*Ship,P);
    const bool Grounded=!bFlying && (P-Center).Size()-OldFloor<=EyeHeight+1.;
    Up = (P-Center).GetSafeNormal();
    const FVector Right = bFlying ? FlightFrame.GetRightVector() : FVector::CrossProduct(Up,Heading).GetSafeNormal();
    const FVector View = FlightFrame.GetForwardVector();
    FVector Move = (bFlying ? View : Heading)*Axis(EKeys::W,EKeys::S) + Right*Axis(EKeys::D,EKeys::A);
    if (bFlying) Move += FlightFrame.GetUpVector()*Axis(EKeys::SpaceBar,EKeys::LeftControl);
    const FVector Delta=bFlying ? SurveyFlight::Thrust(HullVelocity,Move,
        CruiseLimitMS(((P-Center).Size()-BodyRadius)*.01),PC->IsInputKeyDown(EKeys::LeftShift),
        PC->IsInputKeyDown(EKeys::LeftAlt),Dt) : Move.GetClampedToMaxSize(1.)*(NearDoor?190.:560.)*Dt;
    double NextRadius = (P-Center).Size() + FVector::DotProduct(Delta,Up);
    const FVector NextUp = (P-Center+Delta).GetSafeNormal();
    if (Grounded && JumpSpeed<=0.)
    {
        const double StepFloor = Away?BodyRadius:PedestrianFloor(GetWorld(),*Ship,NextUp*NextRadius);
        if (StepFloor >= OldFloor-32.) NextRadius=StepFloor+EyeHeight;
    }
    P = bFlying ? P+Delta : Center+NextUp*NextRadius;
    if (!bFlying)
    {
        if (PC->WasInputKeyJustPressed(EKeys::SpaceBar) && Grounded) JumpSpeed = 450.;
        const double HeightM = ((P-Center).Size()-BodyRadius)*.01;
        const int PlanetIndex=Away?OrbitSystem->Orbits()[OrbitSystem->NearestPlanet(P)].Profile:0;
        JumpSpeed -= 100. * SurveyAtmosphere::GravityAtAltitude(SurveyAtmosphere::GetPlanet(PlanetIndex), HeightM) * Dt;
        P += Up*JumpSpeed*Dt;
    }
    P=SweepRock(GetWorld(),MoveStart,P,bFlying);
    if(!bFlying && FVector::DistSquared(P,ShipPosition())<FMath::Square(1600.))
        P=SweepRock(GetWorld(),MoveStart,P,false,ECC_GameTraceChannel2);
    const double Floor=bFlying ? ShipHeight : EyeHeight;
    // Probe from the previous foot height as well as the destination so a fast descent
    // cannot start the support trace inside a slab and skip its upper face.
    const double R=(P-Center).Size();
    const FVector Radial=(P-Center).GetSafeNormal(),Probe=Center+Radial*FMath::Max(R,(MoveStart-Center).Size());
    const double Support=Away?BodyRadius:bFlying?WalkingFloor(GetWorld(),Probe,Floor):PedestrianFloor(GetWorld(),*Ship,Probe);
    if(!bFlying) Heading=FVector::VectorPlaneProject(Heading,Radial).GetSafeNormal();
    double RequiredHeight=Floor;
    FSkidContact Skids;
    if(bFlying)
    {
        // Project the tilted hull envelope onto the surface normal. Move the
        // ship clear of the pad while preserving the pilot's requested aim.
        const FVector LocalUp=FlightFrame.UnrotateVector(Radial);
        RequiredHeight=950.*FMath::Abs(LocalUp.X)+292.*FMath::Abs(LocalUp.Y)
            +FMath::Max(ShipHeight*LocalUp.Z,-230.*LocalUp.Z);
        if(R-Support<2200.)
        {
            for(const auto& Foil:Wings)
            {
                if(!Foil->GetStaticMesh()) continue;
                const auto& Mount=Foil->GetRelativeTransform();
                const FVector N=Mount.InverseTransformVectorNoScale(LocalUp);
                const FBox Box=Foil->GetStaticMesh()->GetBoundingBox();
                const double Bottom=LocalUp.Dot(Mount.TransformPosition(Box.GetCenter()))-N.GetAbs().Dot(Box.GetExtent());
                RequiredHeight=FMath::Max(RequiredHeight,-Bottom);
            }
        }
        if(!Away&&R-Support<1500.)
        {
            Skids=SampleSkids(GetWorld(),P,FlightFrame);
            if(Skids.Aligned)
                RequiredHeight=FMath::Max(110.,R-Support-Skids.MinGap);
        }
    }
    const double SupportLift=FMath::Max(0.,Support+RequiredHeight-R);
    if (R <= Support+RequiredHeight)
    {
        P = Center+Radial*(Support+RequiredHeight);
        JumpSpeed = 0;
    }
    if(!bFlying && AccessPose>=FullTravel-.01f)
    {
        const FVector Next=Hull.InverseTransformPosition(P);
        if(LocalEye.Y<=-100. && Next.Y> -100. &&
            FMath::Abs(Next.X-220.)<43. && FMath::Abs(Next.Z-SurveyVessel::AisleEye.Z)<18.)
        {
            bInCabin=true;
            CabinYaw=Hull.InverseTransformVectorNoScale(Heading).Rotation().Yaw;
            JumpSpeed=0.;
        }
    }
    const bool LandedOnSkids=bFlying && Skids.Aligned && Skids.MinGap+SupportLift<=2. && Skids.MaxGap+SupportLift<=8.;
    if(LandedOnSkids && IsValid(OrbitalStation)) {
        using namespace MeridianStation;
        const FTransform& Deck=OrbitalStation->GetActorTransform();
        FVector Local=Deck.InverseTransformPosition(P);
        // All four probes have found support. Settle the small residual cant
        // onto the planar berth, keeping yaw and the pilot's horizontal position.
        if(FVector2D(Local.X-PadCenterX*100.,Local.Y-PadCenterY*100.).SizeSquared()<FMath::Square(3200.) &&
            FMath::Abs(Local.Z-DeckZ*100.-ShipHeight)<32.) {
            Local.Z=DeckZ*100.+ShipHeight;
            P=Deck.TransformPosition(Local);
            FlightFrame=FRotationMatrix::MakeFromZX(Deck.GetUnitAxis(EAxis::Z),FlightFrame.GetForwardVector()).ToQuat();
            AppliedMouseBank=0.;
        }
    }
    FlightSpeedMS=FVector::Dist(P,MoveStart)/(100.*FMath::Max(RealDt,.0001f));
    if (bFlying) ManualKm = FlightSpeedMS * RealDt * .001;
    VerticalSpeed=((P-Center).Size()-(MoveStart-Center).Size())/(100.*FMath::Max(RealDt,.0001f));
    // Publish the same integrated body frame to both the seat and hull.
    SetActorLocationAndRotation(P,bFlying ? FlightFrame : FRotationMatrix::MakeFromZX(Radial,Heading).ToQuat());
    if(!bFlying) Camera->SetRelativeRotation(FRotator(Pitch,0,0));
    if (bFlying)
    {
        const FVector Blocked=Delta-(P-MoveStart);
        if(!Blocked.IsNearlyZero(.05))
        {
            const FVector N=Blocked.GetSafeNormal();
            HullVelocity-=N*FMath::Max(0.,HullVelocity.Dot(N));
        }
        Ship->SetActorLocationAndRotation(P,FlightFrame);
        MouseBank=AppliedMouseBank;
        const double Gap=(P-Center).Size()-Support-RequiredHeight;
        PositionLandingGear(Gap);
        const bool Approaching=Gap<3000. && (VerticalSpeed<-.01 || (DeckStatus==EDeckStatus::Landing && VerticalSpeed<=.01));
        if(LandedOnSkids)
            SetDeckStatus(EDeckStatus::Landed);
        else if(Gap<=2.) SetDeckStatus(EDeckStatus::AlignGear);
        else SetDeckStatus(Approaching ? EDeckStatus::Landing : EDeckStatus::Flight);

    }
}
ASurveySettlement* ASurveyPawn::NearbyDesk() const
{
    if (bFlying || bRiding) return nullptr;
    const FVector P = GetActorLocation();
    for (ASurveySettlement* Site : {Exchange.Get(), Quarry.Get()})
        if (Site && FVector::DistSquared(P, Site->ServicePoint()) <= FMath::Square(220.)) return Site;
    return nullptr;
}

void ASurveyPawn::RefreshSkidContact(bool RestoreParked)
{
    FSkidContact Contact=SampleSkids(GetWorld(),ShipPosition(),Ship->GetActorQuat());
    // RestoreFix traces below the hull centre. A landed vessel may have had the
    // aft skid touching first on a gently canted approach to a level freight berth.
    if(RestoreParked && Contact.Aligned && FMath::Abs(Contact.MinGap)<=8. && Contact.MaxGap-Contact.MinGap<=8.){
        const FVector Rest=ShipPosition()-ShipPosition().GetSafeNormal()*Contact.MinGap;
        Ship->SetActorLocation(Rest);
        if(bFlying)SetActorLocation(Rest);
        Contact=SampleSkids(GetWorld(),Rest,Ship->GetActorQuat());
    }
    const bool Landed=Contact.Aligned && FMath::Abs(Contact.MinGap)<=2. && Contact.MaxGap<=8.;
    SetDeckStatus(Landed ? EDeckStatus::Landed : EDeckStatus::Flight);
    PositionLandingGear(Contact.MinGap);

}

void ASurveyPawn::SetDeckStatus(EDeckStatus Status)
{
    if(DeckStatus==Status) return;
    DeckStatus=Status;
    const TCHAR* Message=TEXT("");
    FLinearColor Ink=FColor(158,224,247);
    switch(Status)
    {
    case EDeckStatus::Offline: break;
    case EDeckStatus::AlignGear:
        Message=TEXT("ALIGN GEAR");
        Ink=FColor(255,198,99);
        break;
    case EDeckStatus::Landing:
        Message=TEXT("LANDING\nSLOW DESCENT");
        Ink=FColor(255,198,99);
        break;
    case EDeckStatus::Landed:
        Message=TEXT("LANDED\nAIM LOCKED");
        Ink=FColor(153,255,201);
        break;
    case EDeckStatus::Flight:
        Message=TEXT("FLIGHT");
        break;
    }
    LandingLabel->SetText(FText::FromString(Message));
    LandingLabel->SetColorAndOpacity(Ink);
}

void ASurveyPawn::PositionLandingGear(double Clearance)
{
    const double Stow=FMath::SmoothStep(240.,1800.,Clearance);
    if(FMath::IsNearlyEqual(GearStow,Stow,.0001)) return;
    GearStow=Stow;
    const FQuat Fold(FVector::RightVector,FMath::DegreesToRadians(63.*Stow));
    for(int I=0;I<LandingSkids.Num();++I)
    {
        const FVector Hinge(I%2==0?-540.:320.,I<2?-80.:80.,-99.);
        LandingSkids[I]->SetRelativeTransform(FTransform(Fold,Hinge-Fold.RotateVector(Hinge)+FVector(0,0,21.*Stow)));
    }
}

void ASurveyPawn::UpdateVesselMechanisms(float Dt)
{
    const FVector Eye=Ship->GetActorTransform().InverseTransformPosition(GetActorLocation());
    const bool AtDoorHeight=Eye.Z>-112. && Eye.Z<145.;
    const bool InThreshold=AtDoorHeight && FMath::Abs(Eye.X-220.)<65. && Eye.Y< -91. && Eye.Y> -257.;
    float Next=FMath::FInterpConstantTo(AccessPose,bHatchOpen?FullTravel:0.f,Dt,.65f);
    auto ArmourOffset=[](float Travel)
    {
        const double Skin=FMath::SmoothStep(0.,double(ShellTravel),double(Travel));
        return FVector(-289.*Skin,-38.*FMath::SmoothStep(0.,.26,Skin),0.);
    };
    if(!bFlying && Next<AccessPose)
    {
        if(InThreshold) Next=AccessPose;
        else if(AtDoorHeight && Next<ShellTravel)
        {
            // Both end positions bound this frame's swept armour, including reversals.
            const FVector Ahead=ArmourOffset(Next),Behind=ArmourOffset(AccessPose);
            const double PanelX=FMath::Clamp(Eye.X-Ahead.X-32.,95.,349.);
            const double PanelWidth=PanelX<210.?FMath::GetMappedRangeValueClamped(FVector2D(95,210),FVector2D(341,316),PanelX):
                FMath::GetMappedRangeValueClamped(FVector2D(210,349),FVector2D(316,220),PanelX);
            if(Eye.X>Behind.X+62. && Eye.X<Ahead.X+382. && Eye.Y< -112. && Eye.Y>Behind.Y-PanelWidth-32.)
                Next=AccessPose;
        }
    }
    if(Next!=AccessPose || Dt==0.f)
    {
        AccessPose=Next;
        HatchArmour->SetRelativeLocation(ArmourOffset(Next));
        const double Inner=FMath::Clamp(double(Next-ShellTravel),0.,1.);
        const double Open=FMath::SmoothStep(0.,.52,Inner);
        HatchDoor->SetRelativeLocation(FVector(-210.*Open,18.*FMath::SmoothStep(0.,.16,Inner)+51.*Open,0.));
        HatchDoor->SetVisibility(Open<.999,true);
        HatchDoor->SetCollisionEnabled(Open<.999 ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
        const double Extension=FMath::SmoothStep(.38,1.,Inner);
        for(int Stage=0;Stage<LadderStages.Num();++Stage)
        {
            auto* Step=LadderStages[Stage].Get();
            Step->SetVisibility(Extension>.005);
            Step->SetRelativeLocation(FVector(0,17.+Stage*21.,10.+Stage*28.)*(1.-Extension));
            Step->SetCollisionEnabled(Extension>.98 ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
        }
    }
    const float Span=FMath::FInterpConstantTo(WingDeployment,bWingsExtended?1.f:0.f,Dt,.52f);
    if(Span!=WingDeployment || Dt==0.f)
    {
        WingDeployment=Span;
        for(int I=0;I<Wings.Num();++I)
            Wings[I]->SetRelativeTransform(SurveyVessel::WingPose(I,FMath::SmoothStep(0.,1.,double(Span))));
    }
}

FVector ASurveyPawn::ShipLevelHeading() const
{
    const FVector Up=(ShipPosition()-PlanetCenterAt(ShipPosition())).GetSafeNormal();
    const FVector Nose=Ship->GetActorForwardVector();
    if(FMath::Abs(Nose.Dot(Up))>.9)
        return FVector::CrossProduct(Ship->GetActorRightVector(),Up).GetSafeNormal();
    return FVector::VectorPlaneProject(Nose,Up).GetSafeNormal();
}

void ASurveyPawn::UpdateViewMount()
{
    // The glass, instruments and seated eye all inherit a single hull transform.
    USceneComponent* Mount=bFlying ? Ship->GetRootComponent() : GetRootComponent();
    Camera->AttachToComponent(Mount,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    Camera->SetRelativeLocationAndRotation(bFlying ? SurveyVessel::SeatEye : FVector::ZeroVector,
        bFlying ? FRotator::ZeroRotator : FRotator(Pitch,0.,0.));
}

double ASurveyPawn::CoastVessel(double Dt)
{
    if(HullVelocity.IsNearlyZero() && FMath::IsNearlyZero(RollRate)) return 0.;
    const FVector Start=ShipPosition();
    const double Limit=CruiseLimitMS(GroundClearanceAt(Start)*.01);
    const FVector Delta=SurveyFlight::Thrust(HullVelocity,FVector::ZeroVector,Limit,false,false,Dt);
    FVector End=SweepRock(GetWorld(),Start,Start+Delta,true);
    const FQuat Frame=(Ship->GetActorQuat()*FQuat(FVector::ForwardVector,
        FMath::DegreesToRadians(-SurveyFlight::Roll(RollRate,0,Dt)))).GetNormalized();
    const FVector Center=PlanetCenterAt(End),Up=(End-Center).GetSafeNormal(),LocalUp=Frame.UnrotateVector(Up);
    const double Margin=950.*FMath::Abs(LocalUp.X)+292.*FMath::Abs(LocalUp.Y)
        +FMath::Max(ShipHeight*LocalUp.Z,-230.*LocalUp.Z);
    const double R=(End-Center).Size(),Ground=Center.IsZero()?WalkingFloor(GetWorld(),End,ShipHeight):R-GroundClearanceAt(End);
    End+=Up*FMath::Max(0.,Ground+Margin-R);
    const FVector Blocked=Delta-(End-Start);
    if(!Blocked.IsNearlyZero(.05))
    {
        const FVector N=Blocked.GetSafeNormal();
        HullVelocity-=N*FMath::Max(0.,HullVelocity.Dot(N));
    }
    Ship->SetActorLocationAndRotation(End,Frame);
    if((End-Center).Size()-Ground<2200.) RefreshSkidContact();
    // Read the solved displacement during the movement step, inside the same
    // reference frame used by the collision sweep.
    return FVector::Dist(Start, End) * 1.e-5;
}

void ASurveyPawn::MoveSuit(APlayerController& PC,float Dt,float Dx,float Dy)
{
    const FTransform Frame=Ship->GetActorTransform();
    const FVector Start=GetActorLocation(),Eye=Frame.InverseTransformPosition(Start);
    if(PC.WasInputKeyJustPressed(EKeys::F5)) WriteCheckpoint();
    if(PC.WasInputKeyJustPressed(EKeys::F9) && ContinueCheckpoint()) return;
    if(PC.WasInputKeyJustPressed(EKeys::F) && SurveyVessel::NearExteriorDoor(Eye)) bHatchOpen=!bHatchOpen;
    CabinYaw=FMath::UnwindDegrees(CabinYaw+Dx*.16);
    Pitch=FMath::Clamp(Pitch+Dy*.16,-85.,85.);
    const FQuat Look=Frame.GetRotation()*FRotator(Pitch,CabinYaw,0).Quaternion();
    auto Axis=[&](FKey A,FKey B){return int(PC.IsInputKeyDown(A))-int(PC.IsInputKeyDown(B));};
    const FVector Input(Axis(EKeys::W,EKeys::S),Axis(EKeys::D,EKeys::A),Axis(EKeys::SpaceBar,EKeys::LeftControl));
    const FVector Drift=Eye.SizeSquared()>=FMath::Square(1800.)?SuitDrift:FVector::ZeroVector;
    const FVector Delta=(Drift+Look.RotateVector(Input.GetClampedToMaxSize(1.))*360.)*Dt;
    FVector End=SweepRock(GetWorld(),Start,Start+Delta,false,ECC_GameTraceChannel1,Frame.GetUnitAxis(EAxis::Z));
    End=SweepRock(GetWorld(),Start,End,false,ECC_GameTraceChannel2,Frame.GetUnitAxis(EAxis::Z));
    const FVector Local=Frame.InverseTransformPosition(End);
    const double Sill=SurveyVessel::AirlockSillY;
    if(AccessPose>=FullTravel-.01f && Eye.Y<=Sill && Local.Y>Sill)
    {
        const FVector Crossing=FMath::Lerp(Eye,Local,(Sill-Eye.Y)/(Local.Y-Eye.Y));
        if(FMath::Abs(Crossing.X-220.)<36. && FMath::Abs(Crossing.Z-SurveyVessel::AisleEye.Z)<45.)
        {
            const double OldYaw=CabinYaw,OldPitch=Pitch;
            EnterCabin(FVector(Local.X,Local.Y,SurveyVessel::AisleEye.Z));
            CabinYaw=OldYaw;Pitch=OldPitch;
            return;
        }
    }
    SetActorLocationAndRotation(End,Frame.GetRotation()*FRotator(0,CabinYaw,0).Quaternion());
    Camera->SetRelativeRotation(FRotator(Pitch,0,0));
    Heading=GetActorForwardVector();
    if(SurfaceClearance()<=EyeHeight+2. && !SurveyVessel::NearExteriorDoor(Local))
    {
        bExteriorSuit=false;
        SuitDrift=FVector::ZeroVector;
        JumpSpeed=0.;
    }
}

void ASurveyPawn::EnterCabin(FVector LocalEye)
{
    bFlying=false;
    bExteriorSuit=false;
    bInCabin=true;
    VerticalSpeed=JumpSpeed=Pitch=CabinYaw=0.;
    UpdateViewMount();
    SetActorLocationAndRotation(Ship->GetActorTransform().TransformPosition(LocalEye),Ship->GetActorQuat());
    Heading=Ship->GetActorForwardVector();
}

void ASurveyPawn::TickCabin(APlayerController& PC,float Dt,float Dx)
{
    const FTransform Frame=Ship->GetActorTransform();
    FVector Eye=Frame.InverseTransformPosition(GetActorLocation());
    CabinYaw=FMath::UnwindDegrees(CabinYaw+Dx*.16);
    const FRotator Look(0,CabinYaw,0);
    auto Axis=[&PC](FKey A,FKey B){return int(PC.IsInputKeyDown(A))-int(PC.IsInputKeyDown(B));};
    const FVector Input(Axis(EKeys::W,EKeys::S),Axis(EKeys::D,EKeys::A),0.);
    Eye+=Look.RotateVector(Input.GetClampedToMaxSize(1.))*220.*Dt;
    // Walkable deck inset by the pilot's shoulder radius, ending behind the seat back.
    Eye.X=FMath::Clamp(Eye.X,130.,460.);
    const double AisleHalfWidth=Eye.X<332.?70.:86.;
    const bool AtPortal=FMath::Abs(Eye.X-220.)<36.;
    const bool CanExit=AccessPose>=FullTravel-.01f;
    const double Limit=AtPortal ? (CanExit ? 155. : 96.) : AisleHalfWidth;
    Eye.Y=FMath::Clamp(Eye.Y,-Limit,AisleHalfWidth);
    Eye.Z=SurveyVessel::AisleEye.Z;
    SetActorLocationAndRotation(Frame.TransformPosition(Eye),Frame.GetRotation()*Look.Quaternion());
    Heading=GetActorForwardVector();
    Camera->SetRelativeRotation(FRotator(Pitch,0,0));
    if(AtPortal && CanExit && Eye.Y<(IsShipLanded()?-104.:SurveyVessel::AirlockSillY))
    {
        bInCabin=false;
        bExteriorSuit=!IsShipLanded();
        JumpSpeed=0.;
        return;
    }
    if(!PC.WasInputKeyJustPressed(EKeys::F)) return;
    if(Eye.X>=410. && FMath::Abs(Eye.Y)<54.)
    {
        bFlying=true; bInCabin=false; Heading=ShipLevelHeading(); Pitch=0.;
        SetActorLocationAndRotation(Frame.GetLocation(),Frame.GetRotation());
        UpdateViewMount();
    }
    else if(FMath::Abs(Eye.X-220.)<75. && Eye.Y< -50.)
    {
        bHatchOpen=!bHatchOpen;
    }
    else Report(TEXT("Approach pilot seat or side hatch"));
}

bool ASurveyPawn::UseSurveyDesk()
{
    const auto* Desk = NearbyDesk();
    if (!Desk || !Quarry) return false;
    if (Desk->IsQuarry())
        return MarkPosition(TEXT("Core 04 / columnar basalt"), Desk->ServicePoint(), TEXT("Quarry core record"));
    return MarkPosition(TEXT("Quarry 04 / sample counter"), Quarry->ServicePoint(), TEXT("Exchange dispatch"));
}

void ASurveyPawn::TickRover(APlayerController& PC, float Dt)
{
    if (!IsValid(Rover))
    {
        bDrivingRover = false;
        UpdateViewMount();
        return;
    }
    if (Dt > 0.f && PC.WasInputKeyJustPressed(EKeys::F))
    {
        const bool bMoving = FMath::Abs(Rover->SpeedCmPerSecond()) > 35.;
        FVector Exit;
        if (Rover->FindExit(*this, RoverExitSide, Exit))
        {
            bDrivingRover = false;
            Heading = FVector::VectorPlaneProject(Rover->GetActorForwardVector(), Exit.GetSafeNormal()).GetSafeNormal();
            Pitch = JumpSpeed = VerticalSpeed = 0.;
            SetActorLocationAndRotation(Exit, FRotationMatrix::MakeFromZX(Exit.GetSafeNormal(), Heading).ToQuat());
            UpdateViewMount();
            return;
        }
        Report(bMoving ? TEXT("Stop the TR-06 before leaving the seat") : TEXT("TR-06 exits are obstructed"));
    }
    auto Axis = [&PC](FKey Positive, FKey Negative)
    {
        return int(PC.IsInputKeyDown(Positive)) - int(PC.IsInputKeyDown(Negative));
    };
    if (Dt > 0.f)
        Rover->Drive(Axis(EKeys::W, EKeys::S), Axis(EKeys::D, EKeys::A), PC.IsInputKeyDown(EKeys::SpaceBar), Dt, *this);
    float Dx, Dy;
    PC.GetInputMouseDelta(Dx, Dy);
    RoverYaw = FMath::Clamp(RoverYaw + Dx * .16, -115., 115.);
    RoverPitch = FMath::Clamp(RoverPitch + Dy * .16, -65., 65.);
    SetActorLocationAndRotation(Rover->DriverEye(), Rover->GetActorQuat());
    Camera->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator(RoverPitch, RoverYaw, 0.));
    if (!PC.IsInputKeyDown(EKeys::V)) return;

    const FVector Aim = GetActorLocation();
    const FVector Desired = Rover->GetActorTransform().TransformPosition(FVector(-610., 0., 330.));
    FCollisionQueryParams Params(SCENE_QUERY_STAT(TR06Camera), false, this);
    Params.AddIgnoredActor(Rover);
    FVector View = Desired;
    for (const auto Channel : {ECC_GameTraceChannel1, ECC_GameTraceChannel2})
    {
        FHitResult Hit;
        if (GetWorld()->SweepSingleByChannel(Hit, Aim, View, FQuat::Identity,
                Channel, FCollisionShape::MakeSphere(15.f), Params))
            View = Hit.Location;
    }
    if (FVector::DistSquared(View, Aim) < FMath::Square(60.)) return;
    Camera->SetWorldLocationAndRotation(View,
        FRotationMatrix::MakeFromXZ(Aim - View, Rover->GetActorUpVector()).ToQuat());
}

FString ASurveyPawn::TransitHint() const
{
    if (!bFlying && !bInCabin && !bExteriorSuit && !bRiding && TravelTarget == INDEX_NONE && IsValid(Rover))
    {
        const FVector Eye = GetActorLocation();
        if (Rover->CanBoard(Eye, *this)) return TEXT("TR-06  |  F  Board");
        const double Distance = FVector::Dist(Eye, Rover->GetActorLocation()) * .01;
        if (Distance < 25.) return FString::Printf(TEXT("TR-06  |  %.0f m  |  Board from either side"), Distance);
    }
    if(!Port || bFlying || bExteriorSuit) return {};
    if(bRiding) return Port->CityBound()?TEXT("MERIDIAN EXPRESS  >  Civic Commons"):TEXT("MERIDIAN EXPRESS  >  Spaceport");
    const FVector P=GetActorLocation();
    if(TravelTarget!=INDEX_NONE){
        const FString Board=Port->MetroBoard(TravelTarget,true);
        return Board.IsEmpty()?TEXT("Lift to ")+Port->Stops()[TravelTarget].Label:Board;
    }
    if(Freight){
        const int Site=Freight->TerminalAt(P);
        if(Site!=INDEX_NONE)return Freight->Sites()[Site].Code + TEXT("   |   F  ") +
            (Freight->Sites()[Site].Hub()?TEXT("Regional dispatch"):TEXT("Assay and return manifest"));
    }
    const int Interior=Port->NearbyInteriorStop(P);
    if(Interior!=INDEX_NONE && Port->Stops()[Interior].Network.ToString().StartsWith(TEXT("Metro")))
        return Port->MetroBoard(Interior);
    if(Interior!=INDEX_NONE)return FString::Printf(TEXT("%s   |   F  Destinations"),*Port->Stops()[Interior].Label);
    if (const auto* Desk = NearbyDesk())
    {
        const auto Exterior = ExteriorSample(P);
        const double Inside = Desk->LockerPressure();
        return FString::Printf(TEXT("%s   |   G  %s   |   Locker %.1f kPa   Outside %.1f   Delta %+.1f kPa"),
            Desk->IsQuarry() ? TEXT("F  Log basalt core") : TEXT("F  Chart quarry route"),
            Desk->IsVenting() ? TEXT("Pressurize") : TEXT("Vent"),
            Inside*.001, Exterior.PressurePa*.001, SurveyAtmosphere::PressureDifferencePa(Inside, Exterior)*.001);
    }
    const int Stop=Port->NearbyStation(P);
    if(Stop!=INDEX_NONE)
    {
        if(Port->IsMoving()) return TEXT("MERIDIAN EXPRESS  |  Train in service");
        return Stop==int(Port->CityBound()) ? TEXT("MERIDIAN EXPRESS  |  T to board") : TEXT("MERIDIAN EXPRESS  |  T to call train");
    }
    if (Exchange && FVector::DistSquared(P, Exchange->ServicePoint()) < FMath::Square(8500.))
        return FString::Printf(TEXT("Geological exchange  |  %.0f m to survey desk"),
            FVector::Dist(P, Exchange->ServicePoint()) * .01);
    if (Quarry && FVector::DistSquared(P, Quarry->ServicePoint()) < FMath::Square(8500.))
        return FString::Printf(TEXT("Quarry 04  |  %.0f m to sample counter"),
            FVector::Dist(P, Quarry->ServicePoint()) * .01);
    double Metres=0.;
    const int Closest=Port->ClosestTerminal(P,Metres);
    if(Closest!=INDEX_NONE){
        if(Metres<24. && Port->Stops()[Closest].Network.ToString().StartsWith(TEXT("Metro")))
            return FString::Printf(TEXT("Boarding line  %.0f m   |   %s"),Metres,*Port->MetroBoard(Closest));
        const FVector D=Port->StopEye(Closest)-P;
        const double Turn=FMath::RadiansToDegrees(FMath::Atan2(D.Dot(GetActorRightVector()),D.Dot(GetActorForwardVector())));
        return FString::Printf(TEXT("%s   |   %.0f m   |   %s %.0f deg"),*Port->Stops()[Closest].Label,Metres,
            Turn<0?TEXT("Left"):TEXT("Right"),FMath::Abs(Turn));
    }
    const double Distance=FVector::Dist(P,Port->StationExit(false))/100.;
    if(Distance<120.) return FString::Printf(TEXT("City express platform  |  %.0f m east of apron entrance ahead"),Distance);
    return {};
}
void ASurveyHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* Pilot = Cast<ASurveyPawn>(GetOwningPawn());
    if (!Pilot) return;
    if(!Canvas || Pilot->NavigationPanel.IsValid()) return;
    if (Pilot->IsDrivingRover() && IsValid(Pilot->Rover))
    {
        DrawRect(FLinearColor(.015, .03, .05, .83), 20, 18, 535, 65);
        DrawText(FString::Printf(TEXT("TR-06   %3.0f km/h"), FMath::Abs(Pilot->Rover->SpeedCmPerSecond()) * .036),
            FLinearColor(.38, .91, .97), 32, 25);
        DrawText(TEXT("W/S  drive   A/D  steer   SPACE  brake   V  view   F  exit"), FLinearColor::White, 32, 51);
        if (Pilot->NoticeUntil > GetWorld()->GetTimeSeconds())
            DrawText(Pilot->Notice, FLinearColor::White, 28, Canvas->ClipY - 76);
        return;
    }
    const FString Objective = Pilot->Contracts().Objective();
    if (!Objective.IsEmpty())
        DrawText(Objective, FLinearColor(.98, .68, .37), 28, Canvas->ClipY - (Pilot->IsFlying() ? 44.f : 133.f));
    if(Pilot->IsFlying())
    {
        DrawCockpit(*Pilot);
        const FVector P=Pilot->GetActorLocation();
        if(GetOwningPlayerController()->IsInputKeyDown(EKeys::V) &&
            Pilot->ExteriorSample(P).PressurePa>0.) DrawAtmosphereInstruments(*Pilot);
        return;
    }
    DrawAtmosphereInstruments(*Pilot);
    const float W=Canvas->ClipX,H=Canvas->ClipY;
    const FLinearColor White(.93,.96,1.), Cyan(.38,.91,.97), Shade(.015,.03,.05,.83);
    const FVector P=Pilot->GetActorLocation(), Up=(P-Pilot->PlanetCenterAt(P)).GetSafeNormal();
    FVector Target=Pilot->TargetPosition();
    bool OnDock=false;
    if(!Pilot->InCabin() && IsValid(Pilot->OrbitalStation) &&
        (Pilot->Destination==ASurveyPawn::StationBeacon || Pilot->Destination==ASurveyOrbitalStation::StationDestination ||
            Pilot->Destination==ASurveyOrbitalStation::DatumDestination)) {
        const FTransform& Frame=Pilot->OrbitalStation->GetActorTransform();
        const FVector Local=Frame.InverseTransformPosition(P)*.01;
        using namespace MeridianStation;
        OnDock=FMath::Abs(Local.X-PadCenterX)<DeckHalfWidth && Local.Y>150. && Local.Y<411. && FMath::Abs(Local.Z-DeckZ-EyeHeight*.01)<2.;
        if(OnDock) Target=Frame.TransformPosition(FVector(PadCenterX,GalleryEntryY,DeckZ+EyeHeight*.01)*100.);
    }
    const FVector TargetUp=Target.GetSafeNormal();
    const double Angle=FMath::Atan2(FVector::CrossProduct(Up,TargetUp).Size(),FVector::DotProduct(Up,TargetUp));
    FVector Course=FVector::VectorPlaneProject(TargetUp,Up).GetSafeNormal();
    FVector East=FVector::CrossProduct(FVector::ZAxisVector,Up).GetSafeNormal();
    if(East.IsNearlyZero()) East=FVector::YAxisVector;
    const FVector North=FVector::CrossProduct(Up,East);
    if(Course.IsNearlyZero()) Course=North;
    const double Bearing=FMath::Fmod(360.+FMath::RadiansToDegrees(FMath::Atan2(Course.Dot(East),Course.Dot(North))),360.);
    const double Relative=FMath::RadiansToDegrees(FMath::Atan2(Course.Dot(Pilot->GetActorRightVector()),Course.Dot(Pilot->GetActorForwardVector())));
    const double Distance=FVector::Dist(P,Target)*.01;
    DrawRect(Shade,20,18,480,100);
    DrawText(OnDock?TEXT("Dock 01 / Transfer gallery"):Pilot->TargetLabel(Pilot->VisibleDestination()),Cyan,32,26);
    DrawText(FString::Printf(TEXT("%s   |   %03.0f deg   |   %s %.0f deg"),
        *(Distance>1000.?FString::Printf(TEXT("%.2f km"),Distance/1000.):FString::Printf(TEXT("%.0f m"),Distance)),
        Bearing,Relative<0?TEXT("Left"):TEXT("Right"),FMath::Abs(Relative)),White,32,55);
    if(OnDock) DrawText(Distance<2.?TEXT("Gallery entrance"):TEXT("Follow the blue deck line"),White,32,83);
    else DrawText(FString::Printf(TEXT("%s   |   AGL %.1f m   |   Vertical %+.1f m/s"),Pilot->bInCabin?TEXT("CABIN"):Pilot->bExteriorSuit?TEXT("EVA"):TEXT("SURFACE"),
        Pilot->SurfaceClearance()/100.,Pilot->VerticalSpeed),White,32,83);
    if(Angle<.1 && Distance>4. && (Target-P).Dot(Pilot->Camera->GetForwardVector())>0.){
        const FVector Screen=Project(Target+TargetUp*100.);
        if(Screen.X>16 && Screen.X<W-16 && Screen.Y>16 && Screen.Y<H-16){
            const float X=Screen.X,Y=Screen.Y;
            DrawLine(X-8,Y,X,Y-8,Cyan,2);DrawLine(X,Y-8,X+8,Y,Cyan,2);
            DrawLine(X+8,Y,X,Y+8,Cyan,2);DrawLine(X,Y+8,X-8,Y,Cyan,2);
        }
    }
    const FString Hint=Pilot->TransitHint();
    if(!Hint.IsEmpty())DrawText(Hint,Cyan,28,H-105);
    if(Pilot->NoticeUntil>GetWorld()->GetTimeSeconds()) DrawText(Pilot->Notice,White,28,H-76);
    const FVector Local=Pilot->Ship->GetActorTransform().InverseTransformPosition(Pilot->GetActorLocation());
    FString Action;
    if(Pilot->bInCabin && Local.X>=410. && FMath::Abs(Local.Y)<54.) Action=TEXT("F  Take pilot seat");
    else if((Pilot->bInCabin && FMath::Abs(Local.X-220.)<75. && Local.Y< -50.) ||
        (!Pilot->bInCabin && SurveyVessel::NearExteriorDoor(Local)))
    {
        if(!Pilot->bHatchOpen) Action=TEXT("F  Open port hatch");
        else if(Pilot->AccessPose<Pilot->ShellTravel) Action=TEXT("Outer armour sliding aft");
        else if(Pilot->AccessPose<Pilot->FullTravel-.01f) Action=TEXT("Hatch and stair deploying");
        else Action=TEXT("Walk through port hatch  /  F close");
    }
    else if(Pilot->DeliveryTerminalAtPilot()!=INDEX_NONE) Action=TEXT("F  Freight terminal   |   F5 Save   F9 Continue");
    else if(Pilot->bExteriorSuit) Action=TEXT("WASD  Move   SPACE / CTRL  Rise / descend   F5 Save   F9 Continue");
    else Action=Pilot->bInCabin?TEXT("WASD  Walk to pilot seat or side hatch"):TEXT("N Navigation   R Scan   M Mark   F5 Save   F9 Continue   V Atmosphere   F10 Developer");
    DrawText(Action,White,28,H-42);
}

void ASurveyHUD::DrawCockpit(const ASurveyPawn& Pilot)
{
    const float W=Canvas->ClipX,H=Canvas->ClipY,X=W*.5f,Y=H*.5f;
    if(Pilot.DrivePhase!=EQuantumPhase::Travelling) return;
    // Speed-dependent streaks sweep out from the flight direction on the windscreen.
    const float Strength=FMath::Clamp(Pilot.FlightSpeedMS/30000.,0.,1.);
    for(int I=0;I<32;++I)
    {
        const double AngleRad=I*2.399963;
        const float Phase=FMath::Frac(I*.618034+Pilot.DriveTime*.65);
        const float Radius=.12f+.87f*Phase;
        const FVector2D Axis(FMath::Cos(AngleRad)*W*.50,FMath::Sin(AngleRad)*H*.28);
        const FVector2D End=FVector2D(X,Y)+Axis*Radius;
        const FVector2D Start=End-Axis*(.045f*Strength*Radius);
        DrawLine(Start.X,Start.Y,End.X,End.Y,FLinearColor(.48f,.78f,1.f,Strength*FMath::Sin(PI*Phase)*.7f),1.f);
    }
}
