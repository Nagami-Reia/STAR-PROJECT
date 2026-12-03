#include "PortFlightOperations.h"
#include "PortCraftPerformance.h"
#include "PortRadio.h"
#include "Camera/PlayerCameraManager.h"
#include "TimerManager.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "SurveyMode.h"
#include "SurveyTerrain.h"
#include "SurveyShip.h"
#include "SurveyPort.h"
#include "SurveyFieldDistrict.h"
#include "SurveyScene.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
template<class C>
C* Part(AActor& Owner,USceneComponent& Parent,FName Name)
{
    C* New=NewObject<C>(&Owner,MakeUniqueObjectName(&Owner,C::StaticClass(),Name));
    New->SetupAttachment(&Parent);
    New->SetMobility(EComponentMobility::Movable);
    Owner.AddInstanceComponent(New);
    New->RegisterComponent();
    return New;
}
const FName HullParts[]={TEXT("Hull"),TEXT("Cockpit"),TEXT("Canopy"),TEXT("GearNose"),TEXT("GearPort"),
    TEXT("GearStarboard"),TEXT("BayPort"),TEXT("BayStarboard"),TEXT("ElevonPort"),TEXT("ElevonStarboard")};
// Exported local origins. The FBX conversion reverses the Blender Y axis.
const FVector Origins[]={{0,0,0},{0,0,0},{25,0,70},{486,0,-20},{-201,-197.3295,-24},{-201,197.3295,-24},
    {-21,-77,-39},{-21,77,-39},{-238,-315,14},{-238,315,14}};
}

UMaterialInterface* APortFlightOperations::SignalFinish(const TCHAR* Name)
{
    return LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/Survey/Fleet/Finishes/M_%s.M_%s"),Name,Name));
}

APortFlightOperations::APortFlightOperations()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("OperationsApron")));
    RootComponent->SetMobility(EComponentMobility::Movable);
    PlayerRig=CreateDefaultSubobject<USceneComponent>(TEXT("DutyShip"));
    PlayerRig->SetupAttachment(RootComponent);
    FlightCamera=CreateDefaultSubobject<UCameraComponent>(TEXT("PilotView"));
    FlightCamera->SetupAttachment(RootComponent);
    FlightCamera->FieldOfView=78.f;
    Radio=CreateDefaultSubobject<UAudioComponent>(TEXT("DispatchReceiver"));
    Radio->SetupAttachment(RootComponent);Radio->bAutoActivate=false;Radio->bAllowSpatialization=false;
    SetActorEnableCollision(false);
}

void APortFlightOperations::Fit(USceneComponent& Parent,int32 Index,bool Articulated)
{
    const FString Rig=PortFlight::RigName(Index);
    const int Count=Index==0?UE_ARRAY_COUNT(HullParts):1;
    for(int I=0;I<Count;++I)
    {
        if(!Articulated && Index==0 && I>=3 && I<=7) continue;
        const FString Name=Rig+TEXT("_")+HullParts[I].ToString();
        const FString Path=FString::Printf(TEXT("/Game/Survey/Fleet/%s/%s.%s"),*Rig,*Name,*Name);
        auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
        if(!Mesh) continue;
        auto* Surface=Part<UStaticMeshComponent>(*this,Parent,*Name);
        Surface->SetStaticMesh(Mesh);Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Surface->SetCanEverAffectNavigation(false);Surface->SetRelativeLocation(Origins[I]);
        if(Articulated) MovingParts.Add(HullParts[I],{Surface,Origins[I]});
        if(Articulated && HullParts[I]==TEXT("Cockpit")) FitFlightPanel(*Surface);
    }
}

void APortFlightOperations::InstallRig(int32 Index)
{
    if(CurrentRig==Index) return;
    FlightPanel=nullptr;
    NextPanelPaint=0.;
    bPanelInView=false;
    WingStores.Reset();GunCowl=nullptr;
    TArray<USceneComponent*> Old;PlayerRig->GetChildrenComponents(false,Old);
    for(auto* C:Old) C->DestroyComponent();
    MovingParts.Reset();CurrentRig=Index;Fit(*PlayerRig,Index,true);
}

