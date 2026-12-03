#include "PortFlightOperations.h"
#include "TimerManager.h"
#include "PortCraftPerformance.h"
#include "MeridianLayout.h"
#include "SurveyMode.h"
#include "SurveyShip.h"
#include "SurveyPort.h"
#include "SurveyFieldDistrict.h"
#include "SurveyAtmosphereModel.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

void APortFlightOperations::MoveCrew(FPortFlightLog& F,APlayerController& PC,double Dt)
{
    const auto Down=[&](FKey Key){return PC.IsInputKeyDown(Key);};
    const auto Axis=[&](FKey Positive,FKey Negative){return int(Down(Positive))-int(Down(Negative));};
    float DX=0.,DY=0.;PC.GetInputMouseDelta(DX,DY);
    const FVector BeforeMove=F.PositionM;
    const FQuat BeforeAttitude=FRotator(F.Pitch,F.Yaw,F.Bank).Quaternion();
    const bool Manual=!F.bRouteAssist;
    const FVector Gate=Destinations[F.Leg];
    const auto& Card=FPortCraftPerformance::Get(F.Rig);
    const bool Corridor=F.RouteEdition && F.Contract==EPortContract::Express && F.Leg>0;
    const double MaxSpeed=Corridor?Card.CorridorMS:Card.ApronMS;
    const auto& Body=SurveyAtmosphere::GetPlanet(uint8(F.Body));
    const double Ground=GroundZ(F.PositionM.X,F.PositionM.Y);
    const auto Air=SurveyAtmosphere::Sample(Body,FMath::Max(0.,F.PositionM.Z-Ground));
    FVector Waypoint=F.IsAirCover()?Gate+FAirCover::Course(F.LegSeconds+.8,F.Leg):Gate;
    if(F.IsAirCover() && F.bRouteAssist && F.Leg==0 &&
        F.PositionM.Size2D()<22. && F.PositionM.Z<GroundZ(0.,0.)+75.)
    {
        // Clear the loading court vertically before turning over the surrounding roofs.
        Waypoint=FVector(0.,0.,GroundZ(0.,0.)+85.);
    }
    if(Corridor && Gate.X-F.PositionM.X>690.)
    {
        // Follow the public railway through the basin. Both end relays are on the surveyed track.
        const double X=FMath::Min(Gate.X,F.PositionM.X+640.);
        const double Y=MeridianLayout::RailNorthM(X+3.)-21.+18.2;
        Waypoint=FVector(X,Y,GroundZ(X,Y)+(F.Leg==1?94.:72.));
    }
    if(F.IsFieldWork() && F.bRouteAssist)
    {
        const FVector Across(Gate.X-F.PositionM.X,Gate.Y-F.PositionM.Y,0.);
        if(Across.Size()>85.)
        {
            const double Lead=FMath::Min(Across.Size()-35.,FMath::Clamp(F.VelocityMS.Size()*4.,80.,390.));
            const FVector Along=Across.GetSafeNormal();
            Waypoint=F.PositionM+Along*Lead;
            const FVector Middle=F.PositionM+Along*Lead*.5;
            const double Terrain=FMath::Max3(Ground,GroundZ(Middle.X,Middle.Y),GroundZ(Waypoint.X,Waypoint.Y));
            Waypoint.Z=Terrain+FMath::Clamp(Across.Size()*.18,17.,85.);
            // Cargo leaves the loading court vertically. Its wings need to clear the shelter
            // at the edge of the quay before the service jets turn into the valley.
            if(F.Leg==1 && FVector::Dist2D(F.PositionM,Destinations[0])<63. &&
                F.PositionM.Z<Destinations[0].Z+23.)
                Waypoint=FVector(Destinations[0].X,Destinations[0].Y,Destinations[0].Z+31.);
        }
    }
    if(F.RouteEdition && F.bRouteAssist && F.bGearDown && F.Seconds<15. && F.PositionM.Z-Ground>9.) F.bGearDown=false;
    const double Dir=Axis(EKeys::D,EKeys::A)+Axis(EKeys::Right,EKeys::Left);
    const double Vertical=Axis(EKeys::SpaceBar,EKeys::C);
    if(Manual)
    {
        F.Throttle=FMath::Clamp(F.Throttle+Axis(EKeys::W,EKeys::S)*Dt*.49,0.,1.);
        F.Yaw=FMath::UnwindDegrees(F.Yaw+Dir*Dt*56.+(F.bMouseAim?DX*.18:0.));
        F.Pitch=FMath::Clamp(F.Pitch+Axis(EKeys::Up,EKeys::Down)*Dt*32.+(F.bMouseAim?-DY*.16:0.),-50.,50.);
    }
    for(double Left=Dt;Left>UE_SMALL_NUMBER;)
    {
        const double Step=FMath::Min(Left,1./90.);Left-=Step;
        const FVector To=Waypoint-F.PositionM;
        FVector Wanted;
        if(Manual)
            Wanted=FRotator(F.Pitch,F.Yaw,0.).Vector()*F.Throttle*MaxSpeed+FVector::UpVector*Vertical*14.;
        else
        {
            const double Speed=FMath::Min3(MaxSpeed*.83,To.Size()*.74,FMath::Sqrt(2.*10.*(F.IsAirCover()?To.Size():FVector::Distance(Gate,F.PositionM))));
            Wanted=To.GetSafeNormal()*Speed;
            if(To.Size()>6.)
            {
                const FVector Look=F.IsAirCover() && Waypoint.Size2D()>25.?
                    AirContact(F,F.LegSeconds)-F.PositionM:To;
                const FRotator Aim=Look.Rotation();
                F.Yaw=FMath::FixedTurn(F.Yaw,Aim.Yaw,51.*Step);
                F.Pitch=FMath::FInterpTo(F.Pitch,FMath::Clamp(Aim.Pitch,-37.,37.),Step,2.2);
            }
        }
        if(Down(EKeys::X)) Wanted=FVector::ZeroVector;
        const double OldHeading=F.VelocityMS.IsNearlyZero(1.)?F.Yaw:F.VelocityMS.Rotation().Yaw;
        const double Roll=FMath::Clamp(FMath::FindDeltaAngleDegrees(OldHeading,F.Yaw)*.80,-47.,47.);
        F.Bank=FMath::FInterpTo(F.Bank,Roll,Step,2.4);
        Card.Advance(F.PositionM,F.VelocityMS,Wanted,PortWind,Air.GravityMS2,Air.DensityKgM3,Step,F.FuelKg);
        const double Floor=Ground+(F.bGearDown?1.85:1.2);
        if(F.PositionM.Z<Floor)
        {
            if(F.VelocityMS.Z<-8.) F.Integrity=FMath::Max(0.,F.Integrity-(-F.VelocityMS.Z-8.)*.035);
            F.PositionM.Z=Floor;F.VelocityMS.Z=FMath::Max(0.,F.VelocityMS.Z);
            F.VelocityMS.X*=FMath::Exp(-Step*.8);F.VelocityMS.Y*=FMath::Exp(-Step*.8);
        }
    }
    FQuat After=FRotator(F.Pitch,F.Yaw,F.Bank).Quaternion();
    double Loss=0.;
    if(HullContact(F.Rig,BeforeMove,BeforeAttitude,F.PositionM,After,F.VelocityMS,F.FuelKg,Loss))
    {
        const FRotator Angles=After.Rotator();F.Pitch=Angles.Pitch;F.Yaw=Angles.Yaw;F.Bank=Angles.Roll;
        // The recoverable rub strip takes 14 J per kilogram before the cabin frame shares the load.
        F.HullContactKJ+=Loss;
        if(Loss>.5)++F.HullContactCount;
        const double DissipatedJKg=Loss*1000./Card.MassAt(F.FuelKg);
        F.Integrity=FMath::Max(0.,F.Integrity-FMath::Max(0.,DissipatedJKg-14.)/340.);
    }
    PlayerRig->SetRelativeLocationAndRotation(F.PositionM*100.,After);
    RangeM=FVector::Dist(F.PositionM,Gate);
}

