#include "SurveyMode.h"
#include "SurveyScene.h"
#include "SurveyCruise.h"
#include "SurveyShip.h"
#include "SurveyFieldDistrict.h"
#include "SurveyOrbitalStation.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyFlightDynamics.h"
#include "SurveyPort.h"
#include "SurveyTerrain.h"
#include "SurveyWorld.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

namespace
{
FVector Perpendicular(const FVector& Preferred, const FVector& Normal)
{
    FVector Direction = FVector::VectorPlaneProject(Preferred, Normal).GetSafeNormal();
    if (Direction.IsNearlyZero())
    {
        FVector Spare;
        Normal.FindBestAxisVectors(Direction, Spare);
    }
    return Direction;
}
}

FText ASurveyPawn::FlightText(FName Key)
{
    return FText::FromStringTable(TEXT("SystemFlight"), Key.ToString());
}

FText ASurveyPawn::PlanetText(FName Key)
{
    return FText::FromStringTable(TEXT("PlanetSurvey"),Key.ToString());
}

FText ASurveyPawn::CourseLabel() const
{
    if (Station.bCourse) return ASurveyOrbitalStation::Text(TEXT("Station.Name"));
    if (Marks.IsValidIndex(SystemFlight.CourseMark))
    {
        const FString& Name=Marks[SystemFlight.CourseMark].Name;
        if(BodyFrame==SystemFlight.Course) return FText::FromString(Name);
        return FText::FromString(FString::Printf(TEXT("%s (%s)"),*Name,SurveyAtmosphere::GetPlanet(uint8(SystemFlight.Course)).Name));
    }
    if(SystemFlight.Course!=ESurveyBody::Meridian && SurveySystem::IsLandable(SystemFlight.Course))
    {
        FFormatNamedArguments Place;
        Place.Add(TEXT("city"),ASurveyFieldDistrict::Copy(SystemFlight.Course,TEXT("City")));
        Place.Add(TEXT("body"),FText::FromString(SurveyAtmosphere::GetPlanet(uint8(SystemFlight.Course)).Name));
        return FText::Format(ASurveyFieldDistrict::Text(TEXT("Nav.CityPad")),Place);
    }
    return FlightText(TEXT("Target.Meridian"));
}

ESurveyBody ASurveyPawn::CoordinateBody() const
{
    if (bFlying && (SystemFlight.bCoursePlotted || BodyFrame==ESurveyBody::DeepSpace))
        return SystemFlight.Course;
    return BodyFrame;
}

bool ASurveyPawn::CanPlotSelectedMark() const
{
    const int32 Index=Destination-20;
    return bFlying && Marks.IsValidIndex(Index) && SurveySystem::IsLandable(Marks[Index].Fix.Body) &&
        (!SystemFlight.bCoursePlotted || SystemFlight.CourseMark!=Index);
}

bool ASurveyPawn::PlotSelectedMark()
{
    if (!CanPlotSelectedMark()) return false;
    const int32 Index=Destination-20;
    SelectSystemCourse(Marks[Index].Fix.Body,Index);
    return true;
}

void ASurveyPawn::SelectSystemCourse(ESurveyBody Target,int32 MarkIndex)
{
    if (!SurveySystem::IsLandable(Target)) return;
    if (MarkIndex!=INDEX_NONE && (!Marks.IsValidIndex(MarkIndex) || Marks[MarkIndex].Fix.Body!=Target)) return;
    if (SystemFlight.Drive==ESurveyDrive::Cruise && (Station.bCourse || SystemFlight.Course!=Target || SystemFlight.CourseMark!=MarkIndex))
        SystemFlight.Drive=ESurveyDrive::Braking;
    Station.bCourse=false;
    PilotLog.CircuitLeg=0;
    PilotLog.Assignment=INDEX_NONE;
    SystemFlight.Course = Target;
    SystemFlight.CourseMark=MarkIndex;
    SystemFlight.bCoursePlotted = true;
    SystemFlight.bArrived = false;
    SystemFlight.bViewingCityApproach=false;
}

