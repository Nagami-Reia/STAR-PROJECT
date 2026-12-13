#include "SurveyShip.h"
#include "SurveyScene.h"
#include "SurveyRegolith.h"
#include "CrewPilotGrip.h"
#include "SurveyDeck.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "FlightContactShape.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyFlightDynamics.h"
#include "SurveyTerrain.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
enum class EContactPart { Hull, Stair, Shoe };
EContactPart ContactPart(const FKConvexElem& Convex)
{
    const FVector C=Convex.CalcAABB(FTransform::Identity,FVector::OneVector).GetCenter();
    if(C.Y>=145. && C.Y<=430. && C.X>66. && C.X<139. && C.Z<0.) return EContactPart::Stair;
    if(C.Z< -94. && FMath::Abs(C.Y)>101. && FMath::Abs(C.Y)<180. &&
        (C.X< -425. || (C.X>140. && C.X<280.))) return EContactPart::Shoe;
    return EContactPart::Hull;
}
}

ASurveyShip::ASurveyShip()
{
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("ShipFrame")));
    RootComponent->SetMobility(EComponentMobility::Movable);
    Grains=CreateDefaultSubobject<USurveyRegolith>(TEXT("LooseRegolith"));
    Grains->SetupAttachment(RootComponent);
    Exterior = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Exterior"));
    Exterior->SetupAttachment(RootComponent);
    Exterior->SetMobility(EComponentMobility::Movable);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> HullMesh(TEXT("/Game/Survey/CrewCabin/CrewFuselage"));
    Exterior->SetStaticMesh(HullMesh.Object);
    Exterior->SetVisibility(false);
    Exterior->SetCastShadow(false);
    Exterior->SetCollisionProfileName(TEXT("BlockAll"));
    Exterior->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
    Exterior->SetCanEverAffectNavigation(false);

    Cockpit = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cockpit"));
    Cockpit->SetupAttachment(RootComponent);
    Cockpit->SetMobility(EComponentMobility::Movable);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CabinMesh(TEXT("/Game/Survey/CrewCabin/CrewInterior"));
    Cockpit->SetStaticMesh(CabinMesh.Object);
    Cockpit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Cockpit->SetCanEverAffectNavigation(false);
    Deck=CreateDefaultSubobject<USurveyDeck>(TEXT("FlightDeckInstruments"));
    const TCHAR* Parts[]={TEXT("CrewStick"),TEXT("CrewThrottle"),TEXT("CrewLiftLever"),TEXT("CrewPedalL"),TEXT("CrewPedalR")};
    const FVector Pivots[]={{448.,0.,83.},{455.,-47.8,82.3},{455.,-57.,82.3},{492.,-25.7,40.5},{492.,25.7,40.5}};
    for(int I=0;I<UE_ARRAY_COUNT(Parts);++I)
    {
        auto* Control=CreateDefaultSubobject<UStaticMeshComponent>(FName(Parts[I]));
        Control->SetupAttachment(Cockpit);
        Control->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*(FString(TEXT("/Game/Survey/CrewCabin/"))+Parts[I])));
        Control->SetRelativeLocation(Pivots[I]);
        Control->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Control->SetCanEverAffectNavigation(false);
        PilotControls.Add(Control);
    }
    FlightBody=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlightDynamics"));
    FlightBody->SetupAttachment(RootComponent);
    FlightBody->SetStaticMesh(HullMesh.Object);
    FlightBody->SetVisibility(false);
    FlightBody->SetCastShadow(false);
    FlightBody->SetCollisionObjectType(ECC_GameTraceChannel2);
    FlightBody->SetCollisionResponseToAllChannels(ECR_Ignore);
    FlightBody->SetCollisionResponseToChannel(ECC_GameTraceChannel3,ECR_Block);
    FlightBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FlightBody->SetEnableGravity(false);
    FlightBody->SetLinearDamping(0.f);
    FlightBody->SetAngularDamping(0.f);
    FlightBody->BodyInstance.bUseCCD=true;
    FlightBody->SetNotifyRigidBodyCollision(true);
    FlightBody->OnComponentHit.AddDynamic(this,&ASurveyShip::HullContact);
    FlightBody->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> ProbeMesh(TEXT("/Game/Survey/SettlementArt/SoundingTransducer"));
    ProbeBody=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SoundingMass"));
    ProbeBody->SetupAttachment(RootComponent);
    ProbeBody->SetStaticMesh(Ball.Object);
    ProbeBody->SetRelativeScale3D(FVector(.22,.22,.19));
    ProbeBody->SetVisibility(false);
    ProbeBody->SetCollisionObjectType(ECC_GameTraceChannel2);
    ProbeBody->SetCollisionResponseToAllChannels(ECR_Ignore);
    ProbeBody->SetCollisionResponseToChannel(ECC_GameTraceChannel3,ECR_Block);
    ProbeBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ProbeBody->SetEnableGravity(false);
    ProbeBody->BodyInstance.bUseCCD=true;
    ProbeBody->SetNotifyRigidBodyCollision(true);
    ProbeBody->OnComponentHit.AddDynamic(this,&ASurveyShip::ProbeContact);
    ProbeBody->SetCanEverAffectNavigation(false);
    ProbeVisual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SoundingProbe"));
    ProbeVisual->SetupAttachment(RootComponent);
    ProbeVisual->SetAbsolute(true,true,true);
    ProbeVisual->SetStaticMesh(ProbeMesh.Object);
    ProbeVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ProbeVisual->SetVisibility(false,true);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> TickMesh(TEXT("/Engine/BasicShapes/Cube"));
    auto* CabinLight=CreateDefaultSubobject<UPointLightComponent>(TEXT("InstrumentFlood"));
    CabinLight->SetupAttachment(Cockpit);
    CabinLight->SetRelativeLocation(FVector(428.,15.,155.));
    CabinLight->SetIntensityUnits(ELightUnits::Lumens);
    CabinLight->SetIntensity(28.f);
    CabinLight->SetSourceRadius(14.f);
    CabinLight->SetSpecularScale(.58f);
    CabinLight->SetLightColor(FLinearColor(1.f,.70f,.43f));
    CabinLight->SetAttenuationRadius(125.f);
    CabinLight->SetCastShadows(false);
    for(int32 I=0;I<2;++I)
    {
        auto* Dome=CreateDefaultSubobject<USpotLightComponent>(I?TEXT("ForwardCabinDome"):TEXT("CabinCeilingLamp"));
        Dome->SetupAttachment(Cockpit);
        Dome->SetRelativeLocationAndRotation(FVector(I?185.:-4.,0.,163.),FRotator(-90.,0.,0.));
        Dome->SetIntensityUnits(ELightUnits::Lumens);
        Dome->SetIntensity(I?152.f:132.f);
        Dome->SetLightColor(FLinearColor(1.f,.69f,.39f));
        Dome->SetInnerConeAngle(54.f);
        Dome->SetOuterConeAngle(79.f);
        Dome->SetSourceRadius(15.f);
        Dome->SetSpecularScale(.65f);
        Dome->SetAttenuationRadius(295.f);
        Dome->SetCastShadows(true);
    }
    Hardware.Install(*this);
    InstallCrewHardware();
    SetPilotAboard(false);
}

