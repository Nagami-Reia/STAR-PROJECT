#include "SurveyGuidance.h"
#include "SurveyMode.h"
#include "CrewStairs.h"
#include "BerthGangway.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyFieldDistrict.h"
#include "SurveyOrbitalStation.h"
#include "SurveyPort.h"
#include "SurveySettlement.h"
#include "SurveyShip.h"
#include "SurveyWorld.h"
#include "Engine/World.h"

namespace
{
FString Line(const TCHAR* Key) { return ASurveyPawn::LogText(Key).ToString(); }
FString Line(const TCHAR* Key,const FString& Place)
{
    return FText::FormatNamed(ASurveyPawn::LogText(Key),TEXT("place"),FText::FromString(Place)).ToString();
}
FString Local(ESurveyBody Body,const TCHAR* Key) { return ASurveyFieldDistrict::Copy(Body,Key).ToString(); }
bool HasKey(const FString& Hint)
{
    const int32 Gap=Hint.Find(TEXT("  "));
    return Gap>0 && Gap<9;
}
}

FVector ASurveyPawn::RouteToShip() const
{
    // The city and the spaceport are fifteen kilometres apart. Send a pedestrian to the train.
    if(Port && !bFlying && !bRiding && BodyFrame==ESurveyBody::Meridian && Crew.Place==ECrewPlace::Ground &&
        FVector::Dist(GetActorLocation(),Port->StationExit(true))<80000. &&
        FVector::Dist(ShipPosition(),Port->StationExit(false))<80000.) return Port->PlatformTarget(true);
    return ShipPosition();
}

int32 ASurveyPawn::SurveyProgress() const
{
    int32 Steps=int(QuarryCommission.bAccepted)+int(QuarryCommission.bObserved)+int(QuarryCommission.bHasCore)+
        int(QuarryCommission.IsFiled())+int(bAtlasSubmitted);
    for(const auto& Book:Investigations) Steps+=int(Book.bAccepted)+Book.Observations.Num()+int(Book.IsFiled());
    return Steps;
}

void ASurveyPawn::GuideThroughHull(FGuideStep& Step,bool bEntering) const
{
    const FTransform Hull=Ship->GetActorTransform();
    const FCrewStairExtension& Flight=Ship->BoardingExtension;
    auto At=[&](FVector LocalCm,const TCHAR* Name)
    {
        Step.Target=Hull.TransformPosition(LocalCm);
        Step.Place=Line(Name);
    };
    const FVector Foot=Flight.Risers?Flight.Bottom:CrewStairs::Tread(0);
    if(Crew.Place==ECrewPlace::Ground) At(Foot+FVector(0.,0.,150.),TEXT("Guide.AtSteps"));
    else if(Crew.Place==ECrewPlace::Stairs)
    {
        if(bEntering) At(CrewStairs::Landing+FVector(0.,-42.,135.),TEXT("Guide.AtHatch"));
        else At(Foot+FVector(0.,0.,110.),TEXT("Guide.AtSteps"));
    }
    else if(Crew.Place==ECrewPlace::Cabin)
    {
        if(bEntering && Crew.Hatch<=.001) At(FVector(398.,0.,102.),TEXT("Guide.AtSeat"));
        else At(CrewStairs::Landing+FVector(0.,bEntering || Crew.Hatch<.999?-42.:20.,135.),TEXT("Guide.AtHatch"));
    }
}