void ASurveyPawn::SelectLocalDestination(int Index)
{
    PilotLog.Assignment=INDEX_NONE;
    Station.bCourse=false;
    bLocateShip=false;
    Destination = Index;
    SystemFlight.CourseMark=INDEX_NONE;
    if (SystemFlight.Drive == ESurveyDrive::Cruise) SystemFlight.Drive = ESurveyDrive::Braking;
    SystemFlight.bCoursePlotted = false;
    SystemFlight.bArrived = false;
    SystemFlight.bViewingCityApproach=false;
}

SurveyEphemeris::FState ASurveyPawn::CourseState(double Epoch,bool Approach) const
{
    using namespace SurveyEphemeris;
    const auto Target=Station.bCourse?ESurveyBody::Meridian:SystemFlight.Course;
    FVector Local,LocalVelocity=FVector::ZeroVector;
    if(Station.bCourse)
    {
        const double Now=USurveyScene::Time(GetWorld());
        const FVector Offset=Approach?SurveyOrbit::StagingM():SurveyOrbit::BerthM().GetLocation();
        auto At=[&](double T)
        {
            return SurveyOrbit::BodyFrameAt(SurveyOrbit::StepPhase(Station.PhaseRad,T-Now),T).TransformPosition(Offset);
        };
        Local=At(Epoch);
        LocalVelocity=(At(Epoch+.25)-At(Epoch-.25))*2.;
    }
    else
    {
        if(SystemFlight.CourseMark==INDEX_NONE && Target==ESurveyBody::Meridian && Port)
            Local=SurveySystem::LocalCm(Target,Port->PadPosition(0),GetWorld())*.01;
        else
        {
            const bool Marked=Marks.IsValidIndex(SystemFlight.CourseMark);
            const FVector Up=Marked?Marks[SystemFlight.CourseMark].Fix.Direction.GetSafeNormal():
                SurveySystem::DefaultLandingDirection(Target);
            Local=Up*(SurveyTerrain::GroundRadius(Up,Target)*.01);
        }
        if(Approach) Local+=Local.GetSafeNormal()*SurveySystem::ArrivalClearanceM;
    }
    return FromBody(Target,{Local,LocalVelocity},Epoch);
}

FVector ASurveyPawn::LandingPointM() const
{
    const auto* Scene=GetWorld()->GetSubsystem<USurveyScene>();
    return Scene->ProjectM(CourseState(Scene->Seconds,false).PositionM);
}

FVector ASurveyPawn::CoursePointM() const
{
    const auto* Scene=GetWorld()->GetSubsystem<USurveyScene>();
    return Scene->ProjectM(CourseState(Scene->Seconds,true).PositionM);
}

void ASurveyPawn::ApplyReference(ESurveyBody Frame)
{
    auto* Scene=GetWorld()->GetSubsystem<USurveyScene>();
    if(BodyFrame==Frame && Scene->Resident==Frame) return;
    BodyFrame=Frame;
    if(auto* PC=Cast<APlayerController>(GetController());PC && PC->PlayerCameraManager)
        PC->PlayerCameraManager->SetGameCameraCutThisFrame();
    Scene->ShowBody(Frame);
    RefreshFieldMarkers();
    NextWeatherDisplay=0.;
}

void ASurveyPawn::CaptureInertialState()
{
    const auto* Scene=GetWorld()->GetSubsystem<USurveyScene>();
    if(SurveySystem::IsPlanet(BodyFrame))
    {
        const FVector Local=SurveySystem::LocalCm(BodyFrame,GetActorLocation(),GetWorld())*.01;
        const auto State=SurveyEphemeris::FromBody(BodyFrame,{Local,SystemFlight.VelocityMS},Scene->Seconds);
        SystemFlight.InertialM=State.PositionM;
        SystemFlight.InertialMS=State.VelocityMS;
    }
    else
    {
        SystemFlight.InertialM=Scene->UnprojectM(GetActorLocation()*.01);
        SystemFlight.InertialMS=SystemFlight.VelocityMS;
    }
    SystemFlight.bInertial=true;
    SystemFlight.InertialEpochS=Scene->Seconds;
}

