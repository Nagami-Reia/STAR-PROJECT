#include "SurveyMode.h"
#include "CrewHandContact.h"
#include "SurveyShip.h"
#include "SurveyFlightDynamics.h"
#include "SurveyOrbitalStation.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
FText Label(const TCHAR* Key) { return ASurveyOrbitalStation::Text(Key); }
}

void ASurveyPawn::SelectStationCourse()
{
    if(!bFlying || (Station.bCourse && SystemFlight.bCoursePlotted)) return;
    if(SystemFlight.Drive==ESurveyDrive::Cruise) SystemFlight.Drive=ESurveyDrive::Braking;
    SelectSystemCourse(ESurveyBody::Meridian);
    Station.bCourse=true;
    Station.bDeparting=false;
}

void ASurveyPawn::BeginStationApproach()
{
    Station.Access=EStationAccess::Approach;
    Station.ShipM=SurveyOrbit::StagingM();
    Station.RelativeMS=FVector::ZeroVector;
    Station.ViewYaw=0.;
    Station.ViewPitch=0.;
    Station.ViewRoll=0.;
    PilotLog.Spin=FVector::ZeroVector;
    PilotLog.Throttle=0.;PilotLog.bBoost=false;
    Station.bBraking=false;
    Station.bReadArchive=false;
    Station.bLeftLock=false;
    Station.bDeparting=false;
    SystemFlight.Drive=ESurveyDrive::Local;
    SystemFlight.bViewingCityApproach=false;
    SystemFlight.bArrived=false;
    ApplyReference(ESurveyBody::Meridian);
    ApplyStationPose();
    if(bCheckpointEnabled) WriteCheckpoint();
}

void ASurveyPawn::ApplyStationPose()
{
    const FTransform Frame=SurveyOrbit::FrameM(Station.PhaseRad);
    const FQuat View=Frame.GetRotation()*FRotator(Station.ViewPitch,Station.ViewYaw,
        Station.Access==EStationAccess::Approach?Station.ViewRoll:0.).Quaternion();
    const FVector ShipWorldM=Frame.TransformPosition(Station.ShipM);
    const FVector CameraM=Station.OnFoot()?Frame.TransformPosition(Station.WalkerM):ShipWorldM;
    Ship->SetActorLocationAndRotation(ShipWorldM*100.,Station.Access==EStationAccess::Approach?View:Frame.GetRotation());
    if(Ship->Hardware.PilotAboard()!=bFlying) Ship->SetPilotAboard(bFlying);
    if(Station.Access!=EStationAccess::Approach) Ship->Hardware.Transit(0.,0.);
    SetActorLocationAndRotation(CameraM*100.,View);
    Camera->SetRelativeRotation(FRotator::ZeroRotator);
    Heading=View.GetForwardVector();
    Pitch=Station.ViewPitch;
    SystemFlight.PositionM=ShipWorldM;
    SystemFlight.VelocityMS=SurveyOrbit::VelocityMS(Station.PhaseRad,Station.ShipM)+Frame.TransformVectorNoScale(Station.RelativeMS);
    SystemFlight.CabinUp=View.GetUpVector();
    if(bFlying)
    {
        Ship->SetChaseView(PilotLog.bChase);
        UpdatePilotView(GetWorld()->GetDeltaSeconds());
    }
    else Camera->SetRelativeLocationAndRotation(FVector::ZeroVector,FRotator::ZeroRotator);
    if(StationActor) StationActor->PositionFor(Station,CameraM);
}