void ASurveyPawn::GuideAtStation(FGuideStep& Step) const
{
    const FTransform Orbit=SurveyOrbit::FrameM(Station.PhaseRad,GetWorld());
    auto At=[&](FVector LocalM,const FString& Name)
    {
        Step.Target=Orbit.TransformPosition(LocalM)*100.;
        Step.Place=Name;
    };
    auto Sign=[](const TCHAR* Key){return ASurveyOrbitalStation::Text(Key).ToString();};
    const bool Delivering=!bAtlasSubmitted && FiledCount()==4;
    const bool Finished=Station.bReadArchive && !Delivering;
    const FString Archive=Line(Delivering?TEXT("Guide.Deliver"):TEXT("Guide.Archive"));
    switch(Station.Access)
    {
    case EStationAccess::Approach:
        if(!Station.bCourse && SystemFlight.bCoursePlotted)
        {
            Step.Target=LandingPointM()*100.;
            Step.Place=CourseLabel().ToString();
            Step.Objective=Line(TEXT("Guide.Fly"),Step.Place);
        }
        else if(!Station.bDeparting)
        {
            At(SurveyOrbit::BerthGuideM(),Sign(TEXT("Station.Berth")));
            Step.Objective=Line(TEXT("Guide.Dock"));
        }
        break;
    case EStationAccess::Berthed:
        if(Finished || Station.bLeftLock)
        {
            if(bFlying) { Step.Objective=Sign(TEXT("Action.Release")); break; }
            Step.Objective=Line(TEXT("Guide.Board"));
            if(Crew.Place==ECrewPlace::Gangway)
                At(BerthGangway::ShipToStation(FVector(87.5,124.,105.))*.01,Line(TEXT("Guide.AtHatch")));
            else GuideThroughHull(Step,true);
            break;
        }
        Step.Objective=Archive;
        if(bFlying) break;
        if(Crew.Place==ECrewPlace::Gangway) At(FVector(5.30,0.,-.45),Sign(TEXT("Station.Lock")));
        else GuideThroughHull(Step,false);
        break;
    case EStationAccess::OuterLock:
    case EStationAccess::CyclingIn:
        Step.Objective=Archive;
        At(FVector(8.63,1.99,-.50),Line(TEXT("Guide.AtPanel")));
        break;
    case EStationAccess::Interior:
        if(!Finished) { Step.Objective=Archive; At(FVector(20.60,11.63,-.40),Sign(TEXT("Station.Archive"))); }
        else { Step.Objective=Line(TEXT("Guide.Board")); At(FVector(8.63,1.99,-.50),Sign(TEXT("Station.Lock"))); }
        break;
    default:
        Step.Objective=Line(TEXT("Guide.Board"));
        At(FVector(5.20,0.,-.45),Line(TEXT("Guide.AtShip")));
    }
}

