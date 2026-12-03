#include "SurveyShip.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyTerrain.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

namespace
{
// The eye is 1.75 m from the soles. The pressure garment is 58 cm across the hips.
constexpr double HalfHeight=92.;
constexpr double SuitRadius=29.;
constexpr double EyeFromCentre=175.-HalfHeight;
constexpr double EyeFromSole=175.;
// The leg extension gives a 128 kg suited walker about 219 J of vertical kinetic energy.
constexpr double SuitedTakeoffCmS=185.;

FVector ClearWalkerCentre(UWorld& World,FVector Start,FQuat Rotation,FVector Up,FVector Outward,const FCollisionQueryParams& Query)
{
    // Leave a small contact skin outside the actual suited capsule. Query the same
    // low-coordinate solids that Chaos will simulate, including the parked hull.
    const FCollisionShape Suit=FCollisionShape::MakeCapsule(SuitRadius+.5,HalfHeight+.5);
    auto Clear=[&](FVector Point) { return !World.OverlapBlockingTestByChannel(Point,Rotation,ECC_GameTraceChannel2,Suit,Query); };
    if(Clear(Start)) return Start;
    FVector Point=Start;
    for(int Iteration=0;Iteration<6;++Iteration)
    {
        TArray<FOverlapResult> Hits;
        World.OverlapMultiByChannel(Hits,Point,Rotation,ECC_GameTraceChannel2,Suit,Query);
        FMTDResult Deepest;
        for(const FOverlapResult& Hit:Hits)
        {
            UPrimitiveComponent* Part=Hit.GetComponent();
            FMTDResult Overlap;
            if(Hit.bBlockingHit && Part && Part->ComputePenetration(Overlap,Suit,Point,Rotation) && Overlap.Distance>Deepest.Distance)
                Deepest=Overlap;
        }
        if(Deepest.Distance<=0. || Deepest.Distance>180.) break;
        Point+=Deepest.Direction*(Deepest.Distance+.8);
        if(Clear(Point)) return Point;
    }
    FVector Side;
    Outward=FVector::VectorPlaneProject(Outward,Up).GetSafeNormal();
    if(Outward.IsNearlyZero()) Up.FindBestAxisVectors(Outward,Side);
    else Side=FVector::CrossProduct(Up,Outward);
    for(double Distance:{4.,12.,26.,48.,80.,135.,220.})
        for(FVector Direction:{Outward,Up,Side,-Side,-Outward})
            if(Clear(Start+Direction*Distance)) return Start+Direction*Distance;
    // A legacy save can start deep inside a solid. Find the top supporting plane
    // by sweeping the full capsule from above the obstructed location.
    FVector Above=Start+Up*256.;
    for(int Lift=0;Lift<10 && !Clear(Above);++Lift) Above=Start+2.*(Above-Start);
    FHitResult Surface;
    if(World.SweepSingleByChannel(Surface,Above,Start,Rotation,ECC_GameTraceChannel2,Suit,Query) && !Surface.bStartPenetrating)
    {
        Point=Surface.Location+Up;
        if(Clear(Point)) return Point;
    }
    return Above;
}

TOptional<FVector> NearestDeckSupport(const TArray<FTransform>& Surfaces,FVector Feet)
{
    TOptional<FVector> Point;
    double Best=TNumericLimits<double>::Max();
    for(const FTransform& Surface:Surfaces)
    {
        const FVector Half=Surface.GetScale3D().GetAbs()*50.;
        const FQuat Q=Surface.GetRotation();
        if(Half.X<20. || Half.Y<20. || Half.Z>FMath::Min(Half.X,Half.Y) || Q.GetUpVector().Z<.64)
            continue;
        const FVector Local=Q.UnrotateVector(Feet-Surface.GetTranslation());
        const FVector Top(FMath::Clamp(Local.X,-Half.X+15.,Half.X-15.),
            FMath::Clamp(Local.Y,-Half.Y+15.,Half.Y-15.),Half.Z);
        const FVector Candidate=Surface.GetTranslation()+Q.RotateVector(Top);
        const double Distance=FVector::DistSquared(Candidate,Feet);
        if(Distance<Best) { Point=Candidate+FVector::UpVector*EyeFromSole; Best=Distance; }
    }
    return Point;
}
}