void APortFlightOperations::MoveTraffic(FPortFlightLog& F,double Dt)
{
    const FVector Gate=Destinations[F.Leg],Player=F.PositionM;
    const FQuat Attitude=FRotator(0.,F.Yaw,0.).Quaternion();
    for(int I=0;I<Populated;++I)
    {
        FVector Goal;
        const double Time=F.Seconds,Theta=Time*(.21+.014*I)+I*1.71;
        if(I==0)
        {
            const bool Recovery=F.RouteEdition && F.Contract==EPortContract::Redbank;
            Goal=(Recovery?Destinations[2]:Gate)+FVector(19.+9.*FMath::Sin(Time*.071),Recovery?10.:31.,Recovery?0.:11.);
        }
        else if(I==1) Goal=F.bWingAtRelay?Gate+FVector(-24.,-24.,15.):
            Player+Attitude.RotateVector(FVector(8.,-22.,4.));
        else
        {
            const FVector Centre=F.bReleasedClaim?Gate+FVector(110.,50.,35.):FMath::Lerp(Player,Gate,.68);
            const double Radius=34.+(I%4)*24.;
            Goal=Centre+FVector(FMath::Cos(Theta)*Radius,FMath::Sin(Theta)*Radius,16.+10.*FMath::Sin(Theta*.68));
        }
        auto* Unit=Traffic[I].Get();auto& State=F.NearbyTraffic[I];
        const int Rig=PortFlight::TrafficRig(I);
        const auto& Card=FPortCraftPerformance::Get(Rig);
        const FVector Before=State.PositionM;const FQuat AttitudeBefore=Unit->GetRelativeRotation().Quaternion();
        const double Limit=F.RouteEdition && F.Contract==EPortContract::Express && F.Leg>0?Card.CorridorMS:Card.ApronMS;
        const auto& Body=SurveyAtmosphere::GetPlanet(uint8(F.Body));
        const double Ground=GroundZ(State.PositionM.X,State.PositionM.Y);
        const auto Air=SurveyAtmosphere::Sample(Body,FMath::Max(0.,State.PositionM.Z-Ground));
        const FVector Desired=((Goal-State.PositionM)*1.25).GetClampedToMaxSize(Limit);
        Card.Advance(State.PositionM,State.VelocityMS,Desired,PortWind,Air.GravityMS2,Air.DensityKgM3,Dt,State.FuelKg);
        if(State.PositionM.Z<Ground+3.)
        {State.PositionM.Z=Ground+3.;State.VelocityMS.Z=FMath::Max(0.,State.VelocityMS.Z);}
        FRotator Want=State.VelocityMS.IsNearlyZero(1.)?Unit->GetRelativeRotation():State.VelocityMS.Rotation();
        Want.Pitch=FMath::Clamp(Want.Pitch,-27.,27.);
        Want.Roll=I>1?12.*FMath::Sin(Theta):0.;
        FQuat After=FMath::RInterpTo(Unit->GetRelativeRotation(),Want,Dt,3.).Quaternion();
        double Loss=0.;HullContact(Rig,Before,AttitudeBefore,State.PositionM,After,State.VelocityMS,State.FuelKg,Loss);
        const FRotator Orientation=After.Rotator();
        State.AnglesDeg=FVector(Orientation.Pitch,Orientation.Yaw,Orientation.Roll);
        Unit->SetRelativeLocationAndRotation(State.PositionM*100.,Orientation);
    }
}