FGuideStep ASurveyPawn::CurrentGuide() const
{
    FGuideStep Step;
    Step.Progress=SurveyProgress();
    if(bFlying && PilotLog.bPropulsionDisabled)
    {
        Step.Objective=Line(TEXT("Flight.PropulsionDisabled"));
        return Step;
    }
    if(PilotLog.CircuitLeg)
    {
        const int Leg=PilotLog.CircuitLeg;
        Step.Objective=Line(Leg==1?TEXT("Circuit.Outbound"):Leg==2?TEXT("Circuit.Crosswind"):TEXT("Circuit.Landing"));
        Step.Place=Line(Leg==1?TEXT("Circuit.OutLabel"):Leg==2?TEXT("Circuit.CrossLabel"):TEXT("Circuit.LandLabel"));
        Step.Target=CircuitTarget();
        Step.bGate=Leg<3;
        return Step;
    }
    if(Station.Attached()) { GuideAtStation(Step); return Step; }

    const int32 Job=PilotLog.Assignment;
    const bool Aboard=Crew.Place==ECrewPlace::Cabin || Crew.Place==ECrewPlace::Stairs;
    if(Job<0)
    {
        // Free flight keeps the destination chosen in the navigation book, without an order attached.
        if(bRiding) return Step;
        if(bFlying && SystemFlight.bCoursePlotted) { Step.Target=LandingPointM()*100.; Step.Place=CourseLabel().ToString(); }
        else if(IsLocatingShip()) { Step.Target=RouteToShip(); Step.Place=Line(TEXT("Guide.AtShip")); Step.Rise=520.; }
        else if(Destination!=0 || bFlying) { Step.Target=TargetPosition(); Step.Place=TargetLabel(Destination); Step.Rise=200.; }
        return Step;
    }

    const ESurveyBody Body=Job==4?ESurveyBody::Meridian:static_cast<ESurveyBody>(Job);
    const FFieldInvestigation* Book=Job==0 || Job==4?nullptr:Investigation(Body);
    const bool OnSite=Job<4 && BodyFrame==Body;

    // The task waiting on the ground at this site.
    FString Task,Site;
    if(Job==0)
    {
        const auto& Q=QuarryCommission;
        const bool Deliver=Q.bHasCore && Q.bObserved;
        Site=ExpeditionText(!Q.bAccepted || Deliver?TEXT("Mark.Exchange"):TEXT("Mark.Quarry")).ToString();
        Task=Line(Deliver?TEXT("Guide.Core"):!Q.bAccepted?TEXT("Guide.Assignment"):Q.bObserved?TEXT("Guide.Sample"):TEXT("Guide.Outcrop"));
    }
    else if(Job<4)
    {
        const bool Office=!Book || !Book->bAccepted || Book->EvidenceComplete();
        Site=Local(Body,Office?TEXT("Hall"):TEXT("Field"));
        if(Office) Task=Line(!Book || !Book->bAccepted?TEXT("Guide.Report"):TEXT("Guide.Return"),Site);
        else if(Body==ESurveyBody::Ferrum && Book->Observations.Num()==1)
            Task=Line(TEXT("Guide.Assay"),Local(Body,Book->Reading(EFieldExposure::CutA)?TEXT("CutB"):TEXT("CutA")));
        else if(Body==ESurveyBody::Ferrum) Task=Line(TEXT("Guide.Ferrum"));
        else if(Body==ESurveyBody::Rime) Task=Line(Book->Observations.Num()==1?TEXT("Guide.RimeNext"):TEXT("Guide.Rime"));
        else Task=Line(TEXT("Guide.Cinder"));
    }

    if(bFlying)
    {
        const bool ToPad=OnSite && Job>0 && SystemFlight.bCoursePlotted && SystemFlight.Course==Body && (!Book || !Book->bAccepted);
        const bool Distant=!OnSite || ToPad;
        Step.Target=Distant?LandingPointM()*100.:AssignmentTarget(Job);
        Step.Place=Job==4?ASurveyOrbitalStation::Text(TEXT("Station.Name")).ToString():Distant && Job>0?
            Local(Body,TEXT("City"))+TEXT(", ")+SurveyAtmosphere::GetPlanet(int32(Body)).Name:
            Distant?CourseLabel().ToString():Site;
        Step.Rise=Job==4?0.:400.;
        const double Range=FVector::Dist(GetActorLocation(),Step.Target.GetValue())*.01;
        const bool Beside=OnSite && Range<(Job==0?420.:700.);
        if(Beside && bGearContact) Step.Objective=Task;
        else
        {
            const bool Office=!Distant && Site!=Local(Body,TEXT("Field")) && Site!=ExpeditionText(TEXT("Mark.Quarry")).ToString();
            Step.Objective=Office?Line(Beside?TEXT("Guide.LandOffice"):TEXT("Guide.FlyOffice"),Step.Place):
                Line(Beside?TEXT("Guide.Land"):TEXT("Guide.Fly"),Step.Place);
        }
        return Step;
    }

    if(bRiding)
    {
        Step.Objective=Line(Port->CityBound()?TEXT("Guide.ToCity"):TEXT("Guide.ToPort"));
        if(!Port->IsMoving())
        {
            Step.Target=Port->CarFrame().TransformPosition(FVector(0.,190.,275.));
            Step.Place=Line(TEXT("Guide.AtDoor"));
        }
        return Step;
    }

    const FVector Goal=bLocateShip || !OnSite?RouteToShip():AssignmentTarget(Job);
    const bool ByTrain=Port && BodyFrame==ESurveyBody::Meridian &&
        (Goal.Equals(Port->PlatformTarget(false),10.) || Goal.Equals(Port->PlatformTarget(true),10.));
    if(Goal.Equals(ShipPosition(),10.))
    {
        Step.Objective=Line(TEXT("Guide.Board"));
        if(FVector::DistSquared(GetActorLocation(),Goal)<FMath::Square(6000.)) GuideThroughHull(Step,true);
        else { Step.Target=Goal; Step.Place=Line(TEXT("Guide.AtShip")); Step.Rise=520.; }
        return Step;
    }
    if(ByTrain)
    {
        const bool City=Goal.Equals(Port->PlatformTarget(true),10.);
        Step.Objective=Line(City?TEXT("Guide.ToPort"):TEXT("Guide.ToCity"));
        Step.Place=Line(TEXT("Guide.AtExpress"));
        Step.Rise=35.;
    }
    else { Step.Objective=Task; Step.Place=Site; Step.Rise=Job==0 && QuarryCommission.bAccepted && !QuarryCommission.bObserved?160.:25.; }
    if(Job==0 && QuarryCommission.bAccepted && QuarryCommission.bObserved && !QuarryCommission.bHasCore)
        Step.Place=ExpeditionText(TEXT("Mark.Core")).ToString();
    Step.Target=Goal;
    if(Aboard) GuideThroughHull(Step,false);
    return Step;
}