void ASurveyShip::BeginPlay()
{
    Super::BeginPlay();
    Deck->Install(Cockpit);
    if(const auto* Setup=FlightBody->GetBodySetup())
        for(const auto& Convex:Setup->AggGeom.ConvexElems)
        {
            const auto Part=ContactPart(Convex);
            if(Part==EContactPart::Stair) continue;
            auto& Points=Part==EContactPart::Shoe?ShoeContactVertices:HullContactVertices;
            const FTransform Transform=Convex.GetTransform();
            for(const FVector& Point:Convex.VertexData) Points.Add(Transform.TransformPosition(Point));
        }
    // Each craft has a local solver frame. Concurrent hulls must not share remote planets' terrain proxies.
    TSet<int32> Used;
    for(TActorIterator<ASurveyShip> It(GetWorld());It;++It)
        if(*It!=this && It->PhysicsSlot!=INDEX_NONE) Used.Add(It->PhysicsSlot);
    PhysicsSlot=0;
    while(Used.Contains(PhysicsSlot)) ++PhysicsSlot;
    SolverAnchor=FVector(750000.*(PhysicsSlot%8),750000.*(PhysicsSlot/8),0.);
}

void ASurveyShip::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    SurveyBoardingFooting();
    const bool StairsWereReady=Hardware.Stair>=.99;
    Hardware.Advance(FMath::Min(double(DeltaSeconds),.15));
    if(BoardingExtension.Risers && StairsWereReady!=(Hardware.Stair>=.99)) ContactReach=0.;
    if(HasLocalDynamics() && bShoesActive!=(Hardware.Gear>.72)) ApplyLandingCollision();
    static const bool TraceHardware=FParse::Param(FCommandLine::Get(),TEXT("SurveyHardwareTrace"));
    if(TraceHardware && GetWorld()->GetTimeSeconds()>=HardwareTraceTime)
    {
        HardwareTraceTime=GetWorld()->GetTimeSeconds()+.20;
        UE_LOG(LogTemp,Display,TEXT("Flight hardware | gear %.3f | stair %.3f | main %.3f | lift %.3f | shoe contacts %d"),
            Hardware.Gear,Hardware.Stair,Hardware.Exhaust,Hardware.LiftExhaust,int(bShoesActive));
    }
}

