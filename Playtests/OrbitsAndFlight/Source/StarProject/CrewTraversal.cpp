#include "SurveyDeck.h"
#include "SurveyMode.h"
#include "SurveyShip.h"
#include "SurveySuit.h"
#include "SurveyPort.h"
#include "PortFlightOperations.h"
#include "CrewFoley.h"
#include "CrewStairs.h"
#include "CrewCabinDeck.h"
#include "BerthGangway.h"
#include "SurveyOrbitalStation.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyTerrain.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
constexpr double Eye=175.;
using namespace CrewStairs;
FVector OperatorStep(double Hatch) {return FVector(85.,6.,0.)*DoorSidestep(Hatch);}
FVector ClimbCentre(FVector Approach,double Progress,const FCrewStairExtension& Flight)
{
    FVector Centre=BetweenTreads(Progress,Flight)+ApproachOffset(Approach,Progress,Flight);
    if(Flight.Risers || Progress>=.30 || GroundEntry(Approach)!=0.)return Centre;
    // A foot planted behind the bottom tread lengthens the first stride.
    // Carry half that extra span over the trailing leg until it lifts. Bend
    // the knees into the long step and rise over the next two treads.
    const double Extra=FMath::Max(0.,Approach.Y-Tread(0).Y);
    const double Phase=8.*Progress;
    const double Settle=FMath::SmoothStep(0.,1.,Phase);
    Centre.Y+=.5*Extra*Settle*(1.-FMath::SmoothStep(1.,2.10,Phase));
    Centre.Z-=.5*Extra*Settle*(1.-FMath::SmoothStep(1.,2.40,Phase));
    return Centre;
}
const FVector SeatApproach(357.,65.,-29.);
const FVector SeatFeet(398.,0.,-1.);
struct FCabinFixture { FVector Centre,Size; };
// Dimensions of the seat pan, backrest and both equipment cabinets in the authored mesh.
const FCabinFixture PilotFixtures[]={
    {{393.,0.,61.},{51.,55.,14.}},{{380.,0.,93.},{16.,53.,60.}},
    {{435.5,63.5,22.5},{69.,29.,105.}},{{412.5,-63.5,22.5},{115.,29.,105.}}
};
bool InsidePilotFixture(FVector Feet)
{
    for(const FCabinFixture& Part:PilotFixtures)
    {
        const FVector D=(Feet-Part.Centre).GetAbs()-Part.Size*.5;
        if(FMath::Square(FMath::Max(0.,D.X))+FMath::Square(FMath::Max(0.,D.Y))<FMath::Square(28.))
            return true;
    }
    return false;
}
FVector SeatingFeet(FVector Start,double Seat)
{
    // Pass the open rear corner of the console, pivot above the cushion, then lower.
    const FVector Side(FMath::Min(Start.X,SeatApproach.X),SeatApproach.Y,Start.Z);
    const FVector AtSide=FMath::Lerp(Start,Side,FMath::SmoothStep(0.,.34,Seat));
    const FVector AtCushion=FMath::Lerp(AtSide,FVector(385.,55.,Start.Z),FMath::SmoothStep(.28,.68,Seat));
    return FMath::Lerp(AtCushion,SeatFeet,FMath::SmoothStep(.55,1.,Seat));
}
double GravityOnDeck(ESurveyBody Body,FVector WorldCm,const UWorld* World)
{
    const double Altitude=SurveySystem::LocalCm(Body,WorldCm,World).Size()*.01-SurveySystem::RadiusM(Body);
    return 100.*SurveyAtmosphere::GravityAtAltitude(SurveyAtmosphere::GetPlanet(uint8(Body)),Altitude);
}
FVector SurfaceFeetInHull(const FTransform& Hull,ESurveyBody Body,FVector WorldEye,const UWorld* World)
{
    const FVector Up=SurveySystem::LocalCm(Body,WorldEye,World).GetSafeNormal();
    return Hull.InverseTransformPosition(WorldEye-Up*Eye);
}

bool SurfaceMeetsTread(ASurveyShip& Ship,ESurveyBody Body,FVector TreadFeet,FVector& GroundEye)
{
    const FVector Sole=Ship.GetActorTransform().TransformPosition(TreadFeet);
    const FVector FromCentre=SurveySystem::LocalCm(Body,Sole,Ship.GetWorld());
    const FVector Up=FromCentre.GetSafeNormal();
    double Rise=SurveyTerrain::GroundRadius(Up,Body)-FromCentre.Size();
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ExposedCrewTreads),false,&Ship);
    if(Ship.GetWorld()->LineTraceSingleByChannel(Hit,Sole+Up*43.,Sole-Up*5.,ECC_GameTraceChannel1,Query) &&
        !Hit.bStartPenetrating && Hit.ImpactNormal.Dot(Up)>.64)
        Rise=FMath::Max(Rise,(Hit.ImpactPoint-Sole).Dot(Up));
    if(Rise<-.9 || Rise>42.) return false;
    GroundEye=Sole+Up*(Rise+Eye);
    return true;
}
void CabinSurfaces(TArray<FTransform>& Out,bool Closed)
{
    auto Box=[&](FVector Centre,FVector Size)
    {Out.Emplace(FQuat::Identity,Centre,Size*.01);};
    for(const auto& Slab:CrewCabinDeck::Slabs) Box(Slab.Centre,Slab.Size);
    Box(FVector(118.,20.,176.),FVector(412.,190.,8.));
    Box(FVector(-90.,42.,70.),FVector(8.,204.,207.));
    Box(FVector(453.,34.,70.),FVector(8.,184.,207.));
    Box(FVector(180.,-49.,70.),FVector(538.,8.,207.));
    Box(FVector(-25.,124.,70.),FVector(137.,8.,207.));
    Box(FVector(296.,119.,70.),FVector(305.,8.,207.));
    if(Closed) Box(FVector(88.,124.,70.),FVector(89.,8.,205.));
    for(const FCabinFixture& Part:PilotFixtures) Box(Part.Centre,Part.Size);
}

}