UProceduralMeshComponent* APortFlightOperations::MakeRing(FName Name,const TCHAR* Paint,double Radius,double Width)
{
    auto* Mesh=Part<UProceduralMeshComponent>(*this,*RootComponent,Name);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCanEverAffectNavigation(false);Mesh->SetCastShadow(false);
    TArray<FVector> V,N;TArray<int32> Faces;TArray<FVector2D> UV;
    constexpr int Sides=72;
    for(int I=0;I<Sides;++I)
    {
        const double Angle=I*2.*UE_PI/Sides;
        const FVector R(0.,FMath::Cos(Angle),FMath::Sin(Angle));
        for(double D:{Radius-Width,Radius+Width}) { V.Add(R*D*100.);N.Add(FVector::ForwardVector);UV.Add(FVector2D(double(I)/Sides,D>Radius?1.:0.)); }
        const int A=I*2,B=(I+1)%Sides*2;
        Faces.Append({A,B,B+1,A,B+1,A+1});
    }
    Mesh->CreateMeshSection(0,V,Faces,N,UV,{}, {},false);Mesh->SetMaterial(0,SignalFinish(Paint));
    return Mesh;
}

double APortFlightOperations::GroundZ(double X,double Y) const
{
    const FTransform Frame=GetActorTransform();
    const FVector P=Frame.TransformPosition(FVector(X,Y,0.)*100.);
    const FVector Up=SurveySystem::LocalCm(SurfaceBody,P,GetWorld()).GetSafeNormal();
    const FVector Ground=SurveySystem::WorldCm(SurfaceBody,Up*SurveyTerrain::GroundRadius(Up,SurfaceBody),GetWorld());
    return Frame.InverseTransformPosition(Ground).Z*.01;
}

void APortFlightOperations::SetApron(const FTransform& Surface,ESurveyBody Body,int32 Completed,const FFieldDispatch* LastSample)
{
    const bool WorldChanged=SurfaceBody!=Body;
    SurfaceBody=Body;
    SetActorTransform(Surface);
    SetActorEnableCollision(Body==ESurveyBody::Rime || Body==ESurveyBody::Cinder);
    if(WorldChanged)FitFieldEquipment();
    PlaceFieldCargo(nullptr,Completed);
    if(Body==ESurveyBody::Rime)
        SetWindowDeposit(LastSample?LastSample->Window.Fraction():(Completed&8?1.:0.),
            LastSample?LastSample->Window.LiquidKg/FCoreInspectionPort::WaterKg:0.);
    InstallRig(0);
    PlayerRig->SetRelativeLocationAndRotation(FVector(0.,0.,(GroundZ(0.,0.)+1.80)*100.),FRotator::ZeroRotator);
    if(!ServiceLight) ServiceLight=MakeRing(TEXT("ServiceLamp"),TEXT("LinkGreen"),.27,.07);
    ServiceLight->SetRelativeLocation(FVector(-470.,260.,210.));
    const EPortContract Local=PortFlight::LocalContract(Body);
    ServiceLight->SetVisibility((Completed&(1<<uint8(EPortContract::GlassTide)))!=0 ||
        (Local!=EPortContract::Circuit && (Completed&(1<<uint8(Local)))!=0));
    for(const auto& Gate:Gates) Gate->SetVisibility(false);
    if(Wave) Wave->SetVisibility(false);
    HideAirArt();
    for(const auto& Unit:Traffic) Unit->SetVisibility(false,true);
    Gear=Canopy=1.;Animate(1.,nullptr);
}

bool APortFlightOperations::AtTern(FVector Observer) const
{
    return !IsHidden() && FVector::DistSquared(Observer,PlayerRig->GetComponentLocation())<FMath::Square(850.);
}
double APortFlightOperations::ApronCameraClearance(FVector Shoulder,FVector Eye) const
{
    const FPart* Hull=MovingParts.Find(TEXT("Hull"));
    if(IsHidden() || !Hull || !Hull->Mesh->GetStaticMesh())return 1.;
    // The displayed craft has no world collision. Ease the shoulder camera in as it
    // approaches the wing envelope, including when orbiting a stationary pedestrian.
    const FTransform Frame=Hull->Mesh->GetComponentTransform();
    const FVector Start=Frame.InverseTransformPosition(Shoulder);
    const FVector End=Frame.InverseTransformPosition(Eye);
    const FBox Bounds=Hull->Mesh->GetStaticMesh()->GetBoundingBox().ExpandBy(24.);
    const FVector Closest=Bounds.GetClosestPointTo(Start);
    const double Gap=FVector::Distance(Start,Closest);
    const double Length=FVector::Distance(Start,End);
    if(Gap>=Length || Length<1.) return 1.;
    if(Gap<UE_SMALL_NUMBER)
    {
        // Allow a pedestrian beneath the outer wing to look out towards the open apron.
        return Bounds.ComputeSquaredDistanceToPoint(End)>0. ? 1. : 0.;
    }
    const double Inward=(Closest-Start).Dot(End-Start)/(Gap*Length);
    return Inward>0. ? FMath::Min(1.,Gap/(Length*Inward)) : 1.;
}