void ASurveyShip::InstallCrewHardware()
{
    TreadContactMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    WalkerBody=CreateDefaultSubobject<UCapsuleComponent>(TEXT("SuitedWalker"));
    WalkerBody->SetupAttachment(RootComponent);
    WalkerBody->SetCapsuleSize(SuitRadius,HalfHeight);
    WalkerBody->SetCanEverAffectNavigation(false);
    WalkerBody->SetCollisionObjectType(ECC_GameTraceChannel2);
    WalkerBody->SetCollisionResponseToAllChannels(ECR_Ignore);
    WalkerBody->SetCollisionResponseToChannel(ECC_GameTraceChannel3,ECR_Block);
    WalkerBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    WalkerBody->SetEnableGravity(false);
    WalkerBody->BodyInstance.bUseCCD=true;
    WalkerBody->BodyInstance.SetMaxDepenetrationVelocity(85.f);
    WalkerBody->BodyInstance.bLockXRotation=true;
    WalkerBody->BodyInstance.bLockYRotation=true;
    WalkerBody->BodyInstance.bLockZRotation=true;
    WalkerBody->BodyInstance.SetDOFLock(EDOFMode::SixDOF);
    WalkerBody->SetLinearDamping(0.);
    auto* Sole=CreateDefaultSubobject<UPhysicalMaterial>(TEXT("BootSoles"));
    Sole->Friction=.22f;
    Sole->Restitution=0.f;
    if(!HasAnyFlags(RF_ClassDefaultObject)) WalkerBody->SetPhysMaterialOverride(Sole);

    auto Part=[this](FName Name,const TCHAR* Asset,USceneComponent* Parent)
    {
        auto* Mesh=CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Mesh->SetupAttachment(Parent);
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Asset));
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        return Mesh;
    };
    CrewHatch=Part(TEXT("PressureHatch"),TEXT("/Game/Survey/CrewCabin/CrewHatch"),RootComponent);
    CrewHatch->SetRelativeLocation(FVector(41.,125.,-29.));
    CrewHandle=Part(TEXT("LatchSpindle"),TEXT("/Game/Survey/CrewCabin/CrewHandle"),CrewHatch);
    CrewHandle->SetRelativeLocation(FVector(75.,6.,104.));
}

void ASurveyShip::SetHatch(double Openness)
{
    const double Latch=FMath::SmoothStep(0.,.26,Openness);
    const double Swing=FMath::SmoothStep(.26,1.,Openness);
    CrewHatch->SetRelativeRotation(FQuat(FVector::ZAxisVector,FMath::DegreesToRadians(105.*Swing)));
    CrewHandle->SetRelativeRotation(FQuat(FVector::YAxisVector,FMath::DegreesToRadians(-62.*Latch)));
}

void ASurveyShip::SurveyBoardingFooting()
{
    if(Hardware.PilotAboard())
    {
        if(Hardware.Stair<=.003)
        {
            SurveyedStairFrame.Reset();
            if(BoardingExtension.Risers) {BoardingExtension={};Hardware.SetBoardingExtension(BoardingExtension);}
        }
        return;
    }
    const FTransform Hull=GetActorTransform();
    if(SurveyedStairFrame.IsSet() && SurveyedStairFrame.GetValue().Equals(Hull,.01)) return;
    SurveyedStairFrame=Hull;
    FCrewStairExtension Layout;
    const FVector Top=Hull.TransformPosition(Layout.Top);
    const ESurveyBody Body=SurveySystem::ReferenceAt(Top*.01,GetWorld());
    if(SurveySystem::IsLandable(Body))
    {
        const FVector Up=SurveySystem::LocalCm(Body,Top,GetWorld()).GetSafeNormal();
        const FVector Out=FVector::VectorPlaneProject(Hull.GetUnitAxis(EAxis::Y),Up).GetSafeNormal();
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(BoardingRunout),false,this);
        auto Surface=[&](FVector Probe)
        {
            const FVector Direction=SurveySystem::LocalCm(Body,Probe,GetWorld()).GetSafeNormal();
            FVector Support=SurveySystem::WorldCm(Body,Direction*SurveyTerrain::GroundRadius(Direction,Body),GetWorld());
            FHitResult Hit;
            if(GetWorld()->LineTraceSingleByChannel(Hit,Probe+Up*33.,Probe-Up*405.,ECC_GameTraceChannel1,Query) &&
                !Hit.bStartPenetrating && Hit.ImpactNormal.Dot(Up)>.70 && (Hit.ImpactPoint-Support).Dot(Up)>0.)
                Support=Hit.ImpactPoint;
            return Support;
        };
        const double Gap=(Top-Surface(Top)).Dot(Up);
        if(Gap>38. && Gap<405. && !Out.IsNearlyZero())
        {
            for(int N=2;N<=FCrewStairExtension::MaxRisers;++N)
            {
                const FVector Ground=Surface(Top+Out*(27.5*N));
                const double Drop=(Top-Ground).Dot(Up);
                if(Drop<12.) break;
                if(Drop>23.5*N) continue;
                Layout.Risers=N;
                Layout.Bottom=Hull.InverseTransformPosition(Ground);
                Layout.Up=Hull.InverseTransformVectorNoScale(Up);
                Layout.Outward=Hull.InverseTransformVectorNoScale(Out);
                Layout.Across=FVector::CrossProduct(Layout.Outward,Layout.Up).GetSafeNormal();
                break;
            }
        }
    }
    BoardingExtension=Layout;
    Hardware.SetBoardingExtension(Layout);
    ContactReach=0.;
}