void ASurveyPawn::ApplyCrewPosition(FVector Feet,FVector Aim,double Height,double Dt)
{
    const FTransform ShipFrame=Ship->GetActorTransform();
    const FVector Up=ShipFrame.GetUnitAxis(EAxis::Z);
    const FVector Old=GetActorLocation();
    const FVector Soles=ShipFrame.TransformPosition(Feet);
    FVector EyeAxis=Up;
    if(Crew.Place==ECrewPlace::Stairs && Crew.Stair<.20)
        EyeAxis=FMath::Lerp(SurveySystem::LocalCm(BodyFrame,Soles,GetWorld()).GetSafeNormal(),Up,FMath::SmoothStep(0.,.20,Crew.Stair)).GetSafeNormal();
    const FVector P=Soles+EyeAxis*Height;
    const FVector SupportUp=Crew.Place==ECrewPlace::Stairs?StairUp(Crew.Stair,Ship->BoardingExtension,SurveySystem::LocalCm(BodyFrame,Soles,GetWorld()).GetSafeNormal(),Up):Up;
    if(Aim.IsNearlyZero()) Aim=Heading;
    Heading=FVector::VectorPlaneProject(Aim,SupportUp).GetSafeNormal();
    SetActorLocationAndRotation(P,FRotationMatrix::MakeFromZX(SupportUp,Heading).Rotator());
    SystemFlight.PositionM=P*.01;
    SystemFlight.VelocityMS=(P-Old)*(.01/FMath::Max(.001,Dt));
    SystemFlight.CabinUp=SupportUp;
    VerticalSpeed=SystemFlight.VelocityMS.Dot(SupportUp);
}

void ASurveyPawn::SetPilotControl(bool Aboard)
{
    Ship->StopWalking();
    ResetLocalView();
    Crew.Place=Aboard?ECrewPlace::Pilot:ECrewPlace::Cabin;
    bFlying=Aboard;
    bLocateShip=false;
    PilotLog.Spin=FVector::ZeroVector;
    PilotLog.Throttle=0.;
    PilotLog.bBoost=false;
    bGearContact=true;
    SystemFlight.VelocityMS=FVector::ZeroVector;
    JumpSpeed=AcquireTime=0.;
    Ship->SetPilotAboard(Aboard);
    if(Aboard)
    {
        Crew.Seat=1.; Crew.Hatch=0.; Crew.bLeaving=false;
        if(Station.Access==EStationAccess::Berthed) Station.ViewYaw=Station.ViewPitch=Station.ViewRoll=0.;
        Ship->SetHatch(0.);
        Heading=Ship->GetActorForwardVector(); Pitch=0.;
        SetActorTransform(Ship->GetActorTransform());
        Camera->SetRelativeLocationAndRotation(USurveyDeck::PilotEyeCm(),FRotator(-2.,0.,0.));
        SystemFlight.PositionM=GetActorLocation()*.01;
    }
    else
    {
        Crew.Seat=1.; Crew.bLeaving=true;
        Crew.DeckFeet=SeatApproach; DeckVelocity=FVector2D::ZeroVector;
        Heading=Ship->GetActorForwardVector(); Pitch=0.;
        PilotLog.CircuitLeg=0;
    }
    CrewFoley::Play(this,CrewFoley::Harness,.42);
    if(bCheckpointEnabled) WriteCheckpoint();
}

void ASurveyPawn::AdvanceCrewHatch(bool Pressed,bool WithinReach,double Dt)
{
    if(!bOperatingHatch)
    {
        if(!Pressed || !WithinReach) return;
        Crew.bOpening=Crew.Hatch<=.001 || (Crew.Hatch<.999 && Crew.bOpening);
        HatchApproach=0.;
        bOperatingHatch=true;
    }
    HatchApproach+=Dt;
    if(HatchApproach<.18) return;
    const double Before=Crew.Hatch;
    Crew.Hatch=FMath::Clamp(Before+(Crew.bOpening?1.:-1.)*Dt/1.55,0.,1.);
    Ship->SetHatch(Crew.Hatch);
    if((Before<.26)!=(Crew.Hatch<.26)) CrewFoley::Play(this,CrewFoley::Latch,.56);
    if(Crew.Hatch<=0. || Crew.Hatch>=1.)
    {
        if(Crew.Hatch==0.) CrewFoley::Play(this,CrewFoley::Seal,.64);
        bOperatingHatch=false;
    }
}

void ASurveyPawn::BeginHatchView()
{
    HatchViewAge=1.;
    if(!Crew.bShoulder || !Camera || !Ship)return;
    HatchViewStart=Camera->GetComponentTransform().GetRelativeTransform(Ship->GetActorTransform());
    HatchViewFov=Camera->FieldOfView;
    HatchViewAge=0.;
}