FVector APortFlightOperations::CrewShipPosition() const { return PlayerRig->GetComponentLocation(); }
FQuat APortFlightOperations::CrewShipAttitude() const { return PlayerRig->GetComponentQuat(); }
FVector APortFlightOperations::LocalM(USceneComponent* P) const { return P->GetRelativeLocation()*.01; }

void APortFlightOperations::Speak(FName Key)
{
    if(Key.IsNone()) return;
    const double Duration=PlayPortRadio(*Radio,Key,Speaker,Speech);
    if(Duration>0.) RadioUntil=GetWorld()->GetTimeSeconds()+Duration;
}

void APortFlightOperations::Open(ASurveyPawn& Pilot)
{
    auto& F=Pilot.PortDuty;
    if(F.Phase==EPortFlightPhase::Off)
    {
        F.Body=SurfaceBody;F.Phase=EPortFlightPhase::Dispatch;
        F.Contract=PortFlight::LocalContract(SurfaceBody);
    }
    FirstCamera=true;
    if(auto* PC=Cast<APlayerController>(Pilot.GetController()))
    {
        if(F.InFlight()) Launch(Pilot,*PC,false);
        else
        {
            const FVector Centre=PlayerRig->GetRelativeLocation();
            const FVector Eye=FindChaseEye(Centre+FVector::UpVector*84.,Centre+FVector(1040.,-1040.,540.));
            FlightCamera->SetRelativeLocationAndRotation(Eye,(Centre-Eye).Rotation());
            if(PC->PlayerCameraManager && FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(),
                FlightCamera->GetComponentLocation())>FMath::Square(1600.))
            {
                PC->SetViewTarget(this);
                PC->PlayerCameraManager->StartCameraFade(1.f,0.f,.25f,FLinearColor::Black,false,false);
            }
            else PC->SetViewTargetWithBlend(this,.25f,VTBlend_EaseInOut,2.f,true);
        }
    }
}

void APortFlightOperations::Close(ASurveyPawn& Pilot)
{
    if(GetWorldTimerManager().IsTimerActive(ReturnTimer))return;
    if(Radio)Radio->Stop();
    auto* PC=Cast<APlayerController>(Pilot.GetController());
    if(PC && PC->PlayerCameraManager && Pilot.Camera &&
        FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(),Pilot.Camera->GetComponentLocation())>FMath::Square(1600.))
    {
        // A remote crew handover changes location. Flying the lens between these sites crosses solid terrain.
        PC->PlayerCameraManager->StartCameraFade(0.f,1.f,.18f,FLinearColor::Black,false,true);
        const TWeakObjectPtr<ASurveyPawn> Passenger(&Pilot);
        GetWorldTimerManager().SetTimer(ReturnTimer,FTimerDelegate::CreateWeakLambda(this,[this,Passenger]()
        {
            if(Passenger.IsValid())FinishReturn(*Passenger.Get(),true);
        }),.21f,false);
        return;
    }
    FinishReturn(Pilot,false);
}

void APortFlightOperations::FinishReturn(ASurveyPawn& Pilot,bool bDarkCut)
{
    if(auto* PC=Cast<APlayerController>(Pilot.GetController()))
    {
        if(bDarkCut)
        {
            PC->SetViewTarget(&Pilot);
            if(PC->PlayerCameraManager)PC->PlayerCameraManager->StartCameraFade(1.f,0.f,.24f,FLinearColor::Black,false,false);
        }
        else PC->SetViewTargetWithBlend(&Pilot,.25f,VTBlend_EaseInOut,2.f,true);
    }
    Pilot.PortDuty.Phase=EPortFlightPhase::Off;
    SetApron(GetActorTransform(),Pilot.BodyFrame,Pilot.PortDuty.Completed,
        Pilot.PortDuty.Contract==EPortContract::ColdChain?&Pilot.PortDuty.Samples:nullptr);
    Pilot.WriteCheckpoint();
}

