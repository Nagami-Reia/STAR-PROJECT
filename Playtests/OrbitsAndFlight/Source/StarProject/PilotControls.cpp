#include "SurveyMode.h"
#include "SurveyPort.h"
#include "SurveyShip.h"
#include "SurveyDeck.h"
#include "SurveyFlightDynamics.h"
#include "SurveyFieldDistrict.h"
#include "SurveyTerrain.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

double ASurveyPawn::HullClearanceM() const
{
    const FVector Up=SurveySystem::LocalCm(BodyFrame,GetActorLocation(),GetWorld()).GetSafeNormal();
    return Ship->GroundClearanceM(SurfaceClearance(),Up);
}

void ASurveyPawn::TickLocalFlight(APlayerController& PC,double Dt,FVector Position,FVector2D Look)
{
    const double Step=FMath::Clamp(Dt,0.,.12);
    const FVector Before=Position;
    const FVector Up=SurveySystem::LocalCm(BodyFrame,Position,GetWorld()).GetSafeNormal();
    if(PC.WasInputKeyJustPressed(EKeys::Z))
    {
        PilotLog.bAssistOff=!PilotLog.bAssistOff;
        Report(LogText(PilotLog.bAssistOff?TEXT("Flight.Ballistic"):TEXT("Flight.AssistOn")).ToString());
    }
    if(PC.WasInputKeyJustPressed(EKeys::B))
    {
        if(PilotLog.CircuitLeg) {PilotLog.CircuitLeg=0; Report(LogText(TEXT("Circuit.Closed")).ToString());}
        else if(CanStartCircuit())
        {
            // The local survey waits for the practice flight and resumes when it ends.
            const int32 Job=PilotLog.Assignment;
            SelectLocalDestination(2);
            PilotLog.CircuitLeg=1;
            if(Job==int32(BodyFrame)) PilotLog.Assignment=Job;
        }
    }
    const double Clearance=HullClearanceM();
    Ship->Hardware.SurfaceFlight();
    const bool OnGround=(Ship->GearSupported() || Clearance<.13) && FMath::Abs(VerticalSpeed)<1.8;
    if(PC.WasInputKeyJustPressed(EKeys::G)) Ship->Hardware.ToggleGear(OnGround);
    double NormalSpeed=0.;
    const double Impact=Ship->TakeCollisionSpeed(NormalSpeed);
    if(NormalSpeed>1.5) Ship->Airframe.Touchdown(NormalSpeed,SurveyLaunch::Mass(Ship->PropellantKg),Ship->Hardware.Gear);
    if((Impact>=14. || Ship->Airframe.Spar<.035) && !PilotLog.bPropulsionDisabled)
    {
        PilotLog.bPropulsionDisabled=true;
        PilotLog.CircuitLeg=0;
        Report(LogText(TEXT("Flight.PropulsionDisabled")).ToString());
    }
    auto Controls=SurveyFlight::Read(PC,PilotLog,Look,Step,!PilotLog.bPropulsionDisabled);
    Controls.PropulsionEnabled=!PilotLog.bPropulsionDisabled;
    if(!Controls.PropulsionEnabled) { Controls.Throttle=PilotLog.Throttle=0.; Controls.Boost=PilotLog.bBoost=false; }
    const double Sink=-SystemFlight.VelocityMS.Dot(Up);
    const bool Alert=!PilotLog.bPropulsionDisabled && Sink>8. && Clearance<Sink*2.5+Sink*Sink/(2.*16.);
    if(Alert && !bGroundWarning) Report(LogText(TEXT("Flight.CrashWarning")).ToString());
    bGroundWarning=Alert;
    FQuat Hull=Ship->GetActorQuat();
    Ship->Fly(BodyFrame,Position,Hull,SystemFlight.VelocityMS,PilotLog.Spin,Controls,WeatherHere(),OnGround,Step);
    Heading=Hull.GetForwardVector();
    Pitch=FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Heading.Dot(Up),-1.,1.)));
    EngineLoad=FMath::Max(Ship->Hardware.Exhaust,Ship->Hardware.LiftExhaust);
    PilotLog.Spin=Ship->AngularVelocity();
    PilotLog.HullUp=Hull.GetUpVector();
    SystemFlight.PositionM=Position*.01;
    SystemFlight.CabinUp=PilotLog.HullUp;
    VerticalSpeed=SystemFlight.VelocityMS.Dot(Up);
    SetActorLocationAndRotation(Position,Hull);
    Ship->SetActorLocationAndRotation(Position,Hull);
    const bool Landed=(Ship->GearSupported() || Clearance<.12) && FMath::Abs(VerticalSpeed)<2.;
    UpdateCircuit(Before,Position,Landed && !bGearContact);
    if(!Landed)
    {
        LastSinkMS=FMath::Max(0.,-VerticalSpeed);
        LastSideMS=FVector::VectorPlaneProject(SystemFlight.VelocityMS,Up).Size();
    }
    bGearContact=Landed;
    if(SystemFlight.bViewingCityApproach && (Landed || Clearance<14.)) SystemFlight.bViewingCityApproach=false;
    if(SystemFlight.bArrived && FVector::DistSquared(SystemFlight.PositionM,LandingPointM())>FMath::Square(SurveySystem::CruiseClearanceM))
        SystemFlight.bArrived=false;
    ControlPitch=Controls.Stick.Y;
    ControlRoll=Controls.Stick.X;
    ControlPedal=Controls.Stick.Z;
    UpdatePilotView(Step);
}