bool ASurveyPawn::CrewInput(APlayerController& PC,double Dt)
{
    const bool Pressed=PC.WasInputKeyJustPressed(EKeys::F);
    const FTransform Frame=Ship->GetActorTransform();
    const FVector LocalFacing=Frame.InverseTransformVectorNoScale(Heading).GetSafeNormal2D();
    const int Forward=int(PC.IsInputKeyDown(EKeys::W))-int(PC.IsInputKeyDown(EKeys::S));
    const int Right=int(PC.IsInputKeyDown(EKeys::D))-int(PC.IsInputKeyDown(EKeys::A));
    const FVector Move=(LocalFacing*Forward+FVector::CrossProduct(FVector::UpVector,LocalFacing)*Right).GetClampedToMaxSize(1.);
    if(!bFlying && (Crew.Place==ECrewPlace::Ground || Crew.Place==ECrewPlace::Stairs)) Ship->SurveyBoardingFooting();
    const FCrewStairExtension& Extension=Ship->BoardingExtension;
    if(bFlying)
    {
        Crew.Place=ECrewPlace::Pilot;
        if(!Pressed || !CanLeavePilotSeat()) return false;
        SetPilotControl(false);
    }
    if(Crew.Place==ECrewPlace::Ground)
    {
        if(bRiding) return false;
        const FVector Feet=SurfaceFeetInHull(Frame,BodyFrame,GetActorLocation(),GetWorld());
        const TOptional<double> Entry=ReachableStep(Feet,Extension);
        const bool AtFoot=Ship->Hardware.Stair>=(Extension.Risers?.99:.96) && Entry.IsSet() && (Pressed || StepDirection(Move)>.20);
        const bool AtDoor=OnLanding(Feet) && (Pressed || StepDirection(Move)>.12);
        if(!AtFoot && !AtDoor) return false;
        Ship->StopWalking();
        Crew.DeckFeet=Feet;
        DeckVelocity=FVector2D::ZeroVector;
        Crew.bLeaving=false;
        if(AtFoot && Pressed && !AtDoor) Heading=-Frame.GetUnitAxis(EAxis::Y);
        if(AtDoor && Feet.Y<=145. && Crew.Hatch>=.99)
        {
            Crew.Place=ECrewPlace::Cabin;
            Crew.DeckFeet.Z=Landing.Z;
        }
        else
        {
            Crew.Place=ECrewPlace::Stairs;
            Crew.Stair=AtDoor?1.:Entry.GetValue();
        }
    }
    if(Crew.Place==ECrewPlace::Stairs)
    {
        const double Before=Crew.Stair;
        const double Along=StepDirection(Move);
        const double End=-double(Extension.Risers)/8.;
        const bool AtHandle=Before>.97;
        AdvanceCrewHatch(Pressed,AtHandle,Dt);
        if(!bOperatingHatch && (Ship->Hardware.Stair>=(Extension.Risers?.99:.96) || Along>0.))
            Crew.Stair=Move.IsNearlyZero()?RestOnStairs(Before,Extension,Dt):
                FMath::Clamp(Before+Along*Dt/3.5,End,1.);
        if(FMath::FloorToInt(Before*8.)!=FMath::FloorToInt(Crew.Stair*8.))
            CrewFoley::Play(this,CrewFoley::Deck,.58,1.+.025*FMath::Sin(Crew.Stair*20.));
        const FVector Feet=ClimbCentre(Crew.DeckFeet,Crew.Stair,Extension)+
            OperatorStep(Crew.Hatch)*FMath::SmoothStep(.82,.97,Crew.Stair);
        ApplyCrewPosition(Feet,Heading,Eye-5.*FMath::Sin(UE_PI*FMath::Max(0.,Crew.Stair)),Dt);
        FVector GroundEye;
        const bool StepOntoGround=Along<-.12 && Crew.Stair<.94 && SurfaceMeetsTread(*Ship,BodyFrame,Feet,GroundEye);
        if(Along<-.12 && (StepOntoGround || Crew.Stair<=End || (Before>=.999 && Ship->Hardware.Stair<.96 && !Extension.Risers && !bOperatingHatch)))
        {
            const FVector Sole=Frame.TransformPosition(Feet);
            const FVector RadialUp=SurveySystem::LocalCm(BodyFrame,Sole,GetWorld()).GetSafeNormal();
            if(!StepOntoGround) GroundEye=Sole+RadialUp*Eye;
            SetActorLocation(GroundEye);
            SystemFlight.PositionM=GroundEye*.01;
            Crew.Place=ECrewPlace::Ground;
            Crew.bLeaving=false;
            SystemFlight.VelocityMS=FVector::VectorPlaneProject(Frame.TransformVectorNoScale(Move),RadialUp)*.7;
        }
        else if(Before>=.999 && Along>.12 && Crew.Hatch>=.995)
        {
            BeginHatchView();
            Crew.Place=ECrewPlace::Cabin;
            Crew.DeckFeet=Feet;
            DeckVelocity=FVector2D(Move.X,Move.Y)*65.;
        }
        return true;
    }
    if(Crew.Place!=ECrewPlace::Cabin) return false;

    // Old checkpoints could put a standing capsule inside the chair or a console.
    if(Crew.Seat<=0. && Ship->DeckLayout==INDEX_NONE && InsidePilotFixture(Crew.DeckFeet))
        Crew.DeckFeet=SeatApproach;
    const bool Sit=Pressed && WithinSeat(Crew.DeckFeet) && Crew.Hatch<=.001 && !bOperatingHatch;
    if(Sit && Crew.Seat<=0.)
    {
        Crew.bLeaving=false;
        Ship->EndDeckWalk();
        DeckVelocity=FVector2D::ZeroVector;
    }
    if(Crew.Seat>0. || Sit)
    {
        const double Before=Crew.Seat;
        Crew.Seat=FMath::Clamp(Before+(Crew.bLeaving?-1.:1.)*Dt/1.25,0.,1.);
        const double T=FMath::SmoothStep(0.,1.,Crew.Seat);
        const FVector Foot=SeatingFeet(Crew.DeckFeet,Crew.Seat);
        const FVector ForwardAxis=Frame.GetUnitAxis(EAxis::X),Up=Frame.GetUnitAxis(EAxis::Z);
        const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(Up.Dot(FVector::CrossProduct(Heading,ForwardAxis)),Heading.Dot(ForwardAxis)));
        const FVector Aim=Heading.RotateAngleAxis(FMath::Clamp(Yaw,-175.*Dt,175.*Dt),Up);
        ApplyCrewPosition(Foot,Aim,Eye-35.*T,Dt);
        if(Crew.Seat>=1. && !Crew.bLeaving) SetPilotControl(true);
        return true;
    }
    AdvanceCrewHatch(Pressed,WithinHatch(Crew.DeckFeet),Dt);
    FVector Wish=Move*125.;
    if(bOperatingHatch)
    {
        // Clear the swinging leaf and keep the boots on a reachable side of the latch.
        const FVector Pocket(93.,87.,Crew.DeckFeet.Z);
        Wish=((Pocket-Crew.DeckFeet)*5.).GetClampedToMaxSize(110.);
    }
    const int Layout=Crew.Hatch>.85?2:1;
    TArray<FTransform> Surfaces;
    if(Ship->DeckLayout!=Layout) CabinSurfaces(Surfaces,Layout==1);
    FVector Velocity(DeckVelocity.X,DeckVelocity.Y,0.);
    const bool InOrbit=Station.Access==EStationAccess::Berthed;
    const double Gravity=InOrbit?0.:GravityOnDeck(BodyFrame,GetActorLocation(),GetWorld());
    Crew.DeckFeet=Ship->WalkDeck(Crew.DeckFeet+FVector::UpVector*Eye,Wish,Dt,Layout,Surfaces,Velocity,Gravity,FVector::ZeroVector,InOrbit)-FVector::UpVector*Eye;
    DeckVelocity=FVector2D(Velocity.X,Velocity.Y);
    ApplyCrewPosition(Crew.DeckFeet,Heading,Eye,Dt);
    if(!bOperatingHatch && Crew.Hatch>.98 && OnLanding(Crew.DeckFeet) && Crew.DeckFeet.Y>=162. && Wish.Y>5.)
    {
        Ship->EndDeckWalk();
        if(Station.Access==EStationAccess::Berthed)
        {
            Crew.Place=ECrewPlace::Gangway;
            Crew.DeckFeet=BerthGangway::ShipToStation(Crew.DeckFeet);
            const FVector V=BerthGangway::ShipVectorToStation(FVector(DeckVelocity.X,DeckVelocity.Y,0.));
            DeckVelocity=FVector2D(V.X,V.Y);
        }
        else { BeginHatchView(); Crew.Place=ECrewPlace::Stairs; Crew.Stair=1.; }
        Crew.bLeaving=true;
    }
    return true;
}

bool ASurveyPawn::CanLeavePilotSeat() const
{
    if(Station.Access==EStationAccess::Berthed) return true;
    return Ship->Hardware.Gear>.97 && SystemFlight.VelocityMS.Size()<1.5 &&
        (Ship->GearSupported() || (bGearContact && SurfaceClearance()<255.));
}