void ASurveyShip::ApplyLandingCollision()
{
    auto* Setup=FlightBody->GetBodySetup();
    if(!Setup) return;
    bShoesActive=Hardware.Gear>.72;
    auto& Body=FlightBody->BodyInstance;
    const int32 First=Setup->AggGeom.SphereElems.Num()+Setup->AggGeom.BoxElems.Num()+Setup->AggGeom.SphylElems.Num();
    for(int32 I=0;I<Setup->AggGeom.ConvexElems.Num();++I)
    {
        const auto Part=ContactPart(Setup->AggGeom.ConvexElems[I]);
        if(Part!=EContactPart::Hull)
            Body.SetShapeCollisionEnabled(First+I,Part==EContactPart::Shoe && bShoesActive?
                ECollisionEnabled::PhysicsOnly:ECollisionEnabled::NoCollision,false);
    }
    Body.UpdatePhysicsFilterData();
}

void ASurveyShip::SetPilotAboard(bool bAboard)
{
    StowProbe();
    Hardware.Board(bAboard);
    Hardware.ShowExterior(true);
    Exterior->SetCollisionEnabled(bAboard ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
    Cockpit->SetHiddenInGame(false,true);
    if(bAboard) StopWalking();
    StopFlightBody();
}

void ASurveyShip::SetPilotControls(double Throttle,double StickPitch,double StickRoll,double Pedal,double Dt)
{
    const FRotator Rotations[]={{StickPitch*13.,0.,StickRoll*16.},{-24.+48.*Throttle,0.,0.},
        {-20.+40.*Hardware.LiftExhaust,0.,0.},{10.*Pedal,0.,0.},{-10.*Pedal,0.,0.}};
    for(int I=0;I<PilotControls.Num();++I)
        PilotControls[I]->SetRelativeRotation(FMath::RInterpTo(PilotControls[I]->GetRelativeRotation(),Rotations[I],Dt,12.));
}

FVector ASurveyShip::PilotContact(int32 Limb) const
{
    if(Limb<2) return PilotGripFrame(Limb).TransformPosition(CrewPilotGrip::PalmContact(Limb));
    return PilotControls[Limb+1]->GetComponentTransform().TransformPosition(FVector(-1.6,0.,14.));
}

FTransform ASurveyShip::PilotGripFrame(int32 Side) const
{
    return PilotControls[Side ? 0 : 1]->GetComponentTransform();
}

FVector ASurveyShip::PilotPedalNormal(int32 Side) const
{
    return PilotControls[3+Side]->GetComponentTransform().TransformVectorNoScale(FVector(-.922,0.,.387)).GetSafeNormal();
}

void ASurveyShip::SetChaseView(bool bChase)
{
    Hardware.ShowExterior(true);
    Cockpit->SetHiddenInGame(false,true);
}

bool ASurveyShip::HasLocalDynamics() const
{
    return FlightBody->IsSimulatingPhysics();
}

FVector ASurveyShip::AngularVelocity() const
{
    return HasLocalDynamics() ? FlightBody->GetPhysicsAngularVelocityInRadians() : FVector::ZeroVector;
}

void ASurveyShip::EndPlay(const EEndPlayReason::Type Reason)
{
    if(IsValid(ContactFrame)) ContactFrame->Destroy();
    Super::EndPlay(Reason);
}

void ASurveyShip::HullContact(UPrimitiveComponent*,AActor*,UPrimitiveComponent* OtherPart,FVector Impulse,const FHitResult& Hit)
{
    ++ContactCount;
    LastContactNormal=Hit.ImpactNormal;
    if(OtherPart && Hit.ImpactNormal.Dot(LocalUp)>.55)
    {
        LastSupportTime=GetWorld()->GetTimeSeconds();
        LastSupportShape=OtherPart;
        LastSupportLocalPoint=FlightBody->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint);
        LastSupportWorldPoint=PhysicsOrigin+Hit.ImpactPoint;
        LastSupportPlaneNormal=Hit.ImpactNormal;
    }
    const double EquivalentMS=Impulse.Size()/(100.*FMath::Max(1.f,FlightBody->GetMass()));
    LatestContactMS=EquivalentMS;
    if((ContactCount==1 || EquivalentMS>1.) && FParse::Param(FCommandLine::Get(),TEXT("SurveyDynamicsTrace")))
    {
        const UBodySetup* Geometry=OtherPart?OtherPart->GetBodySetup():nullptr;
        UE_LOG(LogTemp,Display,TEXT("Survey hull contact | body %s | geometry %s | impulse %.1f Ns | equivalent %.2f m/s | normal %s"),
            *GetNameSafe(OtherPart),*GetNameSafe(Geometry?Geometry->GetOuter():nullptr),Impulse.Size()*.01,EquivalentMS,*Hit.ImpactNormal.ToString());
    }
    if (EquivalentMS>1.)
    {
        ++ImpactCount;
        const FVector Arm=(Hit.ImpactPoint-FlightBody->GetCenterOfMass())*.01;
        const FVector SurfaceVelocity=OtherPart?OtherPart->GetPhysicsLinearVelocityAtPoint(Hit.ImpactPoint)*.01:FVector::ZeroVector;
        const double Closing=FSurveyAirframe::ClosingSpeed(IncomingVelocityMS,IncomingSpin,Arm,SurfaceVelocity,Hit.ImpactNormal);
        PendingNormalMS=FMath::Max(PendingNormalMS,Closing);
        PendingCollisionMS=FMath::Max(PendingCollisionMS,FMath::Max(EquivalentMS,Closing));
        LastImpactMS=EquivalentMS;
        LastImpactTime=GetWorld()->GetTimeSeconds();
    }
}