void ASurveyPawn::FlightPrompts(const FGuideStep& Step,FGuidePrompts& Out) const
{
    if(PilotLog.bPropulsionDisabled) { Out.Add(Line(TEXT("Flight.Recover"))); return; }
    if(bGroundWarning) { Out.Add(Line(TEXT("Fly.Brake"))); return; }
    if(SystemFlight.InTransfer())
    {
        if(SystemFlight.Drive==ESurveyDrive::Coast && SystemFlight.bCoursePlotted) Out.Add(Line(TEXT("Fly.Cruise")));
        else if(SystemFlight.Drive==ESurveyDrive::Coast) Out.Add(Line(TEXT("Fly.Course")));
        return;
    }
    const FVector P=GetActorLocation(),Up=SurveySystem::LocalCm(BodyFrame,P,GetWorld()).GetSafeNormal();
    const double Clearance=HullClearanceM(),Speed=SystemFlight.VelocityMS.Size();
    const bool Away=SystemFlight.bCoursePlotted && (SystemFlight.Course!=BodyFrame || Station.bCourse);
    const double Range=Step.Target.IsSet()?FVector::VectorPlaneProject(Step.Target.GetValue()-P,Up).Size()*.01:1.e9;
    if(CanLeavePilotSeat())
    {
        const bool Arrived=!Away && Step.Target.IsSet() && Range<700. && !PilotLog.CircuitLeg && PilotLog.Assignment>=0;
        Out.Add(Line(Arrived?TEXT("Board.Stand"):TEXT("Fly.Lift")));
        Out.Add(Line(Arrived?TEXT("Fly.Lift"):TEXT("Board.Stand")));
        if(PilotLog.Assignment<0 && CanStartCircuit()) Out.Add(Line(TEXT("Circuit.Start")));
        return;
    }
    const bool GearDown=Ship->Hardware.bGearDown;
    if(Away)
    {
        if(Clearance<15.) Out.Add(Line(TEXT("Fly.Lift")));
        else if(GearDown) Out.Add(Line(TEXT("Fly.GearUp")));
        else if(Clearance>=SurveySystem::CruiseClearanceM) Out.Add(Line(TEXT("Fly.Cruise")));
        else
        {
            if(Pitch<12.) Out.Add(Line(TEXT("Fly.NoseUp")));
            if(PilotLog.Throttle<.35) Out.Add(Line(TEXT("Fly.Throttle")));
        }
        return;
    }
    if(Step.Target.IsSet() && !Step.bGate)
    {
        const double Closing=SystemFlight.VelocityMS.Dot((Step.Target.GetValue()-P).GetSafeNormal());
        const double Stopping=FMath::Square(Speed)/(2.*11.);
        if(Range<1.25*Stopping+110. && Speed>22. && Closing>0.) { Out.Add(Line(TEXT("Fly.Brake"))); return; }
        if(Range<650. && !GearDown) { Out.Add(Line(TEXT("Fly.GearDown"))); return; }
        if(Range<260. && GearDown)
        {
            Out.Add(Line(TEXT("Fly.Descend")));
            if(Clearance<90.) Out.Add(Line(TEXT("Fly.Fine")));
            return;
        }
    }
    else if(!Step.Target.IsSet() && VerticalSpeed<-1. && Clearance<40. && !GearDown) { Out.Add(Line(TEXT("Fly.GearDown"))); return; }
    if(Range>900. && GearDown && Clearance>9.) Out.Add(Line(TEXT("Fly.GearUp")));
    else if(Range>500. && PilotLog.Throttle<.08 && Speed<60.) Out.Add(Line(Clearance<9.?TEXT("Fly.Lift"):TEXT("Fly.Throttle")));
    if(PilotLog.CircuitLeg && Out.IsEmpty() && bGearContact) Out.Add(Line(TEXT("Circuit.Cancel")));
}