FString ASurveyPawn::CrewHint() const
{
    if(!Ship || (Station.Attached() && Station.Access!=EStationAccess::Berthed) || SystemFlight.InTransfer() || bRiding) return {};
    auto Text=[](const TCHAR* Key){return ASurveyPawn::LogText(Key).ToString();};
    if(bOperatingHatch || (Crew.Seat>.001 && Crew.Seat<.999))return {};
    if(bFlying) return CanLeavePilotSeat()?Text(TEXT("Board.Stand")):FString();
    if(Crew.Place==ECrewPlace::Gangway)
        return WithinHatch(BerthGangway::StationToShip(Crew.DeckFeet)) && Crew.Hatch<.995?Text(TEXT("Board.Hatch")):
            Crew.bLeaving?ASurveyOrbitalStation::Text(TEXT("Route.LockPanel")).ToString():Text(TEXT("Board.Cabin"));
    if(Crew.Place==ECrewPlace::Stairs)
        return Text(Crew.Stair>.97?(Crew.Hatch>=.999?TEXT("Board.Close"):TEXT("Board.Hatch")):TEXT("Board.Stairs"));
    if(Crew.Place==ECrewPlace::Cabin)
    {
        if(Crew.Seat>0.) return Text(Crew.bLeaving?TEXT("Board.Stand"):TEXT("Board.Sit"));
        if(WithinHatch(Crew.DeckFeet)) return Text(Crew.Hatch>.001?TEXT("Board.Close"):TEXT("Board.Hatch"));
        if(WithinSeat(Crew.DeckFeet)) return Text(Crew.Hatch>.001?TEXT("Board.Secure"):TEXT("Board.Sit"));
        return Text(Crew.bLeaving?TEXT("Board.Leave"):TEXT("Board.Cabin"));
    }
    if(IsWithinBoardingRange(GetActorLocation()))
    {
        const FTransform Hull=Ship->GetActorTransform();
        const FVector Feet=SurfaceFeetInHull(Hull,BodyFrame,GetActorLocation(),GetWorld());
        if(OnLanding(Feet)) return Text(Crew.Hatch>=.999?TEXT("Board.Close"):TEXT("Board.Hatch"));
        const FVector Up=SurveySystem::LocalCm(BodyFrame,GetActorLocation(),GetWorld()).GetSafeNormal();
        const FCrewStairExtension& Flight=Ship->BoardingExtension;
        if(Ship->Hardware.Stair>=(Flight.Risers?.99:.96) && ReachableStep(Feet,Flight).IsSet()) return Text(TEXT("Board.StepOn"));
        const FVector Entry=Flight.Risers?Flight.Bottom:Tread(0);
        const FVector ToSteps=FVector::VectorPlaneProject(Hull.TransformVectorNoScale(Entry-Feet),Up);
        if(ToSteps.SizeSquared()>FMath::Square(40.) && ToSteps.GetSafeNormal().Dot(Heading)<.25) return {};
        return Text(ReachableStep(Feet,Flight).IsSet() || FVector::DistSquared(Feet,Entry)<FMath::Square(110.)?TEXT("Board.Stairs"):TEXT("Board.Approach"));
    }
    return {};
}


void ASurveyPawn::ReachForControl(TOptional<FVector> Surface)
{
    StationTouchM.Reset();
    bGloveOnDoor=false;
    ActionReachUntil=GetWorld()->GetTimeSeconds()+.48;
    const FVector Shoulder=GetActorLocation()-GetActorUpVector()*32.+GetActorRightVector()*23.;
    bUseSuitPanel=!Surface.IsSet() || FVector::DistSquared(Shoulder,Surface.GetValue())>FMath::Square(68.) ||
        (Surface.GetValue()-Shoulder).Dot(GetActorForwardVector())<-.5;
    ReachPoint=Surface.Get(Shoulder);
}