void APortFlightOperations::BeginLeg(FPortFlightLog& F,bool MakeCall)
{
    if(F.IsAirCover())
    {
        PrepareAirArt();
        for(int32 I=0;I<Opponents.Num();++I)
        {
            const bool Leaving=Departures.ContainsByPredicate([I](const FDepartingCraft& Ship){return Ship.Index==I;});
            Opponents[I]->SetVisibility(I==F.Leg || Leaving,true);
        }
    }
    else HideAirArt();
    if(Gates.IsEmpty()) for(int I=0;I<3;++I)
        Gates.Add(MakeRing(*FString::Printf(TEXT("Relay%d"),I),TEXT("LinkGreen"),11.,.17));
    if(!Wave) Wave=MakeRing(TEXT("RelayWave"),TEXT("LampIce"),1.,.019);
    Wave->SetVisibility(false);
    for(int I=0;I<3;++I)
    {
        Destinations[I]=PortFlight::GateM(F.Contract,I,F.RouteEdition);
        Destinations[I].Z+=GroundZ(Destinations[I].X,Destinations[I].Y);
        Gates[I]->SetRelativeLocation(Destinations[I]*100.);
        Gates[I]->SetRelativeScale3D(FVector::OneVector);Gates[I]->SetRelativeRotation(FRotator::ZeroRotator);
        Gates[I]->SetVisibility(!F.IsFieldWork() && !F.IsAirCover() && I==F.Leg);
        Gates[I]->SetMaterial(0,SignalFinish((F.Contract==EPortContract::Express && I>0 && !F.bReleasedClaim)?TEXT("ClaimAmber"):TEXT("LinkGreen")));
    }
    if(F.IsAirCover())
    {
        ContactM=AirContact(F,F.LegSeconds);
        Opponents[F.Leg]->SetRelativeLocation(ContactM*100.);
    }
    if(F.IsFieldWork())PlaceFieldCargo(&F,F.Completed);
    if(MakeCall) Speak(PortFlight::RadioKey(F.Contract,F.Leg));
    ChallengeAfter=MakeCall && F.Contract==EPortContract::Express && F.Leg==1?GetWorld()->GetTimeSeconds()+8.:-1.;
}

void APortFlightOperations::Populate(int Count)
{
    while(Traffic.Num()<Count)
    {
        const int I=Traffic.Num();
        auto* Unit=Part<USceneComponent>(*this,*RootComponent,*FString::Printf(TEXT("Flight%d"),I));
        Fit(*Unit,PortFlight::TrafficRig(I));
        Traffic.Add(Unit);
    }
    for(int I=0;I<Traffic.Num();++I) Traffic[I]->SetVisibility(I<Count,true);
    Populated=Count;
}