double APortFlightOperations::ChaseClearanceCm(const FVector& Anchor,const FVector& Eye) const
{
    const FVector Delta=Eye-Anchor;
    const double Length=Delta.Size();
    if(Length<.01)return Length;
    const FTransform Frame=GetActorTransform();
    const FVector A=Frame.TransformPosition(Anchor),B=Frame.TransformPosition(Eye);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PortFlightChase),true);
    // The player craft and airborne cargo are non-colliding. Include the apron equipment on this actor.
    if(const auto* PC=GetWorld()->GetFirstPlayerController())Query.AddIgnoredActor(PC->GetPawn());
    double Clear=Length;
    for(const auto Channel:{ECC_Camera,ECC_GameTraceChannel1})
    {
        FHitResult Hit;
        if(GetWorld()->SweepSingleByChannel(Hit,A,B,FQuat::Identity,Channel,FCollisionShape::MakeSphere(27.f),Query))
            Clear=FMath::Min(Clear,FMath::Max(0.,double(Hit.Time)*Length-3.));
    }
    return Clear;
}

FVector APortFlightOperations::FindChaseEye(const FVector& Anchor,const FVector& Desired) const
{
    const FVector Boom=Desired-Anchor;
    const double Length=Boom.Size();
    const double Original=ChaseClearanceCm(Anchor,Desired);
    if(Original>=Length-.01 || Length<1.)return Desired;
    double Best=Original;
    FVector Direction=Boom/Length,BestDirection=Direction;
    // Rising first keeps the docks and the flight path on the same side of the screen.
    // Test the actual swept lens at each bearing, including between two obstructions.
    constexpr double Alternatives[][2]={{0.,30.},{28.,20.},{-28.,20.},{0.,55.},{52.,36.},{-52.,36.},{0.,76.}};
    for(const auto& Angles:Alternatives)
    {
        const FRotator From=Direction.Rotation();
        const FVector Try=FRotator(FMath::Min(84.,From.Pitch+Angles[1]),From.Yaw+Angles[0],0.).Vector();
        const double Clear=ChaseClearanceCm(Anchor,Anchor+Try*Length);
        if(Clear>Best+1.){Best=Clear;BestDirection=Try;}
        if(Best>=Length-.01)break;
    }
    return Anchor+BestDirection*Best;
}