void ASurveyPawn::UpdateCrewView(double Dt,bool bOnGround)
{
    if(!Suit || !Ship) return;
    const bool InStation=Station.Attached() && Station.OnFoot();
    const bool OnBridge=Crew.Place==ECrewPlace::Gangway && Station.Access==EStationAccess::Berthed;
    const bool Aboard=!InStation && !bRiding && (bFlying || Crew.Place==ECrewPlace::Pilot);
    const bool Stair=!Aboard && !InStation && !bRiding && Crew.Place==ECrewPlace::Stairs;
    const bool Cabin=!Aboard && !InStation && !bRiding && Crew.Place==ECrewPlace::Cabin;
    const bool OutsideView=Aboard?bLocalChase:(Crew.bShoulder && !bRiding);
    const FTransform Hull=Ship->GetActorTransform();
    FVector Up=Aboard || Cabin || Stair || OnBridge?Ship->GetActorUpVector():InStation?
        SurveyOrbit::FrameM(Station.PhaseRad,GetWorld()).GetUnitAxis(EAxis::Z):SurveySystem::LocalCm(BodyFrame,GetActorLocation(),GetWorld()).GetSafeNormal();
    if(Stair) Up=StairUp(Crew.Stair,Ship->BoardingExtension,SurveySystem::LocalCm(BodyFrame,GetActorLocation(),GetWorld()).GetSafeNormal(),Up);
    FVector Forward=Aboard?Ship->GetActorForwardVector():Heading;
    Forward=FVector::VectorPlaneProject(Forward,Up).GetSafeNormal();
    if(Forward.IsNearlyZero()) Forward=GetActorForwardVector();
    const bool Tight=Cabin || OnBridge || bRiding;
    // A reach rotates the torso after locomotion. Feeding that rotation back
    // into the next step used to leave the suit twisted at the cabin boundary.
    const bool ReachingOnStairs=Stair && (bOperatingHatch || (bGloveOnDoor && GloveReach>.005));
    if((Stair && !ReachingOnStairs) || (OutsideView && !Tight && !Aboard && !Stair))
    {
        const FVector Previous=FVector::VectorPlaneProject(Suit->GetForwardVector(),Up).GetSafeNormal();
        if(!Previous.IsNearlyZero())
        {
            const double Speed=InStation?DeckVelocity.Size():SystemFlight.VelocityMS.Size()*100.;
            const double Angle=FMath::RadiansToDegrees(FMath::Atan2(Up.Dot(FVector::CrossProduct(Previous,Forward)),Previous.Dot(Forward)));
            const double MaxTurn=Dt*(Stair?150.:FMath::Clamp(185.+Speed*.38,185.,350.));
            Forward=Previous.RotateAngleAxis(FMath::Clamp(Angle,-MaxTurn,MaxTurn),Up);
        }
    }
    FCrewPose Pose;
    Pose.Dt=Dt; Pose.Grounded=bOnGround || Cabin || Stair || InStation || Aboard;
    Pose.Facing=FRotationMatrix::MakeFromZX(Up,Forward).ToQuat();
    Pose.MetalDeck=Cabin || OnBridge || bRiding || InStation;
    if(Cabin || OnBridge)Pose.CabinDatum=Hull;
    Pose.FirstPerson=!OutsideView; Pose.OnStairs=Stair;
    const double BodyYaw=FMath::RadiansToDegrees(FMath::Atan2(Up.Dot(FVector::CrossProduct(Forward,Heading)),Forward.Dot(Heading)));
    Pose.LookYaw=FMath::Clamp(BodyYaw+(OutsideView?0.:FreeLook.X),-70.,70.);
    Pose.LookPitch=FMath::Clamp((Aboard?0.:Pitch)+(OutsideView?0.:FreeLook.Y),-50.,55.);
    Pose.Seat=Aboard?1.:Cabin?FMath::SmoothStep(0.,1.,Crew.Seat):0.;
    Pose.Velocity=(Aboard || bRiding)?FVector::ZeroVector:SystemFlight.VelocityMS*100.;
    if(!Aboard && !Cabin && !Stair && !InStation && !OnBridge && !bRiding && Crew.Place==ECrewPlace::Ground)
    {
        Pose.JumpGather=Ship->JumpGather();
        Pose.LaunchSpeed=Ship->JumpTakeoffSpeed();
        Pose.DesiredVelocity=DesiredFootVelocity;
    }
    if(bRiding) Pose.Velocity=Port->CarFrame().TransformVectorNoScale(FVector(DeckVelocity.X,DeckVelocity.Y,0.));
    if(InStation || (Station.Access==EStationAccess::Berthed && !bFlying)) Pose.Velocity=SurveyOrbit::FrameM(Station.PhaseRad,GetWorld()).TransformVectorNoScale(FVector(DeckVelocity.X,DeckVelocity.Y,0.));
    Pose.MovingFrame=Station.Attached() || bRiding || Aboard;
    Pose.Feet=GetActorLocation()-Up*(Eye-35.*Pose.Seat);
    const double GripBlend=Aboard?1.:Cabin?FMath::SmoothStep(.38,.99,Crew.Seat):0.;
    if(GripBlend>0.)
    {
        if(Aboard) Pose.Feet=Hull.TransformPosition(SeatFeet);
        for(int32 I=0;I<2;++I)
        {
            Pose.HandTargets[I]=Ship->PilotContact(I);
            Pose.GripFrames[I]=Ship->PilotGripFrame(I);
            Pose.FeetTargets[I]=Ship->PilotContact(I+2);
            Pose.PedalNormals[I]=Ship->PilotPedalNormal(I);
        }
        Pose.Reach=GripBlend;Pose.FootWeight=GripBlend;
        if(Aboard && PanelReach>0.)
            Pose.TouchFlightKey(PanelContact,Hull,PanelReach);
    }
    if(Stair)
    {
        const double SideStep=DoorSidestep(Crew.Hatch)*FMath::SmoothStep(.82,.97,Crew.Stair);
        const FCrewStairExtension& Extension=Ship->BoardingExtension;
        const FVector TreadCentre=ClimbCentre(Crew.DeckFeet,Crew.Stair,Extension);
        const FVector LocalFacing=Hull.InverseTransformVectorNoScale(Forward).GetSafeNormal2D();
        // The torso turns to reach the handle. Keep the supporting sole fixed in the hull frame.
        const FVector FootFacing=Hull.InverseTransformVectorNoScale(Heading).GetSafeNormal2D();
        Pose.Feet=Hull.TransformPosition(TreadCentre+FVector(85.,6.,0.)*SideStep);
        for(int I=0;I<2;++I)
        {
            const FVector Start=BootOnStairs(Crew.Stair,I,FootFacing,Extension);
            const FVector End=BootOnStairs(Crew.Stair,I,-FVector::ForwardVector,Extension)+FVector(85.,6.,0.);
            const double Step=DoorFootTravel(Crew.Hatch,I)*FMath::SmoothStep(.82,.97,Crew.Stair);
            if(Crew.Stair>.80)
                Pose.BootFacing[I]=Hull.TransformVectorNoScale(DoorBootFacing(FootFacing,Step));
            const FVector BootOffset=EntryFootOffset(Crew.DeckFeet,Crew.Stair,I,Extension);
            const FVector Contact=FMath::Lerp(Start,End,Step)+BootOffset+FVector::UpVector*(7.*FMath::Sin(UE_PI*Step));
            Pose.FeetTargets[I]=Hull.TransformPosition(Contact);
        }
        Pose.FollowStairRail(Crew.Stair,TreadCentre,LocalFacing,Extension,Hull);
    }
    const bool Working=bOperatingHatch && (Stair || Cabin || OnBridge);
    const bool Sampling=AcquireTime>0. && !Aboard && !Stair && !Cabin;
    const bool Pressing=GetWorld()->GetTimeSeconds()<ActionReachUntil && !Aboard;
    GloveReach=FMath::FInterpTo(GloveReach,Working || Sampling || Pressing?1.:0.,Dt,12.);
    if(Stair && Working && Crew.bOpening)
        GloveReach=FMath::Min(GloveReach,1.-FMath::SmoothStep(.76,1.,Crew.Hatch));
    if(GloveReach>.005 && !Aboard)
    {
        if(Working || Sampling || Pressing) bGloveOnDoor=Working;
        if(bGloveOnDoor)
        {
            const FVector DoorPoint=Ship->HatchContact(Cabin,Pose.Feet+Up*137.,Crew.Hatch);
            Pose.FaceWorkSurface(DoorPoint,GloveReach);
        }
        const FVector Shoulder=Pose.Feet+Up*145.+Pose.Facing.GetRightVector()*23.;
        if(Working || Sampling || Pressing)
        {
            const FVector Target=Working?Ship->HatchContact(Cabin,Shoulder,Crew.Hatch):Sampling?AcquirePoint.Resolve(GetWorld()):ReachPoint;
            if(Working || Sampling) StationTouchM.Reset();
            if(Working) bUseSuitPanel=false;
            if(Sampling) bUseSuitPanel=FVector::DistSquared(Target,Shoulder)>FMath::Square(68.);
            LastGloveContact=Target;
        }
        if(InStation && StationTouchM.IsSet())
            LastGloveContact=SurveyOrbit::FrameM(Station.PhaseRad,GetWorld()).TransformPosition(StationTouchM.GetValue())*100.;
        Pose.HandTargets[1]=LastGloveContact;
        Pose.SuitControl=bUseSuitPanel;
        Pose.Pointing=bUseSuitPanel || (Pressing && !Working)?GloveReach:0.;
        Pose.Reach=FMath::Max(Pose.Reach,GloveReach);
        Pose.HandWeight[1]=GloveReach/FMath::Max(.001,Pose.Reach);
    }
    Suit->SetVisibility(true);
    if(Aboard)
    {
        Suit->Pose(Pose);
        if(!bLocalChase && PanelReach>0.)
        {
            const FVector RestCamera=Camera->GetRelativeLocation(),LeaningEye=RestCamera+Suit->SeatedEyeMotion();
            const FQuat Fixation=FQuat::FindBetweenNormals((PanelContact-RestCamera).GetSafeNormal(),(PanelContact-LeaningEye).GetSafeNormal());
            Camera->SetRelativeLocationAndRotation(LeaningEye,Fixation*Camera->GetRelativeRotation().Quaternion());
        }
        return;
    }
    const FVector P=GetActorLocation();
    const FQuat Basis=FRotationMatrix::MakeFromZX(Up,FVector::VectorPlaneProject(Heading,Up).GetSafeNormal()).ToQuat();
    FQuat View=Basis*FRotator(FMath::Clamp(Pitch+FreeLook.Y,-85.,85.),FreeLook.X,0.).Quaternion();
    auto SeatEye=[&](FVector& Lens,FQuat& Orientation)
    {
        if(!Cabin || Crew.Seat<=0.)return;
        const double Weight=FMath::SmoothStep(0.,1.,Crew.Seat);
        Lens=FMath::Lerp(Lens,Hull.TransformPosition(USurveyDeck::PilotEyeCm()),Weight);
        Orientation=FQuat::Slerp(Orientation,Hull.GetRotation()*FRotator(-2.,0.,0.).Quaternion(),Weight);
    };
    if(!OutsideView)
    {
        HatchViewAge=1.;
        if(GloveReach>.025 && Working && !bLookingAround)
        {
            const FVector Touch=Ship->HatchContact(Cabin,P-Up*35.,Crew.Hatch);
            const FQuat Gaze=FRotationMatrix::MakeFromXZ((Touch-P).GetSafeNormal(),Up).ToQuat();
            const double Travel=Crew.bOpening?Crew.Hatch:1.-Crew.Hatch;
            View=FQuat::Slerp(View,Gaze,HandleGaze(GloveReach,HatchApproach,Travel));
        }
        Suit->Pose(Pose);
        if(bRiding)
            View=Basis*FRotator(FMath::Clamp(Pitch+FreeLook.Y,-78.,78.),FMath::Clamp(FreeLook.X,-80.,80.),0.).Quaternion();
        bCameraAtEyes=false;
        FVector Lens=P+Forward*8.;
        if(!bRiding)Lens+=Suit->WalkingEyeForward()+Up*Suit->WalkingEyeOffset();
        if(Stair)Lens=P+LandingEyeOffset(Lens-P,Crew.Stair,Crew.Hatch);
        SeatEye(Lens,View);
        Camera->SetWorldLocationAndRotation(Lens,View);
        Camera->SetFieldOfView(90.f);
        return;
    }
    // Keep the lens outside the open doorway while the operator steps around the
    // swinging hatch. Following the sidestep with the boom drives its pivot into the jamb.
    const FVector Sidestep=Stair?Hull.TransformVectorNoScale(OperatorStep(Crew.Hatch))*
        FMath::SmoothStep(.82,.97,Crew.Stair):FVector::ZeroVector;
    const FVector Shoulder=P-Up*(Tight?31.:43.)-Sidestep;
    double Boom=Tight?107.:340.;
    double AimHeight=Tight?20.:Stair?24.:-24.;
    if(Stair)
        Boom=FMath::Lerp(190.,227.,FMath::SmoothStep(0.,.45,Crew.Stair));
    else if(!Tight && Ship->Hardware.Stair>.96)
    {
        // Frame the narrow approach before the lens reaches the rail, from either side.
        const auto& Flight=Ship->BoardingExtension;
        const FVector Entry=Flight.Risers?Flight.Bottom:Tread(0);
        const double Distance=FVector::Dist(Hull.InverseTransformPosition(P-Up*Eye),Entry);
        const double Away=FMath::SmoothStep(130.,310.,Distance);
        Boom=FMath::Lerp(190.,Boom,Away);
        AimHeight=FMath::Lerp(24.,AimHeight,Away);
    }
    View=Basis*FRotator(FMath::Clamp(Pitch+FreeLook.Y-9.,-83.,80.),FreeLook.X,0.).Quaternion();
    FVector Arm=-View.GetForwardVector()*Boom;
    if(Stair)Arm=Hull.TransformVectorNoScale(LandingBoom(Hull.InverseTransformVectorNoScale(Arm),Crew.Stair));
    const FVector Wanted=Shoulder+Arm;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SuitShoulderView),false,this);
    double ClearFraction=!Tight && !Stair && FlightOps?FlightOps->ApronCameraClearance(Shoulder,Wanted):1.;
    auto SweepBoom=[&](FVector Offset,ECollisionChannel Channel)
    {
        FHitResult Hit;
        if(GetWorld()->SweepSingleByChannel(Hit,Shoulder+Offset,Wanted+Offset,FQuat::Identity,Channel,
            FCollisionShape::MakeSphere(15.f),Query))
            ClearFraction=FMath::Min(ClearFraction,double(Hit.Time));
    };
    SweepBoom(FVector::ZeroVector,ECC_GameTraceChannel1);
    SweepBoom(FVector::ZeroVector,ECC_Camera);
    // At shoulder height the ray can pass over a counter even as the camera crosses behind it.
    if(!Stair && !Tight) SweepBoom(-Up*59.,ECC_GameTraceChannel1);
    if(Stair)
    {
        auto ClipRail=[&](FVector A,FVector B)
        {
            FVector RayPoint,RailPoint;
            FMath::SegmentDistToSegmentSafe(Shoulder,Wanted,Hull.TransformPosition(A),Hull.TransformPosition(B),RayPoint,RailPoint);
            constexpr double Radius=24.;
            const double Gap=FVector::DistSquared(RayPoint,RailPoint);
            if(Gap<Radius*Radius)
                ClearFraction=FMath::Min(ClearFraction,FMath::Max(0.,(FVector::Dist(Shoulder,RayPoint)-FMath::Sqrt(Radius*Radius-Gap))/Boom));
        };
        const FVector End=CrewStairs::RailCentre(413.);
        ClipRail(CrewStairs::RailCentre(235.),End);
        const auto& Extension=Ship->BoardingExtension;
        if(Extension.Risers){ClipRail(End,Extension.Rail(0));ClipRail(Extension.Rail(0),Extension.Rail(Extension.Risers));}
    }
    FVector Position=FMath::Lerp(Shoulder,Wanted,ClearFraction);
    if(Crew.Place==ECrewPlace::Ground && Ship->Hardware.Stair>.96)
        Position=Hull.TransformPosition(ClearApronRail(Hull.InverseTransformPosition(Position)));
    if(Cabin)
    {
        const FVector Start=Hull.InverseTransformPosition(Shoulder),End=Hull.InverseTransformPosition(Position);
        TArray<FTransform> Walls;
        CabinSurfaces(Walls,Crew.Hatch<.85);
        double Fraction=1.;
        for(const FTransform& Wall:Walls)
        {
            const FVector Half=Wall.GetScale3D()*50.;
            const FBox Box(Wall.GetLocation()-Half,Wall.GetLocation()+Half);
            FVector Point,Normal;
            float Time;
            if(FMath::LineExtentBoxIntersection(Box,Start,End,FVector(8.),Point,Normal,Time))
                Fraction=FMath::Min(Fraction,double(Time));
        }
        Position=FMath::Lerp(Shoulder,Position,Fraction);
    }
    const double MinBoom=bCameraAtEyes?143.:109.;
    bCameraAtEyes=FVector::DistSquared(Shoulder,Position)<FMath::Square(MinBoom);
    if(bCameraAtEyes)
    {
        Pose.FirstPerson=true;
        Position=P+Forward*8.;
        View=Basis*FRotator(FMath::Clamp(Pitch+FreeLook.Y,-80.,80.),FMath::Clamp(FreeLook.X,-80.,80.),0.).Quaternion();
    }
    else
        View=FRotationMatrix::MakeFromXZ((Shoulder+Sidestep*.55+Up*AimHeight-Position).GetSafeNormal(),View.GetUpVector()).ToQuat();
    double Fov=bCameraAtEyes?90.:78.;
    constexpr double PassageSeconds=.48;
    if(HatchViewAge<PassageSeconds && (Cabin || Stair))
    {
        // Carry the outside camera over the shoulder into the helmet. Both ends
        // travel with the hull, including during an origin change.
        HatchViewAge+=Dt;
        const double Blend=FMath::SmoothStep(0.,PassageSeconds,HatchViewAge);
        const FTransform From=HatchViewStart*Hull;
        Position=FMath::Lerp(From.GetLocation(),Position,Blend);
        const double Outside=FMath::SmoothStep(131.,184.,Hull.InverseTransformPosition(Position).Y);
        const double Arc=FMath::Sin(UE_PI*Blend)*Outside;
        Position+=Hull.TransformVectorNoScale(FVector(28.,0.,45.))*Arc;
        View=FQuat::Slerp(From.GetRotation(),View,Blend);
        Fov=FMath::Lerp(HatchViewFov,Fov,Blend);
        Pose.FirstPerson=FVector::DistSquared(P,Position)<FMath::Square(39.);
    }
    Suit->Pose(Pose);
    SeatEye(Position,View);
    Camera->SetWorldLocationAndRotation(Position,View);
    Camera->SetFieldOfView(float(Fov));
}