FVector ASurveyShip::HandlePoint(bool bInside) const
{
    return CrewHandle->GetComponentTransform().TransformPosition(FVector(-12.7,bInside?-13.0:3.5,0.));
}

FVector ASurveyShip::HatchContact(bool Inside,FVector Shoulder,double Travel) const
{
    const FTransform Door=CrewHatch->GetComponentTransform();
    const FVector Local=Door.InverseTransformPosition(Shoulder);
    const FVector Handle=HandlePoint(Inside);
    if(Inside)return FMath::Lerp(Handle,Door.TransformPosition(FVector(16.,-13.5,112.)),FMath::SmoothStep(.24,.50,Travel));
    // The free edge is 96.4 cm from the hinge. Roll the glove around that
    // edge before drawing it along the inside of the leaf.
    const double Arc=UE_PI*FMath::SmoothStep(.38,.50,Travel);
    const FVector Rim(96.4+7.*FMath::Sin(Arc),2.2+7.*FMath::Cos(Arc),117.);
    const FVector Inner(FMath::Clamp(Local.X,12.,94.),-2.8,FMath::Clamp(Local.Z,89.,129.));
    const FVector Pad=FMath::Lerp(Rim,Inner,FMath::SmoothStep(.50,.62,Travel));
    return FMath::Lerp(Handle,Door.TransformPosition(Pad),FMath::SmoothStep(.24,.38,Travel));
}

bool ASurveyShip::HasWalker() const
{
    return WalkerBody && WalkerBody->IsSimulatingPhysics();
}