void APortFlightOperations::SetView(const FPortFlightLog& F,double Dt)
{
    const FTransform Craft=PlayerRig->GetRelativeTransform();
    const FQuat Level=FRotator(F.Pitch*.62,F.Yaw,F.Bank*.30).Quaternion();
    const bool Outside=F.bChase || F.Rig!=0;
    const FVector Behind=F.IsAirCover() && bWingView?FVector(-1070.,-1690.,380.):
        FVector(F.Rig==2?-2400.:-1580.,0.,F.Rig==2?740.:515.);
    const FVector Anchor=Craft.GetLocation()+FVector::UpVector*84.;
    const FVector Eye=Outside?FindChaseEye(Anchor,Craft.GetLocation()+Level.RotateVector(Behind)):
        Craft.TransformPosition(FVector(144.,0.,96.));
    const double Blend=FirstCamera || !Outside?1.:1.-FMath::Exp(-Dt*6.8);
    FVector Next=FMath::Lerp(PreviousCamera,Eye,Blend);
    if(Outside)
    {
        const FVector Boom=Next-Anchor;
        Next=Anchor+Boom.GetSafeNormal()*ChaseClearanceCm(Anchor,Next);
    }
    const FQuat Look=Outside?FRotationMatrix::MakeFromXZ(Craft.GetLocation()+Level.GetForwardVector()*520.-Next,
        Level.GetUpVector()).ToQuat():Craft.GetRotation()*FRotator(-8.,0.,0.).Quaternion();
    PreviousCamera=Next;PreviousLook=FQuat::Slerp(PreviousLook,Look,Blend).GetNormalized();
    CameraBoomCm=Outside?FVector::Distance(Anchor,Next):0.;
    FirstCamera=false;
    FlightCamera->SetRelativeLocationAndRotation(PreviousCamera,PreviousLook);
    FlightCamera->SetFieldOfView(Outside?77.f:82.f);
}