bool ASurveyPawn::RideExpress(APlayerController& PC,double Dt)
{
    const FTransform Frame=Port->CarFrame();
    const FVector Local=Frame.InverseTransformPosition(GetActorLocation())-FVector::UpVector*Eye;
    const bool Press=PC.WasInputKeyJustPressed(EKeys::F) || PC.WasInputKeyJustPressed(EKeys::T);
    const int Stop=Port->NearbyStation(GetActorLocation());
    if(!bRiding && TrainStep<0.)
    {
        if(!Press || Port->IsMoving() || Stop==INDEX_NONE) return false;
        if(Stop!=int(Port->CityBound())) {Port->RequestTrip(Stop); return false;}
        if(!Port->AtCarDoor(GetActorLocation())) return false;
        Ship->StopWalking();
        TrainStepFrom=Local;
        TrainStep=0.;
        DeckVelocity=FVector2D::ZeroVector;
    }
    if(TrainStep>=0.)
    {
        TrainStep=FMath::Min(1.,TrainStep+Dt/.64);
        const double T=FMath::SmoothStep(0.,1.,TrainStep);
        Crew.DeckFeet=FMath::Lerp(TrainStepFrom,FVector(TrainStepFrom.X,FMath::Min(150.,TrainStepFrom.Y),129.),T);
        const FVector Up=Frame.GetUnitAxis(EAxis::Z);
        const FVector EyePosition=Frame.TransformPosition(Crew.DeckFeet+FVector(0.,0.,Eye+2.*FMath::Sin(UE_PI*T)));
        SystemFlight.VelocityMS=(EyePosition-GetActorLocation())*(.01/FMath::Max(.001,Dt));
        SetActorLocationAndRotation(EyePosition,FRotationMatrix::MakeFromZX(Up,Heading).Rotator());
        SystemFlight.PositionM=EyePosition*.01;
        SystemFlight.CabinUp=Up;
        if(TrainStep>=1.)
        {
            TrainStep=-1.;
            if(Stop!=INDEX_NONE) bRiding=Port->RequestTrip(Stop);
        }
        return true;
    }
    if(PC.WasInputKeyJustPressed(EKeys::Enter) && Port->IsMoving())
    {
        AdvanceSurveyClock((1.-Port->TripProgress())*ASurveyPort::TripSeconds);
        Port->ArriveAtPlatform();
    }
    const FVector Along=Frame.InverseTransformVectorNoScale(Heading).GetSafeNormal2D();
    const int Forward=int(PC.IsInputKeyDown(EKeys::W))-int(PC.IsInputKeyDown(EKeys::S));
    const int Side=int(PC.IsInputKeyDown(EKeys::D))-int(PC.IsInputKeyDown(EKeys::A));
    const FVector Desired=(Along*Forward+FVector::CrossProduct(FVector::UpVector,Along)*Side).GetClampedToMaxSize(1.)*175.;
    const int Layout=Port->IsMoving()?30:31;
    TArray<FTransform> Parts;
    if(Ship->DeckLayout!=Layout)
    {
        auto Box=[&](FVector P,FVector Size){Parts.Emplace(FQuat::Identity,P,Size*.01);};
        Box(FVector(0.,0.,124.),FVector(1700.,378.,10.));
        Box(FVector(0.,-158.,245.),FVector(1710.,7.,230.));
        for(double End:{-1.,1.})
        {
            Box(FVector(End*850.,0.,245.),FVector(12.,320.,230.));
            Box(FVector(End*479.,158.,245.),FVector(742.,7.,230.));
            Box(FVector(End*460.,-108.,150.),FVector(620.,62.,62.));
            Box(FVector(End*460.,108.,150.),FVector(620.,62.,62.));
        }
        if(Port->IsMoving()) Box(FVector(0.,187.,247.),FVector(214.,6.,230.));
        else
        {
            // Carry the foot capsule across the sill onto the stationary upper tread.
            const FVector A(0.,155.,129.),B(0.,211.,148.5);
            const FQuat FrameY=FRotationMatrix::MakeFromYZ((B-A).GetSafeNormal(),FVector::UpVector).ToQuat();
            Parts.Emplace(FrameY,(A+B)*.5-FrameY.GetUpVector()*2.,FVector(1.82,(B-A).Size()*.01,.04));
            Box(FVector(0.,221.,146.5),FVector(182.,22.,4.));
        }
    }
    FVector Velocity(DeckVelocity.X,DeckVelocity.Y,0.);
    const double Gravity=GravityOnDeck(BodyFrame,GetActorLocation(),GetWorld());
    Crew.DeckFeet=Ship->WalkDeck(Crew.DeckFeet+FVector::UpVector*Eye,Desired,Dt,Layout,Parts,Velocity,
        Gravity,Port->PassengerAccelerationCmS2(Gravity))-FVector::UpVector*Eye;
    DeckVelocity=FVector2D(Velocity.X,Velocity.Y);
    const FVector P=Port->CarFrame().TransformPosition(Crew.DeckFeet+FVector::UpVector*Eye);
    const FVector Up=Port->CarFrame().GetUnitAxis(EAxis::Z);
    Heading=FVector::VectorPlaneProject(Heading,Up).GetSafeNormal();
    SetActorLocationAndRotation(P,FRotationMatrix::MakeFromZX(Up,Heading).Rotator());
    SystemFlight.PositionM=P*.01; SystemFlight.VelocityMS=Port->CarFrame().TransformVectorNoScale(Velocity)*.01;
    SystemFlight.CabinUp=Up;
    if(!Port->IsMoving() && Crew.DeckFeet.Y>218. && Desired.Y>5.)
    {
        Ship->EndDeckWalk(); bRiding=false;
    }
    return true;
}