void ASurveyShip::StopWalking()
{
    GatherElapsed=-1.;
    LaunchSpeed=0.;
    JumpReturnTime=0.;
    for(auto& Box:DeckSolids) Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DeckLayout=INDEX_NONE;
    SupportedDeckEye.Reset();
    InstalledDeckPanels.Reset();
    if(!HasWalker()) return;
    WalkerBody->SetSimulatePhysics(false);
    WalkerBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    WalkerBody->AttachToComponent(RootComponent,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    bBootSupported=false;
    if(!ProbeInUse() && !HasLocalDynamics()) DisableContacts();
}

FVector ASurveyShip::Walk(ESurveyBody Body,FVector Eye,FVector Desired,bool Jump,double Dt,FVector& Velocity,double AirDensity,FVector WindMS)
{
    const FVector Local=SurveySystem::LocalCm(Body,Eye,GetWorld());
    const FVector Up=Local.GetSafeNormal();
    const FQuat Rotation=FQuat::FindBetweenNormals(FVector::ZAxisVector,Up);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SuitedFooting),false,this);
    if(DeckLayout!=INDEX_NONE) StopWalking();
    if(HasWalker() && !Eye.Equals(LastWalkerEye,5.)) StopWalking();
    const bool StartingWalker=!HasWalker();
    if(StartingWalker)
    {
        if(!ProbeInUse()) PhysicsOrigin=Eye-SolverAnchor;
        ContactReach=0.;
        FVector Centre=Eye-PhysicsOrigin-Up*EyeFromCentre;
        Centre+=Up*FMath::Max(0.,SurveyTerrain::GroundRadius(Up,Body)+EyeFromSole-Local.Size());
        UpdateContactGeometry(Body,PhysicsOrigin+Centre,140.,true);
        const FVector Safe=ClearWalkerCentre(*GetWorld(),Centre,Rotation,Up,Eye-GetActorLocation(),Query);
        WalkerBody->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
        WalkerBody->SetWorldLocationAndRotation(Safe,Rotation,false,nullptr,ETeleportType::TeleportPhysics);
        WalkerBody->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
        WalkerBody->SetSimulatePhysics(true);
        WalkerBody->SetMassOverrideInKg(NAME_None,128.f,true);
        WalkerBody->SetPhysicsLinearVelocity(Velocity.GetClampedToMaxSize(900.));
        WalkerBody->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        JumpCooldown=0.;
        GatherElapsed=-1.;
        LaunchSpeed=0.;
    }
    FVector Centre=WalkerBody->GetComponentLocation();
    if(FVector::DistSquared(Centre,SolverAnchor)>FMath::Square(60000.) && !ProbeInUse())
    {
        PhysicsOrigin+=Centre-SolverAnchor;
        Centre=SolverAnchor;
        WalkerBody->SetWorldLocation(Centre,false,nullptr,ETeleportType::TeleportPhysics);
        ContactReach=0.;
    }
    if(WalkerBody->GetUpVector().Dot(Up)<.99998)
        WalkerBody->SetWorldRotation(Rotation,false,nullptr,ETeleportType::TeleportPhysics);
    UpdateContactGeometry(Body,PhysicsOrigin+Centre,140.);
    // Chaos contacts are streamed in a local frame. Reconcile a missed contact against
    // the same terrain surface used to build those triangles before publishing a bad pose.
    const FVector PlanetCentre=SurveySystem::StageCentreM(Body,GetWorld())*100.;
    const FVector Radial=PhysicsOrigin+Centre-PlanetCentre;
    const FVector Normal=Radial.GetSafeNormal();
    const double Minimum=SurveyTerrain::GroundRadius(Normal,Body)+HalfHeight;
    if(Radial.Size()<Minimum-16.)
    {
        Centre=PlanetCentre+Normal*(Minimum+.5)-PhysicsOrigin;
        WalkerBody->SetWorldLocation(Centre,false,nullptr,ETeleportType::TeleportPhysics);
        const FVector V=WalkerBody->GetPhysicsLinearVelocity();
        WalkerBody->SetPhysicsLinearVelocity(V-Normal*FMath::Min(0.,V.Dot(Normal)));
    }
    const FVector Foot=Centre-Up*HalfHeight;
    FHitResult Floor;
    const bool OnFloor=GetWorld()->SweepSingleByChannel(Floor,Foot+Up*24.,Foot+Up*8.,FQuat::Identity,
        ECC_GameTraceChannel2,FCollisionShape::MakeSphere(14.f),Query) && Floor.ImpactNormal.Dot(Up)>.64;
    Velocity=WalkerBody->GetPhysicsLinearVelocity();
    JumpCooldown=FMath::Max(0.,JumpCooldown-Dt);
    bBootSupported=OnFloor && JumpCooldown<=0. && Velocity.Dot(Up)<105.;
    const double Gravity=100.*SurveyAtmosphere::GravityAtAltitude(SurveyAtmosphere::GetPlanet(uint8(Body)),
        Local.Size()*.01-SurveySystem::RadiusM(Body));
    if(bBootSupported)JumpReturnTime=0.;
    else if(StartingWalker && JumpReturnTime>0.)LaunchSpeed=SuitedTakeoffCmS;
    FVector Plane=bBootSupported?Floor.ImpactNormal:Up;
    FVector Tangent=FVector::VectorPlaneProject(Desired,Plane).GetSafeNormal()*Desired.Size();
    const FVector Drift=FVector::VectorPlaneProject(Velocity,Plane);
    if(!bBootSupported && GatherElapsed>=0.) {GatherElapsed=-1.;LaunchSpeed=0.;}
    if(bBootSupported && GatherElapsed<0.)
    {
        LaunchSpeed=Jump?SuitedTakeoffCmS:0.;
        if(Jump)
        {
            GatherCarry=Drift;
            // The recorded standing and moving push-offs last 0.40 and 0.32 seconds before toe-off.
            GatherDuration=Drift.Size()>120. ? .32 : .40;
            GatherElapsed=0.;
        }
    }
    FVector Drive=FVector::ZeroVector;
    if(bBootSupported)
    {
        const double Traction=FMath::Clamp(Gravity*(Desired.IsNearlyZero()?2.7:2.2),270.,750.);
        // The last planted step can keep moving or steer under normal traction.
        // Releasing the key during that step carries its measured approach velocity.
        if(GatherElapsed>=0.)
        {
            if(Desired.IsNearlyZero())Tangent=FVector::VectorPlaneProject(GatherCarry,Plane);
            else GatherCarry=Drift;
        }
        Drive=((Tangent-Drift)*6.5).GetClampedToMaxSize(Traction);
        Drive+=FVector::VectorPlaneProject(Up*Gravity,Plane);
        // A capsule meets a square kerb before its toe can land on it. Apply lift only
        // when there is a walkable top and enough room for the suited body above it.
        const FVector Along=Desired.GetSafeNormal();
        FHitResult Riser,Top,Head;
        if(!Along.IsNearlyZero() && GetWorld()->LineTraceSingleByChannel(Riser,Foot+Up*7.,
            Foot+Up*7.+Along*38.,ECC_GameTraceChannel2,Query) && Riser.ImpactNormal.Dot(Up)<.56)
        {
            const FVector Toe=Riser.ImpactPoint+Along*13.;
            if(GetWorld()->LineTraceSingleByChannel(Top,Toe+Up*30.,Toe-Up*2.,ECC_GameTraceChannel2,Query)
                && Top.ImpactNormal.Dot(Up)>.70 && !GetWorld()->SweepSingleByChannel(Head,Centre+Up*3.,Centre+Up*32.,Rotation,
                    ECC_GameTraceChannel2,FCollisionShape::MakeCapsule(27.f,87.f),Query))
            {
                const double Rise=(Top.ImpactPoint-Foot).Dot(Up);
                if(Rise>2. && Rise<=32.) Drive+=Up*FMath::Clamp(28.*(FMath::Sqrt(2.*Gravity*Rise)-Velocity.Dot(Up)),0.,5200.);
            }
        }
    }
    if(GatherElapsed>=0.)
    {
        GatherElapsed+=Dt;
        if(GatherElapsed>=GatherDuration)
        {
            const FVector Push=Up*(LaunchSpeed-Velocity.Dot(Up));
            WalkerBody->AddImpulse(Push,NAME_None,true);
            Velocity+=Push;
            JumpCooldown=.22; bBootSupported=false; GatherElapsed=-1.;
            JumpReturnTime=2.*LaunchSpeed/Gravity;
        }
    }
    if(!bBootSupported)
    {
        // Quadratic drag uses velocity relative to the local air. Convert SI acceleration to cm/s².
        constexpr double SuitDragAreaM2=.78;
        const FVector RelativeMS=Velocity*.01-WindMS;
        Drive=-RelativeMS*(50.*AirDensity*SuitDragAreaM2*RelativeMS.Size()/WalkerBody->GetMass());
        JumpReturnTime=FMath::Max(0.,JumpReturnTime-Dt);
        if(LaunchSpeed>0. && Velocity.Dot(Up)< -1.12*LaunchSpeed)LaunchSpeed=0.;
    }
    WalkerBody->AddForce((Drive-Up*Gravity)*WalkerBody->GetMass());
    LastWalkerEye=PhysicsOrigin+Centre+Up*EyeFromCentre;
    return LastWalkerEye;
}