void ASurveyPawn::TickStation(APlayerController& PC,double Dt,bool bInput)
{
    if(!StationActor) return;
    if(Station.Access==EStationAccess::Berthed && (!bFlying || (bInput && PC.WasInputKeyJustPressed(EKeys::F))))
    {
        TickBerthedCrew(PC,Dt,bInput);
        return;
    }
    const double Elapsed=FMath::Clamp(Dt,0.,.5);
    const auto PreviousAccess=Station.Access;
    auto Pressed=[&](FKey Key){return bInput && PC.WasInputKeyJustPressed(Key);};
    auto Axis=[&](FKey P,FKey N){return bInput?int(PC.IsInputKeyDown(P))-int(PC.IsInputKeyDown(N)):0;};
    if(bFlying && Pressed(EKeys::Y)) SelectSystemCourse(SurveySystem::NextBody(SystemFlight.bCoursePlotted?SystemFlight.Course:BodyFrame));
    const FVector2D LookInput=bInput?LookDelta(PC,Elapsed):FVector2D::ZeroVector;
    if(bInput && Station.OnFoot())
    {
        Station.ViewYaw=FMath::UnwindDegrees(Station.ViewYaw+LookInput.X);
        Station.ViewPitch=FMath::Clamp(Station.ViewPitch+LookInput.Y,-85.,85.);
    }
    if(Station.Access==EStationAccess::Approach)
    {
        if(Pressed(EKeys::G)) Ship->Hardware.ToggleGear(false);
        FQuat Attitude=FRotator(Station.ViewPitch,Station.ViewYaw,Station.ViewRoll).Quaternion();
        auto Controls=SurveyFlight::Read(PC,PilotLog,LookInput,Elapsed,bInput);
        if(!Controls.Translation.IsNearlyZero() || Controls.Throttle>0.) Station.bBraking=false;
        if(Pressed(EKeys::X)) Station.bBraking=true;
        Controls.Brake|=Station.bBraking;
        const bool Engaged=Pressed(EKeys::J) && SystemFlight.bCoursePlotted && !Station.bCourse;
        if(Engaged || Station.ShipM.SizeSquared()>FMath::Square(2500.))
        {
            ApplyStationPose();
            Station.Access=EStationAccess::Away;
            SystemFlight.Drive=Engaged?ESurveyDrive::Cruise:ESurveyDrive::Coast;
            return;
        }
        for(double Remaining=Elapsed;Remaining>UE_SMALL_NUMBER;)
        {
            const double Step=FMath::Min(1./90.,Remaining);
            const FVector Before=Station.ShipM;
            PilotLog.Spin+=SurveyFlight::AngularAcceleration(Attitude,PilotLog.Spin,Controls,false)*Step;
            const double Rate=PilotLog.Spin.Size();
            if(Rate>UE_SMALL_NUMBER) Attitude=(FQuat(PilotLog.Spin/Rate,Rate*Step)*Attitude).GetNormalized();
            const FVector PreviousVelocity=Station.RelativeMS;
            const auto Forces=SurveyFlight::Loads(Attitude,PreviousVelocity,FVector::ZeroVector,{},Controls,Ship->Hardware.Gear,true,Step);
            Station.RelativeMS+=Forces.Acceleration*Step;
            if(Station.bBraking && Station.RelativeMS.IsNearlyZero(.01))
            { Station.RelativeMS=FVector::ZeroVector;Station.bBraking=false; }
            Station.ShipM+=(PreviousVelocity+Station.RelativeMS)*(.5*Step);
            Ship->Hardware.Transit(Forces.Main,Forces.Lift);
            Station.ShipM=StationActor->MoveShip(Before,Station.ShipM,Attitude,Station.RelativeMS);
            Remaining-=Step;
        }
        const FRotator Facing=Attitude.Rotator();
        Station.ViewYaw=Facing.Yaw;Station.ViewPitch=Facing.Pitch;Station.ViewRoll=Facing.Roll;
        if(Pressed(EKeys::F) && Station.CanCouple())
        {
            Station.Access=EStationAccess::Berthed;
            Station.ShipM=FVector::ZeroVector;
            Station.RelativeMS=FVector::ZeroVector;
            Station.ViewYaw=Station.ViewPitch=Station.ViewRoll=0.;
            PilotLog.Spin=FVector::ZeroVector;PilotLog.Throttle=0.;PilotLog.bBoost=false;
            Station.bBraking=false;
            Station.bDeparting=false;
        }
    }
    else if(Station.Access==EStationAccess::Berthed)
    {
        if(Pressed(EKeys::B))
        {
            Station.Access=EStationAccess::Approach;
            Station.RelativeMS=FVector(-1.4,0.,0.);
            Station.bDeparting=true;
            if(Station.bCourse) SystemFlight.bCoursePlotted=false;
            Station.bCourse=false;
            Report(Label(TEXT("Route.Depart")).ToString());
        }

    }
    else if(Station.Cycling())
    {
        Station.AdvanceCycle(Elapsed);
    }
    else
    {
        const FVector Input(Axis(EKeys::W,EKeys::S),Axis(EKeys::D,EKeys::A),0.);
        const bool Run=bInput && (PC.IsInputKeyDown(EKeys::LeftShift) || PC.IsInputKeyDown(EKeys::RightShift));
        const FVector Desired=FRotator(0.,Station.ViewYaw,0.).RotateVector(Input.GetClampedToMaxSize(1.))*(Run?350.:145.);
        const int32 Layout=10+int32(Station.Access);
        TArray<FTransform> Surfaces;
        if(Ship->DeckLayout!=Layout) StationActor->DeckSurfaces(Surfaces);
        FVector Velocity(DeckVelocity.X,DeckVelocity.Y,0.);
        Station.WalkerM=Ship->WalkDeck(Station.WalkerM*100.,Desired,Elapsed,Layout,Surfaces,Velocity)*.01;
        DeckVelocity=FVector2D(Velocity.X,Velocity.Y);
        if(Station.Access==EStationAccess::Interior && Station.WalkerM.X>10.2) Station.bLeftLock=true;
        const bool ReturnToShip=Station.Access!=EStationAccess::Interior &&
            (Station.WalkerM.X<5.24 || (Pressed(EKeys::F) && Station.UseShipDoor()));
        if(Pressed(EKeys::F) && !ReturnToShip)
        {
            auto ReachStation=[this](FVector LocalM)
            {
                ReachForControl(SurveyOrbit::FrameM(Station.PhaseRad).TransformPosition(LocalM)*100.);
                StationTouchM=LocalM;
            };
            if(Station.AtArchive())
            {
                ReachStation(FVector(20.60,11.63,-.60));
                CrewHandContact::OnTouch(*this,[this]{
                    if(Station.AtArchive() && !NavigationPanel.IsValid()){Station.bReadArchive=true;OpenFieldAtlas(true);}
                });
            }
            else if(Station.AtPanel())
            {
                ReachStation(FVector(8.63,1.99,-.50));
                CrewHandContact::OnTouch(*this,[this]{
                    if(!Station.AtPanel() || Station.Cycling())return;
                    Station.Access=Station.Access==EStationAccess::Interior?EStationAccess::CyclingOut:EStationAccess::CyclingIn;
                    Station.CycleRemaining=SurveyOrbit::CycleSeconds;
                    if(bCheckpointEnabled)WriteCheckpoint();
                });
            }
        }
        else if(ReturnToShip)
        {
            Station.Access=EStationAccess::Berthed;
            Crew.Place=ECrewPlace::Gangway;
            Crew.DeckFeet=Station.WalkerM*100.-FVector::UpVector*175.;
            Crew.bLeaving=false; Crew.Seat=0.;
            Ship->StopWalking();
            if(bCheckpointEnabled) WriteCheckpoint();
            return;
        }
    }
    ApplyStationPose();
    if(PreviousAccess!=Station.Access && bCheckpointEnabled) WriteCheckpoint();
}