bool ASurveyShip::GearSupported() const
{
    return HasLocalDynamics() && GetWorld()->GetTimeSeconds()-LastSupportTime<.22;
}

double ASurveyShip::GroundClearanceM(double OriginHeightCm,FVector RadialUp) const
{
    const FVector Axis=GetActorQuat().UnrotateVector(RadialUp);
    const bool WithShoes=Hardware.Gear>.72;
    if(!ClearanceAxis.Equals(Axis,.000001) || WithShoes!=bClearanceWithShoes)
    {
        LowestContactCm=0.;
        for(const FVector& P:HullContactVertices) LowestContactCm=FMath::Min(LowestContactCm,P.Dot(Axis));
        if(WithShoes) for(const FVector& P:ShoeContactVertices) LowestContactCm=FMath::Min(LowestContactCm,P.Dot(Axis));
        ClearanceAxis=Axis;
        bClearanceWithShoes=WithShoes;
    }
    const double TerrainCm=FMath::Max(0.,OriginHeightCm+LowestContactCm);
    double ClosestCm=TerrainCm;
    if(HasLocalDynamics() && TerrainCm>0. && TerrainCm<50000.)
    {
        // Measure the surface under the aircraft before touchdown as well as after takeoff.
        // A single manifold point can be on the far wing of a banked aircraft.
        const FTransform Hull(FlightBody->GetComponentQuat(),PhysicsOrigin+FlightBody->GetComponentLocation());
        const FVector Centre=Hull.GetLocation();
        FCollisionQueryParams Query(SCENE_QUERY_STAT(SurveyLandingHeight),false,this);
        FHitResult Floor;
        if(GetWorld()->LineTraceSingleByChannel(Floor,Centre+RadialUp*25.,Centre-RadialUp*(OriginHeightCm+40.),
            ECC_GameTraceChannel1,Query) && Floor.ImpactNormal.Dot(RadialUp)>.55)
        {
            const FVector Plane=Hull.InverseTransformVectorNoScale(Floor.ImpactNormal);
            FVector Low=FVector::ZeroVector;
            auto Lowest=[&](const TArray<FVector>& Points)
            {
                for(const FVector& Point:Points) if(Point.Dot(Plane)<Low.Dot(Plane)) Low=Point;
            };
            Lowest(HullContactVertices);
            if(WithShoes) Lowest(ShoeContactVertices);
            const FVector Shoe=Hull.TransformPosition(Low);
            FHitResult Below;
            if(GetWorld()->LineTraceSingleByChannel(Below,Shoe+RadialUp*30.,Shoe-RadialUp*(TerrainCm+40.),
                ECC_GameTraceChannel1,Query) && Below.ImpactNormal.Dot(RadialUp)>.55)
                ClosestCm=FMath::Clamp((Shoe-Below.ImpactPoint).Dot(RadialUp),0.,ClosestCm);
        }
    }
    UPrimitiveComponent* Support=LastSupportShape.Get();
    if(TerrainCm>0. && HasLocalDynamics() && Support && Support->IsQueryCollisionEnabled())
    {
        const FVector Shoe=FlightBody->GetComponentTransform().TransformPosition(LastSupportLocalPoint);
        FHitResult Hit;
        if(Support->LineTraceComponent(Hit,Shoe+RadialUp*12.,Shoe-RadialUp*(TerrainCm+12.),FCollisionQueryParams::DefaultQueryParam) &&
            Hit.ImpactNormal.Dot(RadialUp)>.55)
        {
            const double Gap=(Shoe-Hit.ImpactPoint).Dot(RadialUp);
            return FMath::Clamp(Gap,0.,ClosestCm)*.01;
        }
        // The contact manifold can include the edge of a shoe where a zero-width ray misses.
        const double Alignment=LastSupportPlaneNormal.Dot(RadialUp);
        if(GearSupported() && Alignment>.55)
        {
            const double Gap=(PhysicsOrigin+Shoe-LastSupportWorldPoint).Dot(LastSupportPlaneNormal)/Alignment;
            return FMath::Clamp(Gap,0.,ClosestCm)*.01;
        }
    }
    return ClosestCm*.01;
}