void APortFlightOperations::Launch(ASurveyPawn& P,APlayerController& PC,bool Retry)
{
    auto& F=P.PortDuty;
    const bool Restore=F.InFlight() && !Retry;
    if(!Restore) F.Start(F.Contract,SurfaceBody,Retry);
    if(F.Contract==EPortContract::ColdChain) SetWindowDeposit(F.Samples.Window.Fraction(),
        F.Samples.Window.LiquidKg/FCoreInspectionPort::WaterKg);
    InstallRig(F.Rig);Populate(F.Contract==EPortContract::Circuit?F.Traffic:F.Contract==EPortContract::Express?6:3);
    Departures.Reset();
    BeginLeg(F,!Restore);
    if(!Restore) F.PositionM.Z+=GroundZ(F.PositionM.X,F.PositionM.Y);
    const bool RestoreTraffic=Restore && F.NearbyTraffic.Num()==Populated;
    F.NearbyTraffic.SetNum(Populated);
    Gear=F.bGearDown?1.:(!Retry && !Restore?.95:0.);Canopy=Restore?0.:.42;
    FirstCamera=Restore || Retry;
    if(!FirstCamera) { PreviousCamera=FlightCamera->GetRelativeLocation();PreviousLook=FlightCamera->GetRelativeRotation().Quaternion(); }
    WaveAge=10.;bHolding=false;
    AirParticles.Reset();bWingView=false;HitFlash=0.;SmokeClock=0.;ThreatStartM=ContactM;
    PlayerRig->SetRelativeLocationAndRotation(F.PositionM*100.,FRotator(F.Pitch,F.Yaw,F.Bank));
    for(int I=0;I<Populated;++I)
    {
        auto& Unit=F.NearbyTraffic[I];
        if(!RestoreTraffic)
        {
            Unit=FPortTrafficState{};
            Unit.FuelKg=FPortCraftPerformance::Get(PortFlight::TrafficRig(I)).TankKg;
            const FVector Base=(F.RouteEdition && F.Contract==EPortContract::Redbank && I==0)?Destinations[2]:Destinations[F.Leg];
            Unit.PositionM=I==1?F.PositionM+FVector(-14.,-22.,13.):Base+FVector(28.*I,(I%2?1.:-1.)*(20.+5.*I),4.+I);
        }
        Traffic[I]->SetRelativeLocationAndRotation(Unit.PositionM*100.,FRotator(Unit.AnglesDeg.X,Unit.AnglesDeg.Y,Unit.AnglesDeg.Z));
    }
#if !UE_BUILD_SHIPPING
    if(RestoreTraffic && FParse::Param(FCommandLine::Get(),TEXT("SurveyFrameTrace")))
    {
        const FString Folder=FPaths::ProjectSavedDir()/TEXT("Inspection");
        IFileManager::Get().MakeDirectory(*Folder,true);
        FString Rows=TEXT("craft,seconds,px,py,pz,vx,vy,vz\n");
        for(int I=0;I<Populated;++I)
        {
            const FVector Position=Traffic[I]->GetRelativeLocation()*.01,V=F.NearbyTraffic[I].VelocityMS;
            Rows+=FString::Printf(TEXT("%d,%.9f,%.9f,%.9f,%.9f,%.9f,%.9f,%.9f\n"),I,F.Seconds,Position.X,Position.Y,Position.Z,V.X,V.Y,V.Z);
        }
        FFileHelper::SaveStringToFile(Rows,*(Folder/TEXT("traffic-restore.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }
#endif
    PC.SetViewTarget(this);
    NextPanelPaint=0.;
    Animate(.03,&F);SetView(F,.03);
    if(F.Body==ESurveyBody::Ferrum)P.UpdateDustView();
    P.WriteCheckpoint();
}

void APortFlightOperations::Animate(double Dt,const FPortFlightLog* F)
{
    const double WantGear=F?(F->bGearDown?1.:0.):1.;
    Gear=FMath::FInterpConstantTo(Gear,WantGear,Dt,.67);
    Canopy=FMath::FInterpConstantTo(Canopy,F?0.:1.,Dt,.60);
    if(FlightPanel)
    {
        if(F) ReadFlightPanel(*F,Dt);
        else
        {
            Reading={};
            FlightPanel->FastUpdateResource();
        }
    }
    for(auto& Entry:MovingParts)
    {
        const auto& Id=Entry.Key;auto* Mesh=Entry.Value.Mesh;
        const FVector Pivot=Entry.Value.Pivot;
        if(Id==TEXT("Canopy")) Mesh->SetRelativeRotation(FRotator(29.*Canopy,0,0));
        else if(Id==TEXT("GearNose") || Id==TEXT("GearPort") || Id==TEXT("GearStarboard"))
        {
            Mesh->SetRelativeLocation(Pivot+FVector(0.,0.,16.*(1.-Gear)));
            Mesh->SetRelativeRotation(FRotator((Id==TEXT("GearNose")?76.:-71.)*(1.-Gear),0,0));Mesh->SetVisibility(Gear>.045);
        }
        else if(Id==TEXT("ElevonPort") || Id==TEXT("ElevonStarboard"))
            Mesh->SetRelativeRotation(FRotator(F?(Id==TEXT("ElevonPort")?1.:-1.)*F->Bank*.19:0.,0.,0.));
        else if(Id==TEXT("BayPort") || Id==TEXT("BayStarboard"))
            Mesh->SetRelativeRotation(FRotator(0.,0.,F && WaveAge<1.?(Id==TEXT("BayPort")?1.:-1.)*68.*FMath::Sin(UE_PI*WaveAge):0.));
    }
}

FString APortFlightOperations::TrafficTrack(const FPortFlightLog& Flight) const
{
    FString Track;
    for(int I=0;I<Populated && Flight.NearbyTraffic.IsValidIndex(I);++I)
    {
        const auto& Unit=Flight.NearbyTraffic[I];const FVector M=Unit.PositionM,V=Unit.VelocityMS;
        Track+=FString::Printf(TEXT("%s%d:%.2f/%.2f/%.2f/%.2f/%.2f/%.2f"),I?TEXT("|"):TEXT(""),
            I,M.X,M.Y,M.Z,V.X,V.Y,V.Z);
    }
    return Track;
}