void ASurveyShip::EndDeckWalk()
{
    if(DeckLayout!=INDEX_NONE) StopWalking();
}

FVector ASurveyShip::WalkDeck(FVector Eye,FVector Desired,double Dt,int32 Layout,const TArray<FTransform>& Surfaces,FVector& Velocity,
    double GravityCmS2,FVector DeckAccelerationCmS2,bool MagneticBoots)
{
    // An accelerating or orbiting deck has its own local inertial solve, in centimetres.
    const FVector Origin=SolverAnchor+FVector(0.,0.,-100000.);
    const bool Repositioned=DeckLayout==INDEX_NONE || !HasWalker() || !LastDeckEye.Equals(Eye,7.);
    if(Repositioned)
    {
        // Keep the installed floor when only the capsule moves on the same deck.
        // Callers supply fresh panels only when changing layout.
        if(DeckLayout==INDEX_NONE) StopWalking();
        WalkerBody->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
        WalkerBody->SetWorldLocationAndRotation(Origin+Eye-FVector::UpVector*EyeFromCentre,FQuat::Identity,false,nullptr,ETeleportType::TeleportPhysics);
        WalkerBody->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
        WalkerBody->SetSimulatePhysics(true);
        WalkerBody->SetMassOverrideInKg(NAME_None,128.f,true);
        WalkerBody->SetPhysicsLinearVelocity(Velocity.GetClampedToMaxSize(480.));
    }
    if(DeckLayout!=Layout)
    {
        DeckLayout=Layout;
        InstalledDeckPanels=Surfaces;
        SupportedDeckEye=NearestDeckSupport(Surfaces,Eye-FVector::UpVector*EyeFromSole);
        for(int I=0;I<Surfaces.Num();++I)
        {
            if(!DeckSolids.IsValidIndex(I))
            {
                auto* Box=NewObject<UBoxComponent>(this);
                AddInstanceComponent(Box);
                Box->SetMobility(EComponentMobility::Movable);
                Box->SetCollisionObjectType(ECC_GameTraceChannel3);
                Box->SetCollisionResponseToAllChannels(ECR_Ignore);
                Box->SetCollisionResponseToChannel(ECC_GameTraceChannel2,ECR_Block);
                Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Box->SetCanEverAffectNavigation(false);
                Box->SetVisibility(false);
                Box->RegisterComponent();
                DeckSolids.Add(Box);
            }
            const FTransform& T=Surfaces[I];
            auto* B=DeckSolids[I].Get();
            B->SetBoxExtent(T.GetScale3D().GetAbs()*50.);
            B->SetWorldLocationAndRotation(Origin+T.GetTranslation(),T.GetRotation(),false,nullptr,ETeleportType::TeleportPhysics);
            B->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        }
        for(int I=Surfaces.Num();I<DeckSolids.Num();++I) DeckSolids[I]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    Velocity=WalkerBody->GetPhysicsLinearVelocity();
    LastDeckEye=WalkerBody->GetComponentLocation()-Origin+FVector::UpVector*EyeFromCentre;
    const FVector Foot=Origin+LastDeckEye-FVector::UpVector*EyeFromSole;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SuitDeckSupport),false);
    Query.AddIgnoredComponent(WalkerBody.Get());
    FHitResult Hit;
    bBootSupported=GetWorld()->LineTraceSingleByChannel(Hit,Foot+FVector::UpVector*12.,
        Foot-FVector::UpVector*20.,ECC_GameTraceChannel2,Query) && Hit.ImpactNormal.Z>.60;
    if(bBootSupported)
        SupportedDeckEye=Hit.ImpactPoint-Origin+FVector::UpVector*EyeFromSole;
    else if(MagneticBoots)
    {
        // A boot can reach an adjacent tread when the centre of the heel crosses a panel joint.
        const auto Contact=NearestDeckSupport(InstalledDeckPanels,Foot-Origin);
        if(Contact.IsSet() && FVector::Dist2D(LastDeckEye,Contact.GetValue())<15. &&
            FMath::Abs(LastDeckEye.Z-Contact.GetValue().Z)<16.)
        {
            SupportedDeckEye=Contact;
            bBootSupported=true;
        }
    }
    if(!bBootSupported && SupportedDeckEye.IsSet() && LastDeckEye.Z<SupportedDeckEye.GetValue().Z-35. && Velocity.Z<=0.)
    {
        LastDeckEye=SupportedDeckEye.GetValue()+FVector::UpVector*.5;
        WalkerBody->SetWorldLocation(Origin+LastDeckEye-FVector::UpVector*EyeFromCentre,false,nullptr,ETeleportType::TeleportPhysics);
        Velocity=FVector::ZeroVector;
        WalkerBody->SetPhysicsLinearVelocity(Velocity);
        bBootSupported=true;
    }
    const double Gap=bBootSupported && SupportedDeckEye.IsSet()?LastDeckEye.Z-SupportedDeckEye.GetValue().Z:100.;
    const double Adhesion=MagneticBoots?160.*(1.-FMath::SmoothStep(2.,16.,Gap)):0.;
    const FVector Gravity=FVector::DownVector*(GravityCmS2+Adhesion)-DeckAccelerationCmS2;
    const FVector Normal=bBootSupported && Hit.ImpactNormal.Z>.60?Hit.ImpactNormal:FVector::UpVector;
    const FVector Target=FVector::VectorPlaneProject(Desired,Normal).GetSafeNormal()*Desired.Size();
    const FVector Along=FVector::VectorPlaneProject(Velocity,Normal);
    FVector Drive=bBootSupported?((Target-Along)*7.5).GetClampedToMaxSize(650.):FVector::ZeroVector;
    // A planted boot pushes along the deck and supports its wearer against downhill gravity.
    if(bBootSupported) Drive-=FVector::VectorPlaneProject(Gravity,Normal);
    WalkerBody->AddForce((Drive+Gravity)*WalkerBody->GetMass());
    return LastDeckEye;
}