void APortFlightOperations::Update(ASurveyPawn& P,APlayerController& PC,double Dt)
{
    auto& F=P.PortDuty;
    if(GetWorldTimerManager().IsTimerActive(ReturnTimer))return;
    auto Press=[&](FKey Key){return PC.WasInputKeyJustPressed(Key);};
    Radio->SetVolumeMultiplier(.88f*P.VoiceLevel);
    FlightCamera->PostProcessSettings=P.Camera->PostProcessSettings;
    if(F.Phase==EPortFlightPhase::Dispatch)
    {
        if(Press(EKeys::Escape) || Press(EKeys::F2)){Close(P);return;}
        if(Press(EKeys::One)) F.Contract=PortFlight::LocalContract(F.Body);
        if(Press(EKeys::Two)) F.Contract=EPortContract::Circuit;
        if(Press(EKeys::Three)) F.Contract=EPortContract::GlassTide;
        if(Press(EKeys::Left) || Press(EKeys::Right)) F.Difficulty=(F.Difficulty+(Press(EKeys::Left)?2:1))%3;
        if(F.Contract==EPortContract::Circuit)
        {
            if(Press(EKeys::R)) {F.Rig=(F.Rig+1)%3;F.SupplyLegacyTanks();InstallRig(F.Rig);}
            if(Press(EKeys::T)) F.Traffic=F.Traffic>=16?0:F.Traffic+4;
        }
        else
        {
            const int32 Required=F.Contract==EPortContract::ColdChain?1:F.Contract==EPortContract::ShelfSurvey?2:0;
            if(F.Rig!=Required){F.Rig=Required;F.SupplyLegacyTanks();}
            InstallRig(Required);
        }
        if(Press(EKeys::Enter)) Launch(P,PC,false);
        return;
    }
    if(F.IsAirCover() && !bHolding)AdvanceDepartures(FMath::Clamp(Dt,0.,.25));
    if(F.Phase==EPortFlightPhase::Safe || F.Phase==EPortFlightPhase::Missed)
    {
        if(F.IsAirCover() && F.Phase==EPortFlightPhase::Safe)PaintAir(F,FMath::Clamp(Dt,0.,.25));
        if(Press(EKeys::Enter))
        {
            if(F.Phase==EPortFlightPhase::Missed) Launch(P,PC,true);
            else Close(P);
        }
        else if(Press(EKeys::F2) || Press(EKeys::Escape)) Close(P);
        return;
    }
    if(!F.InFlight()) return;
    if(Press(EKeys::Escape) || Press(EKeys::F2)) bHolding=!bHolding;
    if(bHolding)
    {
        if(Press(EKeys::Enter)) bHolding=false;
        if(Press(EKeys::BackSpace)) {bHolding=false;F.Phase=EPortFlightPhase::Missed;P.WriteCheckpoint();}
        return;
    }
    if(Press(EKeys::F1)) {F.bChase=!F.bChase;bWingView=false;FirstCamera=true;}
    if(F.IsAirCover() && Press(EKeys::Q)){bWingView=!bWingView;FirstCamera=!F.bChase;F.bChase=true;}
    if(Press(EKeys::G)) F.bRouteAssist=!F.bRouteAssist;
    if(Press(EKeys::M)) {F.bMouseAim=!F.bMouseAim;F.bRouteAssist=false;}
    if(Press(EKeys::B)) F.bGearDown=!F.bGearDown;
    if(F.Contract==EPortContract::ColdChain && F.Leg>0 && Press(EKeys::R)) F.Samples.bCooler=!F.Samples.bCooler;
    if(Press(EKeys::Z))
    {
        F.bWingAtRelay=!F.bWingAtRelay;Speak(F.bWingAtRelay?TEXT("WingRelay"):TEXT("WingNear"));
    }
    Dt=FMath::Clamp(Dt,0.,.25);
    PortWind=GetActorTransform().InverseTransformVectorNoScale(P.WeatherHere().Wind);
    MoveCrew(F,PC,Dt);MoveTraffic(F,Dt);
    const bool Inside=RangeM<F.ServiceRange();
    if(Press(EKeys::LeftMouseButton) && F.ReleasePulse(Inside))
    {
        WaveAge=0.;Wave->SetRelativeLocationAndRotation(F.PositionM*100.,FRotator(F.Pitch,F.Yaw,0.));
        Wave->SetVisibility(true);
        if(Inside) Gates[F.Leg]->SetMaterial(0,SignalFinish(TEXT("LinkGreen")));
    }
    WaveAge+=Dt;
    Wave->SetVisibility(WaveAge<1.);
    if(WaveAge<1.)
    {
        const double Size=1.+45.*WaveAge;
        Wave->SetRelativeScale3D(FVector(Size));
    }
    const int OldLeg=F.Leg;
    if(F.IsAirCover())UpdateAirBattle(F,PC,Dt);
    else if(F.IsFieldWork())
    {
        const bool Steady=Inside && F.VelocityMS.Size()<9.;
        const int Choice=Press(EKeys::One)?1:Press(EKeys::Two)?2:0;
        F.AdvanceField(Dt,PC.IsInputKeyDown(EKeys::E),Steady,Choice);
    }
    else F.AdvanceLink(Dt,PC.IsInputKeyDown(EKeys::E),Inside);
    if(F.InFlight() && F.FuelKg<=0. && F.PositionM.Z<=GroundZ(F.PositionM.X,F.PositionM.Y)+2.)
        F.Phase=EPortFlightPhase::Missed;
    if(F.InFlight() && OldLeg!=F.Leg)
    {
        if(P.Port && F.Contract==EPortContract::Express && OldLeg==0 && !P.Port->IsMoving())
            P.Port->RequestTrip(P.Port->CityBound()?1:0);
        BeginLeg(F,true);P.WriteCheckpoint();
    }
    if(ChallengeAfter>0. && GetWorld()->GetTimeSeconds()>ChallengeAfter)
    {ChallengeAfter=-1.;if(!F.bReleasedClaim && F.InFlight()) Speak(TEXT("MeridianChallenge"));}
    Animate(Dt,&F);SetView(F,Dt);
    if(F.Body==ESurveyBody::Ferrum)P.UpdateDustView();
    if(F.IsFieldWork())PoseFieldInstruments(F);
    if(!F.InFlight())
    {
        const bool Safe=F.Phase==EPortFlightPhase::Safe;
        const TCHAR* Call;
        switch(F.Contract)
        {
            case EPortContract::GlassTide:Call=Safe?TEXT("AirWin"):TEXT("AirLoss");break;
            case EPortContract::ColdChain:Call=Safe?TEXT("RimeWin"):TEXT("RimeLoss");break;
            case EPortContract::ShelfSurvey:Call=Safe?TEXT("CinderWin"):TEXT("CinderLoss");break;
            case EPortContract::Express:Call=Safe?TEXT("MeridianWin"):TEXT("MeridianLoss");break;
            case EPortContract::Redbank:Call=Safe?TEXT("FerrumWin"):TEXT("FerrumLoss");break;
            default:Call=Safe?TEXT("PatrolWin"):TEXT("");break;
        }
        Speak(Call);
        if(F.IsFieldWork())PlaceFieldCargo(&F,F.Completed);
        P.WriteCheckpoint();
    }
}