FGuidePrompts ASurveyPawn::CurrentPrompts(const FGuideStep& Step) const
{
    FGuidePrompts Out;
    auto Offer=[&Out](const FString& Hint){if(HasKey(Hint)) Out.Add(Hint);};
    if(Station.Attached())
    {
        if(Station.Access==EStationAccess::Approach)
        {
            auto Dock=[](const TCHAR* Key){return Line(Key);};
            if(!Station.bCourse && SystemFlight.bCoursePlotted) Out.Add(Dock(TEXT("Fly.Cruise")));
            else if(Station.bDeparting) Out.Add(Dock(TEXT("Fly.Course")));
            else if(Station.CanCouple()) Offer(StationAction());
            else
            {
                const FVector Error=-Station.ShipM;
                const double Side=FMath::Abs(Error.Y),Height=FMath::Abs(Error.Z);
                const bool Near=Station.ShipM.Size()<18.;
                if(Near && (Side>.45 || Height>.45))
                    Out.Add(Dock(Side>=Height?(Error.Y>0.?TEXT("Dock.Right"):TEXT("Dock.Left")):(Error.Z>0.?TEXT("Dock.Up"):TEXT("Dock.Down"))));
                else if(Error.X>1.6 || Error.X<-.45)
                    Out.Add(Dock(Error.X>0.?TEXT("Dock.Forward"):TEXT("Dock.Back")));
                else if(Station.RelativeMS.Size()>.65) Out.Add(Dock(TEXT("Fly.Brake")));
                else if(Station.AlignmentDeg()>7.) Out.Add(Dock(TEXT("Dock.Align")));
                else if(Height>Side) Out.Add(Dock(Error.Z>0.?TEXT("Dock.Up"):TEXT("Dock.Down")));
                else Out.Add(Dock(Error.Y>0.?TEXT("Dock.Right"):TEXT("Dock.Left")));
                if(Station.ClosingMS()>1. && FMath::Square(Station.ClosingMS())/12.+1.8>=Station.ShipM.Size() && !Out.Contains(Dock(TEXT("Fly.Brake"))))
                    Out.Insert(Dock(TEXT("Fly.Brake")),0);
            }
        }
        else if(Station.Access==EStationAccess::Berthed && bFlying)
        {
            const FString Release=ASurveyOrbitalStation::Text(TEXT("Action.Release")).ToString();
            const bool Leaving=Station.bLeftLock || (Station.bReadArchive && (bAtlasSubmitted || FiledCount()<4));
            Out.Add(Leaving?Release:Line(TEXT("Board.Stand")));
            Out.Add(Leaving?Line(TEXT("Board.Stand")):Release);
        }
        else Offer(StationAction());
        return Out;
    }
    if(bFlying) { FlightPrompts(Step,Out); return Out; }
    if(bRiding) { if(Port->IsMoving()) Out.Add(Line(TEXT("Express.Skip"))); return Out; }
    if(Crew.Place!=ECrewPlace::Ground) { Offer(CrewHint()); return Out; }
    if(AcquireTime>0.) return Out;
    if(const auto* Desk=NearbyDesk())
    {
        const FName Action=DeskAction(Desk->IsQuarry());
        // The marker already follows the accepted work, so the counter offers only what is left to do here.
        if(Action!=TEXT("Action.Route") || PilotLog.Assignment<0) Offer(ExpeditionText(Action).ToString());
        if(Action==TEXT("Action.Sampled") || Action==TEXT("Action.Atlas"))
            Out.Add(Line(Desk->IsVenting()?TEXT("Locker.Fill"):TEXT("Locker.Vent")));
        return Out;
    }
    if(BodyFrame!=ESurveyBody::Meridian) Offer(FieldAction());
    else
    {
        FHitResult Face;
        if(!QuarryCommission.bObserved && SightedExposure(Face)) Offer(ExpeditionText(TEXT("Action.Examine")).ToString());
        const int Stop=Port?Port->NearbyStation(GetActorLocation()):INDEX_NONE;
        if(Out.IsEmpty() && Stop!=INDEX_NONE && !Port->IsMoving() && TrainStep<0.)
        {
            if(Stop!=int(Port->CityBound())) Offer(Line(TEXT("Express.Call")));
            else if(Port->AtCarDoor(GetActorLocation())) Offer(Line(TEXT("Express.Board")));
        }
    }
    if(Out.IsEmpty()) Offer(CrewHint());
    return Out;
}