void ASurveyPawn::TickBerthedCrew(APlayerController& PC,double Dt,bool bInput)
{
    const FTransform Orbit=SurveyOrbit::FrameM(Station.PhaseRad,GetWorld());
    const FTransform Hull=Station.ShipPoseM();
    Ship->SetActorLocationAndRotation(Orbit.TransformPosition(Hull.GetLocation())*100.,Orbit.GetRotation()*Hull.GetRotation());
    if(bFlying) Station.ViewYaw=SurveyOrbit::BerthYawDeg;
    const double Step=FMath::Clamp(Dt,0.,.10);
    if(bInput && !bFlying)
    {
        const FVector2D Mouse=LookDelta(PC,Step);
        Station.ViewYaw=FMath::UnwindDegrees(Station.ViewYaw+Mouse.X);
        Station.ViewPitch=FMath::Clamp(Station.ViewPitch+Mouse.Y,-85.,85.);
    }
    Pitch=Station.ViewPitch;
    Heading=Orbit.TransformVectorNoScale(FRotator(0.,Station.ViewYaw,0.).Vector());
    if(Crew.Place!=ECrewPlace::Gangway)
    {
        if(!bInput)
        {
            if(bFlying) ApplyStationPose();
            else ApplyCrewPosition(SeatingFeet(Crew.DeckFeet,Crew.Seat),Heading,
                Eye-35.*FMath::SmoothStep(0.,1.,Crew.Seat),Step);
        }
        else if(!CrewInput(PC,Step) && bFlying) ApplyStationPose();
        return;
    }
    const bool Pressed=bInput && PC.WasInputKeyJustPressed(EKeys::F);
    const FVector Local=Orbit.InverseTransformVectorNoScale(Heading).GetSafeNormal2D();
    const int Fore=bInput?int(PC.IsInputKeyDown(EKeys::W))-int(PC.IsInputKeyDown(EKeys::S)):0;
    const int Side=bInput?int(PC.IsInputKeyDown(EKeys::D))-int(PC.IsInputKeyDown(EKeys::A)):0;
    const FVector HullFeet=BerthGangway::StationToShip(Crew.DeckFeet);
    const bool Reachable=WithinHatch(HullFeet) || FVector::Dist2D(Crew.DeckFeet,BerthGangway::HatchPocket())<60.;
    AdvanceCrewHatch(Pressed,Reachable,Step);
    FVector Wish=(Local*Fore+FVector::CrossProduct(FVector::UpVector,Local)*Side).GetClampedToMaxSize(1.)*153.;
    if(bOperatingHatch) Wish=((BerthGangway::HatchPocket()-Crew.DeckFeet)*4.).GetClampedToMaxSize(115.);
    const int Layout=Crew.Hatch>.90?40:41;
    TArray<FTransform> Geometry;
    if(Ship->DeckLayout!=Layout)
    {
        BerthGangway::ContactSurfaces(Geometry,Layout==40);
        StationActor->DeckSurfaces(Geometry);
        TArray<FTransform> CabinGeometry;
        CabinSurfaces(CabinGeometry,Layout==41);
        for(const FTransform& Part:CabinGeometry) Geometry.Add(BerthGangway::ShipToStation(Part));
    }
    FVector Velocity(DeckVelocity.X,DeckVelocity.Y,0.);
    const FVector Old=Crew.DeckFeet;
    Crew.DeckFeet=Ship->WalkDeck(Old+FVector::UpVector*Eye,Wish,Step,Layout,Geometry,Velocity,0.,FVector::ZeroVector,true)-FVector::UpVector*Eye;
    DeckVelocity=FVector2D(Velocity.X,Velocity.Y);
    const FVector FeetInCabin=BerthGangway::StationToShip(Crew.DeckFeet);
    ApplyCrewPosition(FeetInCabin,Heading,Eye,Step);
    if(FeetInCabin.Y<143. && OnLanding(FeetInCabin) && Wish.X<0. && Crew.Hatch>.99)
    {
        Crew.DeckFeet=FeetInCabin;
        const FVector V=BerthGangway::StationVectorToShip(Velocity);
        DeckVelocity=FVector2D(V.X,V.Y);
        Crew.Place=ECrewPlace::Cabin; Crew.bLeaving=false; bOperatingHatch=false;
        Ship->EndDeckWalk();
    }
    if(Crew.Place==ECrewPlace::Gangway && Crew.DeckFeet.X>BerthGangway::LockEntryX && Wish.X>0.)
    {
        Station.Access=EStationAccess::OuterLock;
        Station.WalkerM=(Crew.DeckFeet+FVector::UpVector*Eye)*.01;
        Crew.Place=ECrewPlace::Ground; Station.bLeftLock=false;
        Ship->EndDeckWalk();
    }
}