bool ASurveyPawn::UpdatePortDuty(APlayerController& PC,double Dt)
{
    if(!SurveySystem::IsLandable(BodyFrame) || SystemFlight.InTransfer() || Station.Attached() || bRiding)
    {
        if(FlightOps){FlightOps->SetActorHiddenInGame(true);FlightOps->SetActorEnableCollision(false);}
        return false;
    }
    const bool OpenKey=PC.WasInputKeyJustPressed(EKeys::F2);
    const bool Need=OpenKey || PortDuty.DispatchOpen();
    if(!FlightOps || FlightOps->ApronBody()!=BodyFrame || FlightOps->IsHidden())
    {
        FTransform Frame;
        if(BodyFrame==ESurveyBody::Meridian && Port)
            Frame=FTransform(Port->GetActorQuat(),Port->PadPosition(0)+Port->GetActorTransform().TransformVectorNoScale(FVector(300.,-1820.,0.)));
        else if(const auto* District=CurrentDistrict())
            Frame=FTransform(District->GetActorQuat(),District->PadPoint()+District->GetActorTransform().TransformVectorNoScale(FVector(400.,-1850.,0.)));
        else return false;
        if(!Need && FVector::DistSquared(Frame.GetLocation(),GetActorLocation())>FMath::Square(180000.)) return false;
        if(!FlightOps) FlightOps=GetWorld()->SpawnActor<APortFlightOperations>(Frame.GetLocation(),Frame.Rotator());
        if(!FlightOps) return false;
        FlightOps->SetActorHiddenInGame(false);FlightOps->SetApron(Frame,BodyFrame,PortDuty.Completed,
            PortDuty.Contract==EPortContract::ColdChain?&PortDuty.Samples:nullptr);
    }
    if(PortDuty.DispatchOpen())
    {
        if(PC.GetViewTarget()!=FlightOps && !bDutyView) {FlightOps->Open(*this);bDutyView=true;}
        FlightOps->Update(*this,PC,Dt);
        bDutyView=PortDuty.DispatchOpen();
        return true;
    }
    bDutyView=false;
    if(!NavigationPanel.IsValid() && (OpenKey || (!bFlying && Crew.Place==ECrewPlace::Ground &&
        PC.WasInputKeyJustPressed(EKeys::F) && FlightOps->AtTern(GetActorLocation()))))
    {
        if(bFlying && !bGearContact) {Report(TEXT("Set down before taking a port flight."));return true;}
        Ship->StopFlightBody();Ship->StopWalking();FlightOps->Open(*this);bDutyView=true;return true;
    }
    return false;
}