FString ASurveyPawn::PlaceName() const
{
    if(Station.Attached()) return ASurveyOrbitalStation::Text(TEXT("Station.Name")).ToString();
    if(!SurveySystem::IsLandable(BodyFrame)) return Line(TEXT("Place.Space"));
    const FString Planet=SurveyAtmosphere::GetPlanet(int32(BodyFrame)).Name;
    const FVector P=GetActorLocation();
    auto Within=[&P](FVector Q,double Metres){return FVector::DistSquared(P,Q)<FMath::Square(Metres*100.);};
    if(BodyFrame==ESurveyBody::Meridian)
    {
        if(Port && Within(Port->StationExit(false),1500.)) return Line(TEXT("Place.Port"));
        if(Port && Within(Port->StationExit(true),3000.)) return Line(TEXT("Place.Commons"));
        if(Quarry && Within(Quarry->ServicePoint(),1500.)) return ExpeditionText(TEXT("Mark.Quarry")).ToString()+TEXT(", ")+Planet;
    }
    else if(const auto* District=CurrentDistrict(); District && Within(District->PadPoint(),1500.))
        return Local(BodyFrame,TEXT("City"))+TEXT(", ")+Planet;
    return Planet;
}

FString ASurveyPawn::LocalSolarTime() const
{
    if(!SourceStar || !SurveySystem::IsLandable(BodyFrame) || Station.Attached() || SystemFlight.InTransfer()) return {};
    const FVector Centre=SurveySystem::StageCentreM(BodyFrame,GetWorld())*100.,Up=(GetActorLocation()-Centre).GetSafeNormal();
    const FVector Sun=(SourceStar->VisiblePosition()-Centre).GetSafeNormal();
    const FVector East=FVector::CrossProduct(FVector::ZAxisVector,Up).GetSafeNormal();
    if(East.IsNearlyZero()) return {};
    const FVector Meridian=FVector::CrossProduct(East,FVector::ZAxisVector);
    const double Hour=12.-FMath::Atan2(Sun.Dot(East),Sun.Dot(Meridian))*12./UE_PI;
    const int32 Minutes=FMath::RoundToInt(Hour*60.+1440.)%1440;
    return FText::FormatNamed(LogText(TEXT("Place.Time")),TEXT("time"),
        FText::FromString(FString::Printf(TEXT("%02d:%02d"),Minutes/60,Minutes%60))).ToString();
}
