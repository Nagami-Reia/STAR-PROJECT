#include "SurveyMode.h"
#include "SurveyShip.h"
#include "SurveyFieldDistrict.h"
#include "SurveyOrbitalStation.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyFlightDynamics.h"
#include "SurveyPort.h"
#include "SurveyTerrain.h"
#include "SurveyWorld.h"
#include "Camera/CameraComponent.h"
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

FVector ASurveyPawn::LandingPointM() const
{
    if(Station.bCourse) return SurveyOrbit::FrameM(Station.PhaseRad).GetLocation();
    if (SystemFlight.CourseMark==INDEX_NONE && SystemFlight.Course==ESurveyBody::Meridian && Port)
        return Port->PadPosition(0) * .01;
    const FVector Normal = Marks.IsValidIndex(SystemFlight.CourseMark) ?
        Marks[SystemFlight.CourseMark].Fix.Direction.GetSafeNormal() : SurveySystem::DefaultLandingDirection(SystemFlight.Course);
    return SurveySystem::CentreM(SystemFlight.Course) + Normal *
        (SurveyTerrain::GroundRadius(Normal, SystemFlight.Course) * .01);
}

FVector ASurveyPawn::CoursePointM() const
{
    if(Station.bCourse) return SurveyOrbit::FrameM(Station.PhaseRad).TransformPosition(SurveyOrbit::StagingM());
    const FVector SurfaceM = LandingPointM();
    const FVector Up = (SurfaceM-SurveySystem::CentreM(SystemFlight.Course)).GetSafeNormal();
    return SurfaceM + Up*SurveySystem::ArrivalClearanceM;
}

void ASurveyPawn::ApplyReference(ESurveyBody Frame)
{
    if (BodyFrame == Frame) return;
    BodyFrame = Frame;
    RefreshFieldMarkers();
    NextWeatherDisplay=0.;
    for (TActorIterator<ASurveyPlanet> It(GetWorld()); It; ++It) It->SetAtmosphereActive(It->BodyId == Frame);
    for (TActorIterator<ASurveyStar> It(GetWorld()); It; ++It)
        It->IlluminateAt(Frame == ESurveyBody::DeepSpace ? SystemFlight.PositionM * 100. : SurveySystem::CentreM(Frame) * 100.);
}