void ASurveyPawn::ResetLocalView()
{
    if(bLocalChase && Ship && bFlying) Ship->SetChaseView(false);
    bLocalChase=false;
    ViewFov=92.;FreeLook=FVector2D::ZeroVector;bLookingAround=false;
    ControlPitch=ControlRoll=ControlPedal=0.;
    PanelPresses.Reset();PanelPressAge=PanelReach=0.;
    Camera->SetFieldOfView(90.f);
    Camera->SetRelativeLocationAndRotation(FVector::ZeroVector,FRotator::ZeroRotator);
    EngineLoad=0.;
}

void ASurveyPawn::UpdatePilotView(double Dt)
{
    const bool External=PilotLog.bChase;
    const bool Change=bLocalChase!=External;
    if(Change)
    {
        bLocalChase=External;
        Ship->SetChaseView(bLocalChase);
        PanelPresses.Reset();PanelPressAge=PanelReach=0.;
    }
    const FVector P=GetActorLocation();
    const bool InSpace=SystemFlight.InTransfer() || Station.Attached();
    const FVector Up=Station.Attached()?SurveyOrbit::FrameM(Station.PhaseRad,GetWorld()).GetUnitAxis(EAxis::Z):
        InSpace?FVector::UpVector:SurveySystem::LocalCm(BodyFrame,P,GetWorld()).GetSafeNormal();
    const double Speed=Station.Attached()?Station.RelativeMS.Size():SystemFlight.VelocityMS.Size();
    const double GoalFov=bLocalChase?76.+FMath::Clamp(Speed*.055,0.,7.):92.;
    ViewFov=Change?GoalFov:FMath::Lerp(ViewFov,GoalFov,1.-FMath::Exp(-3.*Dt));
    Camera->SetFieldOfView(ViewFov);
    FDeckReading R;
    R.Surface=!InSpace && BodyFrame!=ESurveyBody::DeepSpace;
    const FVector FrameUp=Up.GetSafeNormal(),East=SurveyWeather::EastAt(FrameUp),North=FVector::CrossProduct(FrameUp,East).GetSafeNormal();
    const FVector Fwd=Ship->GetActorForwardVector(),Right=Ship->GetActorRightVector();
    auto Azimuth=[&](FVector V){return FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(V.Dot(East),V.Dot(North)))+360.,360.);};
    R.Speed=Speed;R.Climb=Station.Attached()?Station.RelativeMS.Z:InSpace?SystemFlight.VelocityMS.Dot(FrameUp):VerticalSpeed;
    R.Heading=Azimuth(Fwd);R.Pitch=FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Fwd.Dot(FrameUp),-1.,1.)));
    R.Bank=FMath::RadiansToDegrees(FMath::Atan2(-Right.Dot(FrameUp),Ship->GetActorUpVector().Dot(FrameUp)));
    R.Body=BodyFrame;R.Radial=FrameUp;
    R.CabinKPa=Crew.CabinPa*.001;
    if(R.Surface)
    {
        R.Clearance=HullClearanceM();
        const auto Air=WeatherHere();R.AirKPa=Air.PressurePa*.001;R.AirK=Air.AirK;R.Gravity=Air.GravityMS2;
    }
    const FVector To=SystemFlight.bCoursePlotted?LandingPointM()-P*.01:(SurfaceGuideTarget()-P)*.01;
    R.HasTarget=SystemFlight.bCoursePlotted || (R.Surface && !To.IsNearlyZero());
    if(R.HasTarget){R.RangeKm=To.Size()*.001;R.Bearing=Azimuth(To);}
    R.Main=Ship->Hardware.Exhaust;R.Lift=Ship->Hardware.LiftExhaust;R.Gear=Ship->Hardware.Gear;R.Stair=Ship->Hardware.Stair;
    Ship->Deck->Read(R,Dt);
    Ship->SetPilotControls(InSpace?R.Main:PilotLog.Throttle,ControlPitch,ControlRoll,ControlPedal,Dt);
    if(!bLocalChase)
    {
        // The seat deflects briefly under a measured hull impulse.
        const double Age=GetWorld()->GetTimeSeconds()-Ship->LastImpactTime;
        const double Deflection=Age>=0. && Age<.45 ?
            -FMath::Min(4.,Ship->LastImpactMS*.24)*FMath::Exp(-10.*Age)*FMath::Sin(29.*Age):0.;
        if(auto* PC=Cast<APlayerController>(GetController());PC && bLookingAround && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton))
        {
            const FVector Aim=USurveyDeck::AimFromEye(Camera->GetRelativeLocation(),Camera->GetRelativeRotation().Vector());
            if(Ship->Deck->ButtonContact(Aim).IsSet())PanelPresses.Add(Aim);
        }
        if(!PanelPresses.IsEmpty())
        {
            const FVector Aim=PanelPresses[0];
            if(PanelPressAge==0.)PanelContact=Ship->Deck->ButtonContact(Aim).GetValue();
            const double Previous=PanelPressAge;
            PanelPressAge+=Dt;
            constexpr double Touch=.32,Release=.41,Return=.70;
            PanelReach=FMath::SmoothStep(0.,Touch,PanelPressAge)*(1.-FMath::SmoothStep(Release,Return,PanelPressAge));
            if(Previous<Touch && PanelPressAge>=Touch)Ship->Deck->Use(Aim);
            if(PanelPressAge>=Return){PanelPresses.RemoveAt(0);PanelPressAge=PanelReach=0.;}
        }
        Camera->SetRelativeLocationAndRotation(USurveyDeck::PilotEyeCm()+FVector::UpVector*Deflection,FRotator(-2.+FreeLook.Y,FreeLook.X,0.));
        return;
    }
    const FQuat Orbit=Ship->GetActorQuat()*FRotator(-13.+FreeLook.Y,FreeLook.X,0.).Quaternion();
    const FVector Aim=P+Ship->GetActorUpVector()*48.;
    // The cruise frame can change the reported speed in a single tick.
    // Ease the camera distance with the same response as the field of view.
    const double WantedArm=2500.+FMath::Min(360.,Speed*.8);
    ChaseArmCm=Change?WantedArm:FMath::Lerp(ChaseArmCm,WantedArm,1.-FMath::Exp(-3.*Dt));
    const FVector Desired=Aim-Orbit.GetForwardVector()*ChaseArmCm;
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SurveyChaseCamera),false,this);
    Query.AddIgnoredActor(Ship);
    const bool Blocked=GetWorld()->SweepSingleByChannel(Hit,Aim,Desired,FQuat::Identity,ECC_GameTraceChannel1,
        FCollisionShape::MakeSphere(19.),Query);
    const FVector Eye=Blocked?Hit.Location:Desired;
    Camera->SetWorldLocationAndRotation(Eye,Orbit);
}