FString ASurveyPawn::StationAction() const
{
    switch(Station.Access)
    {
    case EStationAccess::Approach:
        if(!Station.bCourse && SystemFlight.bCoursePlotted)
            return CourseLabel().ToString()+TEXT("    ")+FlightText(TEXT("Hint.Engage")).ToString();
        if(Station.bDeparting && Station.ShipM.Size()>2.) return Label(TEXT("Route.Depart")).ToString();
        if(Station.CanCouple()) return Label(TEXT("Action.Couple")).ToString();
        if(Station.ShipM.Size()<18. && Station.RelativeMS.Size()>.65) return Label(TEXT("Route.Brake")).ToString();
        if(Station.ShipM.Size()<23. && (Station.AlignmentDeg()>7. || FVector2D(Station.ShipM.Y,Station.ShipM.Z).Size()>.70))
            return Label(TEXT("Route.Align")).ToString();
        return Label(TEXT("Route.Approach")).ToString();
    case EStationAccess::Berthed:
        return bFlying?LogText(TEXT("Board.Stand")).ToString()+TEXT("      ")+Label(TEXT("Action.Release")).ToString():CrewHint();
    case EStationAccess::CyclingIn:
    case EStationAccess::CyclingOut:
        return Label(TEXT("Route.Cycling")).ToString();
    case EStationAccess::OuterLock:
    case EStationAccess::ReturnLock:
    {
        const FString In=Label(TEXT("Action.CycleIn")).ToString(),Board=Label(TEXT("Action.Board")).ToString();
        if(Station.UseShipDoor()) return Board;
        if(Station.AtPanel()) return In;
        if(Station.AtShipDoor()) return Board;
        return Label(TEXT("Route.LockPanel")).ToString();
    }
    case EStationAccess::Interior:
        if(Station.AtArchive()) return Label(TEXT("Action.ReadArchive")).ToString();
        if(Station.AtPanel() && (Station.bReadArchive || Station.bLeftLock)) return Label(TEXT("Action.CycleOut")).ToString();
        if(!Station.bReadArchive) return Label(TEXT("Route.Archive")).ToString();
        return Label(TEXT("Route.ReturnLock")).ToString();
    default: return {};
    }
}