void ASurveyPawn::HandleDriveKeys(APlayerController& PC)
{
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
        (SurveySystem::LocalCm(BodyFrame,GetActorLocation()).Size()*.01-SurveySystem::RadiusM(BodyFrame)>=SurveyFlight::OrbitalEntryM);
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
    const auto Controls=SurveyFlight::Read(PC,PilotLog,Look,Dt,bPilotInput && Manual);
    ControlPitch=Controls.Stick.Y; ControlRoll=Controls.Stick.X; ControlPedal=Controls.Stick.Z;
    FQuat Hull=FRotationMatrix::MakeFromXZ(Heading,Perpendicular(SystemFlight.CabinUp,Heading)).ToQuat();
    SurveyFlight::FLoads Loads;
    const FVector TargetM = CoursePointM();
    const FVector PreviousVelocity=SystemFlight.VelocityMS;
    bool bArrived=false, Returning=false;
    for (double Remaining=FMath::Min(Dt,.5); Remaining>UE_SMALL_NUMBER && !bArrived && !Returning;)
    {
        const double Step = FMath::Min(Remaining,.05);
        if (SystemFlight.Drive == ESurveyDrive::Cruise)
        {
            if(Station.bCourse)
                bArrived=SurveyOrbit::Intercept(SystemFlight,SurveyOrbit::StepPhase(Station.PhaseRad,Step-Remaining),Step);
            else bArrived=SurveySystem::AdvanceCruise(SystemFlight,TargetM,Step);
        }
        else
        {
            const auto Frame=SurveySystem::ReferenceAt(SystemFlight.PositionM);
            const auto Air=SurveyFlight::StandardAir(Frame,SystemFlight.PositionM);
            const FVector Gravity=SurveyFlight::SystemGravity(SystemFlight.PositionM);
            Loads=SurveyFlight::Loads(Hull,SystemFlight.VelocityMS,Gravity,Air,Controls,Ship->Hardware.Gear,true,Step);
            const FVector OldSpin=PilotLog.Spin;
            PilotLog.Spin+=(SurveyFlight::AngularAcceleration(Hull,OldSpin,Controls,false)+Loads.AerodynamicAngularAcceleration)*Step;
            const FVector Rotation=(OldSpin+PilotLog.Spin)*(.5*Step);
            if(!Rotation.IsNearlyZero()) Hull=(FQuat(Rotation.GetSafeNormal(),Rotation.Size())*Hull).GetNormalized();
            SurveySystem::AdvanceManual(SystemFlight,Loads.Acceleration,Step);
            const auto NewFrame=SurveySystem::ReferenceAt(SystemFlight.PositionM);
            Returning=SystemFlight.Drive==ESurveyDrive::Coast && SurveySystem::IsPlanet(NewFrame) &&
                (SystemFlight.PositionM-SurveySystem::CentreM(NewFrame)).Size()-SurveySystem::RadiusM(NewFrame)<SurveyFlight::OrbitalReturnM;
            Heading=Hull.GetForwardVector();
            SystemFlight.CabinUp=Hull.GetUpVector();
        }
        Remaining -= Step;
    }
    const double Accel=(SystemFlight.VelocityMS-PreviousVelocity).Dot(Heading)/FMath::Max(.001,Dt);
    Ship->Hardware.Transit(SystemFlight.Drive==ESurveyDrive::Cruise?
        (Accel>1.?.88:Accel< -1.?0.:.30):Loads.Main,SystemFlight.Drive==ESurveyDrive::Cruise?0.:Loads.Lift);
    EngineLoad=FMath::Max(Ship->Hardware.Exhaust,Ship->Hardware.LiftExhaust);
    ApplyReference(SurveySystem::ReferenceAt(SystemFlight.PositionM));
    if (bArrived && Station.bCourse) { BeginStationApproach(); return; }
    // Cruise can cross a long distance in one update when it is interrupted. Keep
    // its terrain interlock separate from the much higher manual reentry boundary.
    if(!Returning && !bArrived && SurveySystem::IsPlanet(BodyFrame))
    {
        const FVector Centre=SurveySystem::CentreM(BodyFrame);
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
        const FVector Up=(SystemFlight.PositionM-SurveySystem::CentreM(BodyFrame)).GetSafeNormal();
        VerticalSpeed=SystemFlight.VelocityMS.Dot(Up);
        Pitch=FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Heading.Dot(Up),-1.,1.)));
        PilotLog.HullUp=Hull.GetUpVector();
        Ship->Hardware.SurfaceFlight();
        SetActorLocationAndRotation(SystemFlight.PositionM*100.,Hull);
        Ship->SetActorLocationAndRotation(GetActorLocation(),Hull);
        UpdatePilotView(Dt);
        return;
    }
    if (SystemFlight.InTransfer())
    {
        if (SystemFlight.Drive == ESurveyDrive::Cruise && !SystemFlight.VelocityMS.IsNearlyZero())
            Heading = SystemFlight.VelocityMS.GetSafeNormal();
        ApplyTransferPose();
        return;
    }
    const FVector Up = (SystemFlight.PositionM-SurveySystem::CentreM(BodyFrame)).GetSafeNormal();
    Heading = Perpendicular(Heading, Up);
    Pitch = 0.;
    PilotLog.HullUp=Up;
    PilotLog.Spin=FVector::ZeroVector;
    SystemFlight.bViewingCityApproach=bArrived && SystemFlight.CourseMark==INDEX_NONE && CurrentDistrict()!=nullptr;
    if(SystemFlight.bViewingCityApproach) AimAtCityApproach(SystemFlight.PositionM*100.);
    VerticalSpeed = 0.;
    SystemFlight.CabinUp = Up;
    const FRotator Attitude = FRotationMatrix::MakeFromZX(Up,Heading).Rotator();
    SetActorLocationAndRotation(SystemFlight.PositionM*100.,Attitude);
    Ship->SetActorLocationAndRotation(GetActorLocation(),Attitude);
    Camera->SetRelativeRotation(FRotator(Pitch,0.,0.));
    if (bArrived)
    {
        SystemFlight.bArrived = true;
        FFormatNamedArguments Args;
        Args.Add(TEXT("target"),CourseLabel());
        Report(FText::Format(FlightText(TEXT("Notice.Arrived")),Args).ToString());
        if (bCheckpointEnabled) WriteCheckpoint();
    }
}