void ASurveyPawn::ProjectInertialState()
{
    auto* Scene=GetWorld()->GetSubsystem<USurveyScene>();
    Scene->CentreSpace(SystemFlight.InertialM);
    SystemFlight.PositionM=Scene->ProjectM(SystemFlight.InertialM);
    SystemFlight.VelocityMS=SurveyEphemeris::InBody(BodyFrame,{SystemFlight.InertialM,SystemFlight.InertialMS},Scene->Seconds).VelocityMS;
}

void ASurveyPawn::HandleDriveKeys(APlayerController& PC)
{
    if(PilotLog.bPropulsionDisabled) return;
    if (PC.WasInputKeyJustPressed(EKeys::Y))
    {
        const ESurveyBody Previous = SystemFlight.bCoursePlotted ? SystemFlight.Course : BodyFrame;
        SelectSystemCourse(SurveySystem::NextBody(Previous));
    }
    if (PC.WasInputKeyJustPressed(EKeys::X) && SystemFlight.Drive==ESurveyDrive::Cruise)
    {
        SystemFlight.Drive = ESurveyDrive::Braking;
        PilotLog.Throttle=0.;
        PilotLog.bBoost=false;
        return;
    }
    const bool bEngage = PC.WasInputKeyJustPressed(EKeys::J);
    const bool OrbitalFlight=!SystemFlight.InTransfer() && SurveySystem::IsPlanet(BodyFrame) &&
        (SurveySystem::LocalCm(BodyFrame,GetActorLocation(),GetWorld()).Size()*.01-SurveySystem::RadiusM(BodyFrame)>=SurveyFlight::OrbitalEntryM);
    if (!bEngage && !OrbitalFlight) return;
    if (bEngage && !SystemFlight.bCoursePlotted)
        SelectSystemCourse(SurveySystem::NextBody(BodyFrame));
    if (!SystemFlight.InTransfer())
    {
        if (bEngage && SurfaceClearance() * .01 < SurveySystem::CruiseClearanceM)
        {
            Report(FlightText(TEXT("Hint.Climb")).ToString());
            return;
        }
        CaptureInertialState();
        SystemFlight.PositionM = GetActorLocation() * .01;
        SystemFlight.CabinUp = Ship->GetActorUpVector();
        Heading = Ship->GetActorForwardVector();
        if(bEngage)
        {
            PilotLog.Throttle=0.;
            PilotLog.bBoost=false;
            PilotLog.Spin=FVector::ZeroVector;
        }
    }
    if(bEngage) SystemFlight.DepartureRangeM=FVector::Distance(SystemFlight.InertialM,
        CourseState(USurveyScene::Time(GetWorld()),true).PositionM);
    SystemFlight.Drive = bEngage ? ESurveyDrive::Cruise : ESurveyDrive::Coast;
    SystemFlight.bArrived = false;
    SystemFlight.bViewingCityApproach=false;
}

void ASurveyPawn::ApplyTransferPose()
{
    Ship->StopFlightBody();
    SystemFlight.CabinUp = Perpendicular(SystemFlight.CabinUp, Heading);
    const FRotator Orientation = FRotationMatrix::MakeFromXZ(Heading, SystemFlight.CabinUp).Rotator();
    SetActorLocationAndRotation(SystemFlight.PositionM * 100., Orientation);
    Ship->SetActorLocationAndRotation(GetActorLocation(), Orientation);
    UpdatePilotView(GetWorld()->GetDeltaSeconds());
}