bool ASurveyPawn::CanStartCircuit() const
{
    if(!Port || !bFlying || BodyFrame!=ESurveyBody::Meridian || Station.Attached() || SystemFlight.InTransfer()) return false;
    const FVector P=GetActorLocation();
    return bGearContact && SystemFlight.VelocityMS.Size()<3. &&
        FMath::Min(FVector::Dist(P,Port->PadPosition(0)),FVector::Dist(P,Port->PadPosition(1)))<2200.;
}

FVector ASurveyPawn::CircuitTarget() const
{
    if(!Port) return GetActorLocation();
    if(PilotLog.CircuitLeg==3) return Port->PadPosition(1);
    const FVector XY=PilotLog.CircuitLeg==1?FVector(34000.,0.,0.):FVector(41500.,23600.,0.);
    const FVector Radial=Port->GetActorTransform().TransformPosition(XY).GetSafeNormal();
    const double Height=PilotLog.CircuitLeg==1?4900.:6500.;
    return Radial*(SurveyTerrain::GroundRadius(Radial,ESurveyBody::Meridian)+Height);
}

void ASurveyPawn::UpdateCircuit(FVector Before,FVector After,bool Touchdown)
{
    const int Leg=PilotLog.CircuitLeg;
    if(!Leg) return;
    const FVector Target=CircuitTarget();
    if(Leg<3)
    {
        if(FMath::PointDistToSegmentSquared(Target,Before,After)>FMath::Square(3400.)) return;
        ++PilotLog.CircuitLeg;
    }
    else
    {
        if(!Touchdown) return;
        const double Offset=FVector::VectorPlaneProject(After-Target,Target.GetSafeNormal()).Size()*.01;
        if(Offset>12. || LastSinkMS>3. || LastSideMS>4.)
        {
            Report(LogText(TEXT("Circuit.Retry")).ToString());
            return;
        }
        PilotLog.CircuitLeg=0;
        PilotLog.bCircuitFiled=true;
        Report(LogText(TEXT("Circuit.Filed")).ToString());
    }
    if(bCheckpointEnabled) WriteCheckpoint();
}