double ASurveyShip::TakeCollisionSpeed(double& NormalSpeed)
{
    NormalSpeed=PendingNormalMS;
    PendingNormalMS=0.;
    const double Peak=PendingCollisionMS;
    PendingCollisionMS=0.;
    if(Peak>=14. && HasLocalDynamics())
    {
        FlightBody->SetPhysicsLinearVelocity(FlightBody->GetPhysicsLinearVelocity()*.08);
        FlightBody->SetPhysicsAngularVelocityInRadians(FlightBody->GetPhysicsAngularVelocityInRadians()*.12);
    }
    return Peak;
}

void ASurveyShip::StopFlightBody()
{
    IncomingVelocityMS=IncomingSpin=FVector::ZeroVector;
    PendingCollisionMS=PendingNormalMS=0.;
    if (!HasLocalDynamics()) return;
    FlightBody->SetSimulatePhysics(false);
    LastSupportTime=-100.;
    LastSupportShape.Reset();
    FlightBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FlightBody->AttachToComponent(RootComponent,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    DisableContacts();
}

void ASurveyShip::DisableContacts()
{
    if(TerrainContact) TerrainContact->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    for(const auto& Shape : SceneryContacts) Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ContactReach=0.;
}

bool ASurveyShip::ProbeInUse() const
{
    return ProbeBody && ProbeBody->IsSimulatingPhysics();
}

void ASurveyShip::LaunchProbe(ESurveyBody Body,FVector Eye,FVector Direction)
{
    if(HasLocalDynamics()) return;
    StowProbe();
    const FVector Up=SurveySystem::LocalCm(Body,Eye,GetWorld()).GetSafeNormal();
    if(!HasWalker()) { PhysicsOrigin=Eye-SolverAnchor; ContactReach=0.; }
    UpdateContactGeometry(Body,Eye,920.);
    ProbeBody->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
    ProbeBody->SetWorldLocation(Eye-PhysicsOrigin+Direction*28.,false,nullptr,ETeleportType::TeleportPhysics);
    ProbeBody->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
    ProbeBody->SetSimulatePhysics(true);
    ProbeBody->SetMassOverrideInKg(NAME_None,.64f,true);
    ProbeBody->SetPhysicsLinearVelocity(Direction*1080.+Up*90.);
    ProbeBody->SetPhysicsAngularVelocityInRadians(Up*9.);
    ProbeVisual->SetWorldLocation(Eye+Direction*28.);
    ProbeVisual->SetVisibility(true,true);
    bProbeContact=bPulseSent=bProbeOnSoil=false;
    ProbeStart=GetWorld()->GetTimeSeconds();
}

void ASurveyShip::StowProbe()
{
    if(!ProbeInUse()) return;
    ProbeBody->SetSimulatePhysics(false);
    ProbeBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ProbeBody->AttachToComponent(RootComponent,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    ProbeVisual->SetVisibility(false,true);
    if(!HasWalker()) DisableContacts();
}

void ASurveyShip::ProbeContact(UPrimitiveComponent*,AActor*,UPrimitiveComponent* OtherPart,FVector,const FHitResult& Hit)
{
    if(bProbeContact) return;
    bProbeContact=true;
    ProbeContactWorld=PhysicsOrigin+Hit.ImpactPoint;
    bProbeOnSoil=OtherPart==TerrainContact;
    if(FParse::Param(FCommandLine::Get(),TEXT("SurveyDynamicsTrace")))
        UE_LOG(LogTemp,Display,TEXT("Survey probe contact | flight %.3f s | travel %.2f m | normal %s"),
            GetWorld()->GetTimeSeconds()-ProbeStart,FVector::Dist(PhysicsOrigin+SolverAnchor,ProbeContactWorld)*.01,*Hit.ImpactNormal.ToString());
}

bool ASurveyShip::AdvanceProbe(ESurveyBody Body,FVector& FirstContact)
{
    if(!ProbeInUse()) return false;
    if(GetWorld()->GetTimeSeconds()-ProbeStart>10.){StowProbe();return false;}
    const FVector P=PhysicsOrigin+ProbeBody->GetComponentLocation();
    const FVector Local=SurveySystem::LocalCm(Body,P,GetWorld()),Up=Local.GetSafeNormal();
    const auto& Planet=SurveyAtmosphere::GetPlanet(uint8(Body));
    const auto Air=SurveyAtmosphere::Sample(Planet,Local.Size()*.01-Planet.RadiusKm*1000.);
    const FVector V=ProbeBody->GetPhysicsLinearVelocity()*.01;
    UpdateContactGeometry(Body,P,V.Size()*40.);
    ProbeBody->AddForce((-Up*Air.GravityMS2*ProbeBody->GetMass()-V*(.013*Air.DensityKgM3*V.Size()))*100.);
    ProbeVisual->SetWorldLocationAndRotation(P,ProbeBody->GetComponentQuat());
    if(!bProbeContact || bPulseSent) return false;
    FirstContact=ProbeContactWorld;
    if(bProbeOnSoil) Grains->Disturb(Body,FirstContact,Up,2.25,Air.DensityKgM3,SurveyFlight::AirAbove(Body,Local*.01).Wind,Air.GravityMS2);
    bPulseSent=true;
    return true;
}

void ASurveyShip::UpdateContactGeometry(ESurveyBody Body,FVector Position,double TravelCm,bool PreparingWalker)
{
    if(!ContactFrame)
    {
        ContactFrame=GetWorld()->SpawnActor<AActor>();
        ContactFrame->SetActorHiddenInGame(true);
        TerrainContact=NewObject<UProceduralMeshComponent>(ContactFrame,TEXT("FlightTerrain"));
        ContactFrame->AddInstanceComponent(TerrainContact);
        ContactFrame->SetRootComponent(TerrainContact);
        TerrainContact->SetVisibility(false);
        TerrainContact->SetCollisionObjectType(ECC_GameTraceChannel3);
        TerrainContact->SetCollisionResponseToAllChannels(ECR_Ignore);
        TerrainContact->SetCollisionResponseToChannel(ECC_GameTraceChannel2,ECR_Block);
        TerrainContact->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        TerrainContact->SetCanEverAffectNavigation(false);
        TerrainContact->RegisterComponent();
    }
    const FVector Centre=SurveySystem::StageCentreM(Body,GetWorld())*100.;
    const FVector Local=Position-Centre,Up=Local.GetSafeNormal();
    const double Reach=FMath::Clamp(2400.+TravelCm,2400.,18000.);
    if(ContactReach>=Reach*.85 && FVector::DistSquared(Position,ContactCentre)<FMath::Square(ContactReach*.45)) return;
    ContactReach=Reach;
    ContactCentre=Position;
    const double Ground=SurveyTerrain::GroundRadius(Up,Body);
    if(Local.Size()-Ground<Reach+800.)
    {
        FVector East,North;
        Up.FindBestAxisVectors(East,North);
        if(FVector::CrossProduct(East,North).Dot(Up)<0.) North=-North;
        const int N=PreparingWalker || HasWalker()?22:6;
        TArray<FVector> Vertices;
        TArray<int32> Indices;
        for(int Y=0;Y<=N;++Y) for(int X=0;X<=N;++X)
        {
            const FVector Dir=(Up*Ground+East*((2.*X/N-1.)*Reach)+North*((2.*Y/N-1.)*Reach)).GetSafeNormal();
            Vertices.Add(Dir*SurveyTerrain::GroundRadius(Dir,Body)-Up*Ground);
            if(X<N && Y<N)
            {
                const int I=Y*(N+1)+X;
                Indices.Append({I,I+N+1,I+1,I+1,I+N+1,I+N+2});
            }
        }
        TerrainContact->SetWorldLocation(Centre+Up*Ground-PhysicsOrigin,false,nullptr,ETeleportType::TeleportPhysics);
        TerrainContact->CreateMeshSection(0,Vertices,Indices,{},{},{},{},true);
        TerrainContact->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    }
    else TerrainContact->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    TArray<FOverlapResult> Nearby;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SurveyHullScenery),false,this);
    GetWorld()->OverlapMultiByChannel(Nearby,Position,FQuat::Identity,ECC_GameTraceChannel1,
        FCollisionShape::MakeSphere(Reach),Query);
    int Count=0;
    auto Place=[&](UBodySetup* Setup,FTransform Transform)
    {
        Transform.AddToTranslation(-PhysicsOrigin);
        if(!SceneryContacts.IsValidIndex(Count))
        {
            auto* Shape=NewObject<UFlightContactShape>(ContactFrame);
            Shape->SetMobility(EComponentMobility::Movable);
            Shape->SetCollisionObjectType(ECC_GameTraceChannel3);
            Shape->SetCollisionResponseToAllChannels(ECR_Ignore);
            Shape->SetCollisionResponseToChannel(ECC_GameTraceChannel2,ECR_Block);
            Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Shape->SetCanEverAffectNavigation(false);
            ContactFrame->AddInstanceComponent(Shape);
            Shape->RegisterComponent();
            SceneryContacts.Add(Shape);
        }
        auto* Shape=SceneryContacts[Count++].Get();
        if(Shape->Geometry!=Setup)
        {
            Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Shape->Geometry=Setup;
        }
        Shape->SetWorldTransform(Transform,false,nullptr,ETeleportType::TeleportPhysics);
        Shape->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    };
    if((PreparingWalker || HasWalker()) && Exterior->GetBodySetup() && FVector::DistSquared(Position,GetActorLocation())<FMath::Square(Reach+400.))
    {
        Place(Exterior->GetBodySetup(),GetActorTransform());
        const auto& Ext=BoardingExtension;
        if(Ext.Risers && Hardware.Stair>=.99 && TreadContactMesh && TreadContactMesh->GetBodySetup())
        {
            UBodySetup* Solid=TreadContactMesh->GetBodySetup();
            const FTransform Hull=GetActorTransform();
            const FQuat Floor=FRotationMatrix::MakeFromXZ(Ext.Across,Ext.Up).ToQuat();
            auto AddBox=[&](FVector BoxCentre,FQuat Rotation,FVector Dimensions)
            {Place(Solid,FTransform(Hull.GetRotation()*Rotation,Hull.TransformPosition(BoxCentre),Dimensions*.01));};
            for(int I=0;I<=Ext.Risers;++I)
            {
                const FVector StepCentre=Ext.Tread(I)-Ext.Up*1.7;
                AddBox(StepCentre,Floor,FVector(86.,26.,3.4));
                if(I%3==0 || I==Ext.Risers)
                    AddBox(Ext.Rail(I)-Ext.Up*42.,Floor,FVector(3.8,3.8,84.));
            }
            const FVector A=Ext.Rail(0),B=Ext.Rail(Ext.Risers);
            AddBox((A+B)*.5,FRotationMatrix::MakeFromX(B-A).ToQuat(),FVector((B-A).Size(),4.2,4.2));
        }
    }
    TSet<UPrimitiveComponent*> Visited;
    for(const auto& Hit : Nearby)
    {
        auto* Part=Hit.GetComponent();
        if(!Part || Visited.Contains(Part) || Part->GetCollisionResponseToChannel(ECC_GameTraceChannel1)!=ECR_Block) continue;
        Visited.Add(Part);
        auto* Setup=Part->GetBodySetup();
        if(!Setup) continue;
        if(auto* Instances=Cast<UInstancedStaticMeshComponent>(Part))
        {
            for(const int I : Instances->GetInstancesOverlappingSphere(Position,Reach,true))
            {
                FTransform Instance;
                if(Instances->GetInstanceTransform(I,Instance,true)) Place(Setup,Instance);
            }
        }
        else Place(Setup,Part->GetComponentTransform());
    }
    for(int I=Count;I<SceneryContacts.Num();++I)
        SceneryContacts[I]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ASurveyShip::Fly(ESurveyBody Body,FVector& Position,FQuat& Orientation,FVector& VelocityMS,FVector InitialSpin,
    const SurveyFlight::FControls& Controls,const SurveyWeather::FReading& Air,bool Supported,double Dt)
{
    // Keep Chaos near the origin even at another planet. The visual world stays
    // in double-precision system coordinates. The hull, four shoes and scenery
    // share the same physical frame; Chaos resolves their contact impulses.
    if(!HasLocalDynamics())
    {
        StopWalking();
        PhysicsOrigin=Position-SolverAnchor;
        UpdateContactGeometry(Body,Position,VelocityMS.Size()*40.);
        FlightBody->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
        FlightBody->SetWorldLocationAndRotation(SolverAnchor,Orientation,false,nullptr,ETeleportType::TeleportPhysics);
        FlightBody->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
        FlightBody->SetSimulatePhysics(true);
        ApplyLandingCollision();
        LastMassKg=-1.;
        FlightBody->SetPhysicsLinearVelocity(VelocityMS*100.);
        FlightBody->SetPhysicsAngularVelocityInRadians(InitialSpin);
    }
    Position=PhysicsOrigin+FlightBody->GetComponentLocation();
    Orientation=FlightBody->GetComponentQuat();
    VelocityMS=FlightBody->GetPhysicsLinearVelocity()*.01;
    IncomingVelocityMS=VelocityMS;
    IncomingSpin=FlightBody->GetPhysicsAngularVelocityInRadians();
    if (FVector::DistSquared(Position,PhysicsOrigin+SolverAnchor)>FMath::Square(200000.))
    {
        PhysicsOrigin=Position-SolverAnchor;
        ContactReach=0.;
        FlightBody->SetWorldLocation(SolverAnchor,false,nullptr,ETeleportType::TeleportPhysics);
    }
    UpdateContactGeometry(Body,Position,VelocityMS.Size()*40.);
    const FVector Local=SurveySystem::LocalCm(Body,Position,GetWorld()),Up=Local.GetSafeNormal();
    LocalUp=Up;
    const FVector Gravity=SurveyEphemeris::GravityInBody(Body,{Local*.01,VelocityMS},USurveyScene::Time(GetWorld()));
    if(!Supported && VelocityMS.Size()>.75)bLeftLandingPrints=false;
    if(Supported && bShoesActive && !bLeftLandingPrints && LastSupportShape.Get()==TerrainContact &&
        (Body!=ESurveyBody::Meridian || !SurveyTerrain::IsGradedMeridianGround(Local)))
    {
        // Project each load-bearing pad independently. A shoe that is still in the
        // air on a slope must leave no trace. This does not change the solver contacts.
        bool Touched=false;
        for(int Quadrant=0;Quadrant<4;++Quadrant)
        {
            FBox Foot(ForceInit);
            for(const FVector& Point:ShoeContactVertices)
                if(int(Point.X>0.)*2+int(Point.Y>0.)==Quadrant)Foot+=Point;
            if(!Foot.IsValid)continue;
            FVector Toe=Foot.GetCenter();Toe.Z=Foot.Min.Z;
            const FVector At=Position+Orientation.RotateVector(Toe);
            const FVector Radial=SurveySystem::LocalCm(Body,At,GetWorld());
            const double Height=Radial.Size()-SurveyTerrain::GroundRadius(Radial.GetSafeNormal(),Body);
            if(FMath::Abs(Height)>8.)continue;
            Grains->LeavePrint(Body,At-Up*Height,Orientation.GetForwardVector(),LastSupportPlaneNormal,Air.Wind.Size(),true);
            Touched=true;
        }
        bLeftLandingPrints=Touched;
    }
    auto Command=Controls;
    Command.VehicleKg=SurveyLaunch::Mass(PropellantKg);
    Command.Stick*=Airframe.ControlAuthority();
    Command.PropulsionEnabled=Controls.PropulsionEnabled && PropellantKg>0.;
    Command.WingHeightM=FMath::Max(0.,(Local.Size()-SurveyTerrain::GroundRadius(Up,Body))*.01);
    if(FMath::Abs(LastMassKg-Command.VehicleKg)>1.)
    {
        FlightBody->SetMassOverrideInKg(NAME_None,Command.VehicleKg,true);
        FlightBody->SetCenterOfMass(FVector(SurveyLaunch::BalanceCm(PropellantKg)-SurveyLaunch::BalanceCm(SurveyLaunch::TankKg),0.,0.));
        LastMassKg=Command.VehicleKg;
    }
    Command.SurfaceUp=Up;
    Command.SurfaceAssist=Controls.DampRates && !Supported && Controls.PropulsionEnabled;
    auto Loads=SurveyFlight::Loads(Orientation,VelocityMS,Gravity,Air,Command,Hardware.Gear,Hardware.Stair<=.06,Dt);
    const FVector JetAlpha=SurveyFlight::AngularAcceleration(Orientation,AngularVelocity(),Command,Supported);
    const FVector BodyTorqueNm=Orientation.UnrotateVector(FlightBody->ScaleByMomentOfInertia(JetAlpha))*.0001;
    const double Delivered=Loads.DrawPropellant(PropellantKg,Command.VehicleKg,Dt,SurveyLaunch::AttitudeForceN(BodyTorqueNm));
    const auto* Scene=GetWorld()->GetSubsystem<USurveyScene>();
    const FVector SolarPosition=Scene->UnprojectM(Position*.01);
    const double Sun=SurveyEphemeris::Flux(SolarPosition)*SurveyEphemeris::SunFraction(SolarPosition,Scene->Seconds);
    const double NormalAcceleration=(Loads.Acceleration-Gravity).Dot(Orientation.GetUpVector())+
        (Supported?FMath::Max(0.,-Gravity.Dot(Orientation.GetUpVector())):0.);
    Airframe.Step(Air.DensityKgM3,Air.AirK,(VelocityMS-Air.Wind).Size(),Sun,NormalAcceleration,Dt);
    Hardware.SetPower(Loads.Main,Loads.Lift,Air.PressurePa);
    const double Above=Command.WingHeightM,Now=GetWorld()->GetTimeSeconds();
    if(Above<5.5 && Loads.Lift>.18 && Now>=NextGroundWash)
    {
        NextGroundWash=Now+.13;
        const FVector Ground=Position-Up*Above*100.;
        FHitResult Obstruction;
        const bool Raised=GetWorld()->LineTraceSingleByChannel(Obstruction,Ground+Up*175.,Ground+Up*8.,
            ECC_GameTraceChannel1,FCollisionQueryParams(SCENE_QUERY_STAT(RegolithApron),false,this));
        if(!Raised) Grains->Disturb(Body,Ground,Up,Loads.Lift*3.2,Air.DensityKgM3,Air.Wind,Air.GravityMS2);
    }
    FlightBody->AddForce(Loads.Acceleration*(100.*FlightBody->GetMass()));
    const FVector Accel=JetAlpha*Delivered+Loads.AerodynamicAngularAcceleration;
    FlightBody->AddTorqueInRadians(FlightBody->ScaleByMomentOfInertia(Accel));
}