void ASurveyPawn::TickTransfer(APlayerController& PC, double Dt, bool bPilotInput)
{
    if(bPilotInput && PC.WasInputKeyJustPressed(EKeys::G)) Ship->Hardware.ToggleGear(false);
    const auto Look=bPilotInput?LookDelta(PC,Dt):FVector2D::ZeroVector;
    const bool Manual=SystemFlight.Drive==ESurveyDrive::Coast;
    auto Controls=SurveyFlight::Read(PC,PilotLog,Look,Dt,bPilotInput && Manual);
    Controls.Stick*=Ship->Airframe.ControlAuthority();
    ControlPitch=Controls.Stick.Y; ControlRoll=Controls.Stick.X; ControlPedal=Controls.Stick.Z;
    auto* Scene=GetWorld()->GetSubsystem<USurveyScene>();
    if(!SystemFlight.bInertial) CaptureInertialState();
    const double Elapsed=SystemFlight.InertialEpochS>=0.?FMath::Max(0.,Scene->Seconds-SystemFlight.InertialEpochS):FMath::Min(Dt,.5);
    const FQuat InitialAxes=SurveyEphemeris::BodyRotation(BodyFrame,Scene->Seconds-Elapsed);
    FQuat Hull=InitialAxes*FRotationMatrix::MakeFromXZ(Heading,Perpendicular(SystemFlight.CabinUp,Heading)).ToQuat();
    FVector Spin=InitialAxes.RotateVector(PilotLog.Spin);
    SurveyEphemeris::FState State{SystemFlight.InertialM,SystemFlight.InertialMS};
    const FVector Before=State.VelocityMS;
    SurveyFlight::FLoads Loads;
    bool bArrived=false,Returning=false;
    for(double Remaining=Elapsed;Remaining>UE_SMALL_NUMBER && !bArrived;)
    {
        const double Step=FMath::Min(Remaining,.05),Time=Scene->Seconds-Remaining;
        if(SystemFlight.Drive!=ESurveyDrive::Coast)
        {
            // A sealed cruise field carries the cabin inertially. The external radiation balance continues.
            const double Sun=SurveyEphemeris::Flux(State.PositionM)*SurveyEphemeris::SunFraction(State.PositionM,Time);
            Ship->Airframe.Step(0.,2.7,0.,Sun,0.,Step);
        }
        if(SystemFlight.Drive==ESurveyDrive::Cruise)
        {
            const auto Target=CourseState(Time,true);
            const double Range=FVector::Distance(State.PositionM,Target.PositionM);
            if(SystemFlight.DepartureRangeM<=0.) SystemFlight.DepartureRangeM=Range;
            const double Lead=SurveyCruise::LeadSeconds(SystemFlight.DepartureRangeM,Range);
            bArrived=SurveyCruise::Step(State,SystemFlight.DepartureRangeM,Target,CourseState(Time+Lead,true).PositionM,
                Station.bCourse?ESurveyBody::Meridian:SystemFlight.Course,Time,Step);
            if(bArrived) State=CourseState(Scene->Seconds,true);
        }
        else if(SystemFlight.Drive==ESurveyDrive::Braking)
        {
            const auto Frame=SurveyEphemeris::ReferenceAt(State.PositionM,Time);
            const FVector Rest=SurveySystem::IsPlanet(Frame)?SurveyEphemeris::Planet(Frame,Time).VelocityMS:FVector::ZeroVector;
            SurveyCruise::Brake(State,Rest,FMath::Max(550000.,SystemFlight.DepartureRangeM/710.),Step);
            if(State.VelocityMS.Equals(Rest,.01)) SystemFlight.Drive=ESurveyDrive::Coast;
        }
        else
        {
            const auto Frame=SurveyEphemeris::ReferenceAt(State.PositionM,Time);
            const auto Local=SurveyEphemeris::InBody(Frame,State,Time);
            const FQuat Axes=SurveyEphemeris::BodyRotation(Frame,Time);
            auto Air=SurveyFlight::AirAbove(Frame,Local.PositionM);
            Air.Wind=Axes.RotateVector(Air.Wind);
            const FVector Gravity=SurveyFlight::SystemGravity(State.PositionM,Time);
            Controls.VehicleKg=SurveyLaunch::Mass(Ship->PropellantKg);
            Controls.PropulsionEnabled=Ship->PropellantKg>0. && !PilotLog.bPropulsionDisabled;
            Loads=SurveyFlight::Loads(Hull,Axes.RotateVector(Local.VelocityMS),Gravity,
                Air,Controls,Ship->Hardware.Gear,true,Step);
            const FVector JetAlpha=SurveyFlight::AngularAcceleration(Hull,Spin,Controls,false);
            const double TurnForce=SurveyLaunch::FreeFlightAttitudeForceN(Hull,JetAlpha,Controls.VehicleKg);
            const double Delivered=Loads.DrawPropellant(Ship->PropellantKg,Controls.VehicleKg,Step,TurnForce);
            const double Sun=SurveyEphemeris::Flux(State.PositionM)*SurveyEphemeris::SunFraction(State.PositionM,Time);
            Ship->Airframe.Step(Air.DensityKgM3,Air.AirK,(Axes.RotateVector(Local.VelocityMS)-Air.Wind).Size(),
                Sun,(Loads.Acceleration-Gravity).Dot(Hull.GetUpVector()),Step);
            const FVector OldSpin=Spin,OldVelocity=State.VelocityMS;
            Spin+=(JetAlpha*Delivered+Loads.AerodynamicAngularAcceleration)*Step;
            const FVector Rotation=(OldSpin+Spin)*(.5*Step);
            if(!Rotation.IsNearlyZero()) Hull=(FQuat(Rotation.GetSafeNormal(),Rotation.Size())*Hull).GetNormalized();
            // Integrate relative to the translating ephemeris when coasting near a world.
            // This keeps interpolation error in the primary's acceleration out of its satellite orbit.
            const bool NearWorld=SurveySystem::IsPlanet(Frame);
            const auto Origin=NearWorld?SurveyEphemeris::Planet(Frame,Time):SurveyEphemeris::FState{};
            const auto NextOrigin=NearWorld?SurveyEphemeris::Planet(Frame,Time+Step):SurveyEphemeris::FState{};
            const FVector CentreGravity=NearWorld?SurveyFlight::SystemGravity(Origin.PositionM,Time):FVector::ZeroVector;
            const FVector NextCentreGravity=NearWorld?SurveyFlight::SystemGravity(NextOrigin.PositionM,Time+Step):FVector::ZeroVector;
            const FVector RelativeAccel=Loads.Acceleration-CentreGravity;
            const FVector RelativeVelocity=OldVelocity-Origin.VelocityMS;
            const FVector RelativePosition=State.PositionM-Origin.PositionM+(RelativeVelocity+RelativeAccel*(.5*Step))*Step;
            State.PositionM=NextOrigin.PositionM+RelativePosition;
            const FVector GravityChange=SurveyFlight::SystemGravity(State.PositionM,Time+Step)-NextCentreGravity-(Gravity-CentreGravity);
            State.VelocityMS=NextOrigin.VelocityMS+RelativeVelocity+(RelativeAccel+GravityChange*.5)*Step;
            const auto Near=SurveyEphemeris::ReferenceAt(State.PositionM,Time+Step);
            Returning=SurveySystem::IsPlanet(Near) && FVector::Distance(State.PositionM,SurveyEphemeris::Planet(Near,Time+Step).PositionM)
                -SurveySystem::RadiusM(Near)<SurveyFlight::OrbitalReturnM;
        }
        Remaining-=Step;
    }
    SystemFlight.InertialM=State.PositionM;
    SystemFlight.InertialMS=State.VelocityMS;
    SystemFlight.InertialEpochS=Scene->Seconds;
    const double Accel=(State.VelocityMS-Before).Dot(Hull.GetForwardVector())/FMath::Max(.001,Dt);
    Ship->Hardware.Transit(SystemFlight.Drive==ESurveyDrive::Cruise?
        (Accel>1.?.88:Accel< -1.?0.:.30):Loads.Main,SystemFlight.Drive==ESurveyDrive::Cruise?0.:Loads.Lift);
    EngineLoad=FMath::Max(Ship->Hardware.Exhaust,Ship->Hardware.LiftExhaust);
    ApplyReference(SurveyEphemeris::ReferenceAt(State.PositionM,Scene->Seconds));
    ProjectInertialState();
    Hull=(Scene->Axes().Inverse()*Hull).GetNormalized();
    Heading=Hull.GetForwardVector();
    SystemFlight.CabinUp=Hull.GetUpVector();
    PilotLog.Spin=Scene->Axes().UnrotateVector(Spin);
    if(bArrived && Station.bCourse) { BeginStationApproach(); return; }
    if(SurveySystem::IsPlanet(BodyFrame))
    {
        const FVector Centre=SurveySystem::StageCentreM(BodyFrame,GetWorld());
        const FVector Radial=SystemFlight.PositionM-Centre;
        const FVector Normal=Radial.GetSafeNormal(UE_SMALL_NUMBER,-Heading);
        const double Floor=SurveyTerrain::GroundRadius(Normal,BodyFrame)*.01+2.2;
        if(Radial.Size()<Floor)
        {
            SystemFlight.PositionM=Centre+Normal*Floor;
            SystemFlight.VelocityMS-=Normal*FMath::Min(0.,SystemFlight.VelocityMS.Dot(Normal));
            Returning=true;
        }
    }
    if(Returning)
    {
        SystemFlight.Drive=ESurveyDrive::Local;
        SystemFlight.bInertial=false;
        const FVector Up=SurveySystem::LocalCm(BodyFrame,SystemFlight.PositionM*100.,GetWorld()).GetSafeNormal();
        VerticalSpeed=SystemFlight.VelocityMS.Dot(Up);
        Pitch=FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Heading.Dot(Up),-1.,1.)));
        PilotLog.HullUp=Hull.GetUpVector();
        Ship->Hardware.SurfaceFlight();
        SetActorLocationAndRotation(SystemFlight.PositionM*100.,Hull);
        Ship->SetActorLocationAndRotation(GetActorLocation(),Hull);
        UpdatePilotView(Dt);
        return;
    }
    bool FacingCity=false;
    if(SystemFlight.Drive==ESurveyDrive::Cruise)
    {
        // Turn the whole cabin in the current reference frame. The drive can change the
        // velocity faster than the crew can turn, especially on departure and during braking.
        FQuat Desired=Hull;
        const FVector Course=SystemFlight.VelocityMS.GetSafeNormal();
        if(!Course.IsNearlyZero())
            Desired=FQuat::FindBetweenNormals(Heading,Course)*Hull;
        if(!Station.bCourse && BodyFrame==SystemFlight.Course)
        {
            const FVector Arrival=CoursePointM()*100.;
            // Use the final slow approach to level out before giving control to the pilot.
            if(FVector::DistSquared(SystemFlight.PositionM*100.,Arrival)<FMath::Square(250000.))
            {
                const FVector Vertical=SurveySystem::LocalCm(BodyFrame,Arrival,GetWorld()).GetSafeNormal();
                const FVector City=CityApproachHeading(Arrival);
                FacingCity=!City.IsNearlyZero();
                const FVector Level=FacingCity?City:Perpendicular(Heading,Vertical);
                Desired=FRotationMatrix::MakeFromZX(Vertical,Level).ToQuat();
            }
        }
        const double Angle=Hull.AngularDistance(Desired);
        const double MaxTurn=FMath::DegreesToRadians(35.)*Elapsed;
        if(Angle>MaxTurn && Angle>UE_SMALL_NUMBER)
        {
            Hull=FQuat::Slerp(Hull,Desired,MaxTurn/Angle).GetNormalized();
            bArrived=false;
        }
        else Hull=Desired;
        Heading=Hull.GetForwardVector();
        SystemFlight.CabinUp=Hull.GetUpVector();
    }
    if(!bArrived)
    {
        ApplyTransferPose();
        return;
    }
    SystemFlight.Drive=ESurveyDrive::Local;
    SystemFlight.bInertial=false;
    SystemFlight.VelocityMS=FVector::ZeroVector;
    const FVector Up = (SystemFlight.PositionM-SurveySystem::StageCentreM(BodyFrame,GetWorld())).GetSafeNormal();
    Heading = Perpendicular(Heading, Up);
    Pitch = 0.;
    PilotLog.HullUp=Up;
    PilotLog.Spin=FVector::ZeroVector;
    SystemFlight.bViewingCityApproach=FacingCity;
    VerticalSpeed = 0.;
    SystemFlight.CabinUp = Up;
    const FRotator Attitude = FRotationMatrix::MakeFromZX(Up,Heading).Rotator();
    SetActorLocationAndRotation(SystemFlight.PositionM*100.,Attitude);
    Ship->SetActorLocationAndRotation(GetActorLocation(),Attitude);
    UpdatePilotView(Dt);
    SystemFlight.bArrived = true;
    FFormatNamedArguments Args;
    Args.Add(TEXT("target"),CourseLabel());
    Report(FText::Format(FlightText(TEXT("Notice.Arrived")),Args).ToString());
    if (bCheckpointEnabled) WriteCheckpoint();
}
