#include "SurveyMode.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyOrbitalStation.h"
#include "MeridianCommsArray.h"
#include "SurveyPort.h"
#include "SurveyFreight.h"
#include "SurveySettlement.h"
#include "SurveyVessel.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "SurveyTerrain.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

namespace
{
constexpr double ReleaseRadius=15.e5; // centimetres
}

double ASurveyPawn::CruiseLimitMS(double AltitudeM)
{
    const auto& Planet=SurveyAtmosphere::GetPlanet(0);
    static const double SeaPressure=SurveyAtmosphere::Sample(Planet,0.).PressurePa;
    const double Pressure=SurveyAtmosphere::Sample(Planet,FMath::Max(0.,AltitudeM)).PressurePa;
    return FMath::Lerp(1000.,290.,FMath::Clamp(Pressure/SeaPressure,0.,1.));
}

void ASurveyPawn::BuildQuantumBeacons()
{
    QuantumBeacons.Reset();
    BeaconIdsBySource.Reset();
    // Local IDs below -1 cannot alias hangars or the player's editable journal.
    // Only stable source codes and actual waypoint fixes are written to saves.
    auto Add=[this](FString Label,FString Source,FVector Fix,int Id=INDEX_NONE,int Orbit=INDEX_NONE)
    {
        const int BeaconId=Id==INDEX_NONE?-2-QuantumBeacons.Num():Id;
        BeaconIdsBySource.Add(Source,BeaconId);
        QuantumBeacons.Add({BeaconId,MoveTemp(Label),MoveTemp(Source),Fix,Orbit});
    };
    if(Port)
    {
        Add(TEXT("Q1 / Civic Commons"),TEXT("Quantum/City"),Port->StationExit(true),CityBeacon);
        Add(TEXT("Meridian Spaceport"),TEXT("Quantum/Spaceport"),Port->PadPosition(0));
    }
    if(OrbitalStation) Add(TEXT("Q2 / Meridian Station"),TEXT("Quantum/Station"),OrbitalStation->GetActorLocation(),StationBeacon);
    if(Quarry) Add(TEXT("Quarry 04 / Core Yard"),TEXT("Quantum/Quarry04"),Quarry->ServicePoint());
    if(Exchange) Add(TEXT("Geological Exchange"),TEXT("Quantum/Exchange"),Exchange->ServicePoint());
    for(TActorIterator<ATargetPoint> It(GetWorld());It;++It)
    {
        const bool Ridge=It->GetActorLocation().Z>0.;
        Add(Ridge?TEXT("Ridge Crest"):TEXT("Impact Basin"),TEXT("Survey/")+It->GetName(),It->GetActorLocation());
    }
    if(Freight)
        for(const auto& Site:Freight->Sites())
            Add(Site.Code+TEXT(" / ")+Site.Name,TEXT("Freight/")+Site.Code,Site.Pad());
    if(OrbitSystem)for(int I=0;I<OrbitSystem->Orbits().Num();++I){
        const auto& B=OrbitSystem->Orbits()[I];
        if(B.Kind==EAtlasBody::Planet)
            Add(B.Name+TEXT(" / planetary arrival"),TEXT("Planet/")+B.Id,OrbitSystem->PrimaryFix(I,OrbitSystem->Seconds()),INDEX_NONE,I);
        else if(B.Kind==EAtlasBody::OrbitMark&&B.Primary!=INDEX_NONE)
            Add(OrbitSystem->Orbits()[B.Primary].Name+TEXT(" / ")+B.Name,TEXT("Orbit/")+B.Id,OrbitSystem->Position(I,OrbitSystem->Seconds()),INDEX_NONE,I);
        else if(auto* Array=ArrayActors.FindRef(I).Get()){
            const bool First=Array==CommsArray;
            const FString Label=First?FString(AMeridianCommsArray::BeaconLabel):FString::Printf(TEXT("Q%d / Meridian Comms Array %02d"),B.Number+2,B.Number);
            Add(Label,First?FString(AMeridianCommsArray::BeaconSource):TEXT("Orbit/")+B.Id,Array->GetActorLocation(),First?CommsBeacon:INDEX_NONE,I);
        }
    }
}

const FQuantumBeacon* ASurveyPawn::FindQuantumBeacon(int Id) const
{
    if(Id<=-2 && QuantumBeacons.IsValidIndex(-(Id+2)) && QuantumBeacons[-(Id+2)].Id==Id) return &QuantumBeacons[-(Id+2)];
    if(Id==CityBeacon || IsOrbitalBeacon(Id))
        return QuantumBeacons.FindByPredicate([Id](const FQuantumBeacon& B){return B.Id==Id;});
    return nullptr;
}

FVector ASurveyPawn::BeaconPosition(int Id) const
{
    if(Id==StationBeacon && OrbitalStation) return OrbitalStation->GetActorLocation();
    if(const auto* B=FindQuantumBeacon(Id)){
        if(OrbitSystem&&B->Orbit!=INDEX_NONE)return FutureBeacon(Id,0.);
        return B->Position;
    }
    if(Marks.IsValidIndex(Id-20))
    {
        const auto& Mark=Marks[Id-20];
        if(const int* BeaconId=BeaconIdsBySource.Find(Mark.Source))
            return BeaconPosition(*BeaconId);
        return Mark.Fix.Resolve();
    }
    return FVector::ZeroVector;
}

FVector ASurveyPawn::FutureBeacon(int Id,double Lead) const
{
    const auto* B=FindQuantumBeacon(Id);
    if(!B)return FVector::ZeroVector;
    if(!OrbitSystem||B->Orbit==INDEX_NONE)return BeaconPosition(Id);
    if(auto* Array=ArrayActors.FindRef(B->Orbit).Get())
        return Lead==0.?Array->GetActorLocation():Array->FrameAt(Array->OrbitSeconds()+Lead).GetLocation();
    const double T=OrbitSystem->Seconds()+Lead;
    return OrbitSystem->Orbits()[B->Orbit].Kind==EAtlasBody::Planet?
        OrbitSystem->PrimaryFix(B->Orbit,T):OrbitSystem->Position(B->Orbit,T);
}
bool ASurveyPawn::MeridianSignals() const
{
    if(!OrbitSystem)return true;
    const double Limit=OrbitSystem->LocalLimitCm(OrbitSystem->Meridian());
    return Limit>0.&&Ship&&ShipPosition().SizeSquared()<=Limit*Limit;
}
bool ASurveyPawn::BeaconVisible(int Id) const
{
    const auto* B=FindQuantumBeacon(Id);
    if(!B)return false;
    if(B->Orbit==INDEX_NONE||!OrbitSystem)return MeridianSignals();
    const auto& O=OrbitSystem->Orbits()[B->Orbit];
    if(O.Kind==EAtlasBody::Planet)return true;
    const double Limit=OrbitSystem->LocalLimitCm(O.Primary);
    return Ship&&Limit>0.&&FVector::DistSquared(ShipPosition(),OrbitSystem->Position(O.Primary,OrbitSystem->Seconds()))<=Limit*Limit;
}
bool ASurveyPawn::OrbitalSignal(int Id) const
{
    const auto* B=FindQuantumBeacon(Id);return IsOrbitalBeacon(Id)||(B&&B->Orbit!=INDEX_NONE);
}
void ASurveyPawn::NavigationSignals(TArray<int>& Ids) const
{
    Ids.Reset();
    for(const auto& B:QuantumBeacons)if((B.Orbit!=INDEX_NONE||IsOrbitalBeacon(B.Id)||B.Id==CityBeacon)&&BeaconVisible(B.Id))Ids.Add(B.Id);
}
int ASurveyPawn::VisibleDestination() const
{
    if(!Ship||!OrbitSystem)return Destination;
    if(const auto* B=FindQuantumBeacon(Destination)){if(BeaconVisible(B->Id))return Destination;}
    else if(Marks.IsValidIndex(Destination-20)){
        const int* Id=BeaconIdsBySource.Find(Marks[Destination-20].Source);
        if(!Id||BeaconVisible(*Id))return Destination;
    }else if(MeridianSignals())return Destination;
    const auto& P=OrbitSystem->Orbits()[OrbitSystem->NearestPlanet(ShipPosition())];
    const int* Primary=BeaconIdsBySource.Find(TEXT("Planet/")+P.Id);
    return Primary?*Primary:INDEX_NONE;
}

int ASurveyPawn::PlottedBeacon() const
{
    const int Visible=VisibleDestination();
    if(Visible!=Destination)return Visible;
    if(Destination==ASurveyOrbitalStation::StationDestination) return StationBeacon;
    if(Destination==1) return CityBeacon;
    if(FindQuantumBeacon(Destination)) return Destination;
    if(Marks.IsValidIndex(Destination-20))
        if(const int* Id=BeaconIdsBySource.Find(Marks[Destination-20].Source))return *Id;
    return INDEX_NONE;
}

void ASurveyPawn::PlotQuantumArrival()
{
    if(DriveTarget==CityBeacon || OrbitalSignal(DriveTarget)){Destination=DriveTarget;return;}
    if(const auto* B=FindQuantumBeacon(DriveTarget)) MarkPosition(B->Label,BeaconPosition(B->Id),B->Source);
}

bool ASurveyPawn::BeaconInRange(const FVector& Target) const
{
    return FVector::DistSquared(ShipPosition(),Target)>=FMath::Square(QuantumMinRangeKm*1.e5);
}

SurveyFlight::FQuantumArc ASurveyPawn::PlanQuantumRoute(FVector Start,FVector Target,double LaunchLead,double ArrivalLead) const
{
    if(OrbitSystem){
        const auto* B=FindQuantumBeacon(DriveTarget);
        if(B&&B->Orbit!=INDEX_NONE&&OrbitSystem->Orbits()[B->Orbit].Kind==EAtlasBody::Planet){
            const int To=B->Orbit,From=OrbitSystem->NearestPlanet(Start);const auto& Bodies=OrbitSystem->Orbits();
            const double Now=OrbitSystem->Seconds();
            const FVector Center=OrbitSystem->Position(From,Now),LaunchCenter=OrbitSystem->Position(From,Now+LaunchLead);
            const FVector ArrivalCenter=OrbitSystem->Position(To,Now+ArrivalLead);
            const bool Near=FVector::Dist(Start,Center)<=(Bodies[From].RadiusKm+60000.)*1.e5;
            if(Near)Start+=LaunchCenter-Center;
            if(From!=To||!Near){
                return SurveyFlight::FQuantumArc::Transfer(Start,Target,LaunchCenter,
                    Bodies[From].RadiusKm*1.e5,ArrivalCenter,Bodies[To].RadiusKm*1.e5,OrbitSystem->North(),ASurveyOrbitSystem::StarRadiusKm*1.e5);
            }
            return SurveyFlight::FQuantumArc::Planetary(Start,Target-(ArrivalCenter-LaunchCenter),LaunchCenter,Bodies[To].RadiusKm*1.e5,0.);
        }
    }
    auto Route=SurveyFlight::FQuantumArc::Plan(Start,Target,SurveyTerrain::MeanRadius,ReleaseRadius);
    if(OrbitalStation)
    {
        FVector Center,Extent;OrbitalStation->GetActorBounds(true,Center,Extent);
        Route.ClearStation(Center,Extent.Size()+25000.,OrbitalStation->GetActorForwardVector());
    }
    return Route;
}

void ASurveyPawn::PlanQuantumDeparture(const FVector& Target,double FrameRemainder)
{
    const FVector Start=ShipPosition();
    const FQuat Hull=Ship->GetActorQuat();
    const auto* Beacon=FindQuantumBeacon(DriveTarget);
    const bool Intercept=Beacon&&Beacon->Orbit!=INDEX_NONE;
    DriveAimPoint=Target;
    DriveLocalPlanet=INDEX_NONE;double LaunchLead=0.,ArrivalLead=0.;
    // A moving beacon's intercept time includes both the nose turn and the flight.
    for(int Pass=0;;++Pass)
    {
        DriveRoute=PlanQuantumRoute(Start,DriveAimPoint,LaunchLead,ArrivalLead);
        DriveAlignment=SurveyFlight::FQuantumAlignment::Plan(Hull,DriveRoute.Direction(0.));
        if(Intercept&&!DriveRoute.IsTransfer()&&OrbitSystem->Orbits()[Beacon->Orbit].Kind==EAtlasBody::Planet&&Beacon->Orbit!=OrbitSystem->Meridian()){
            DriveLocalPlanet=Beacon->Orbit;
            DriveLocalOrigin=OrbitSystem->Position(DriveLocalPlanet,OrbitSystem->Seconds()+LaunchLead);
        }
        if(!Intercept || Pass==5) break;
        const double NextLaunch=DriveAlignment.Duration-FrameRemainder,NextArrival=NextLaunch+DriveRoute.Duration;
        const FVector InterceptPoint=FutureBeacon(DriveTarget,NextArrival);
        if(InterceptPoint.Equals(DriveAimPoint,1.)&&FMath::IsNearlyEqual(LaunchLead,NextLaunch,1.e-6)&&
            FMath::IsNearlyEqual(ArrivalLead,NextArrival,1.e-6))break;
        LaunchLead=NextLaunch;ArrivalLead=NextArrival;
        DriveAimPoint=InterceptPoint;
    }
}

int ASurveyPawn::PickQuantumBeacon(int Cycle)
{
    const FTransform Frame=Ship->GetActorTransform();
    const FVector Eye=Frame.TransformPosition(SurveyVessel::SeatEye), Nose=Frame.GetUnitAxis(EAxis::X);
    if(CycledBeacon!=INDEX_NONE && Nose.Dot(CycleHeading)<FMath::Cos(FMath::DegreesToRadians(.12))) CycledBeacon=INDEX_NONE;
    struct FCandidate { int Id; int64 AngularRank; double Distance; FVector Ray; };
    TArray<FCandidate,TInlineAllocator<16>> Candidates;
    for(const FQuantumBeacon& B:QuantumBeacons)
    {
        if(!BeaconVisible(B.Id))continue;
        const FVector Delta=BeaconPosition(B.Id)-Eye;
        const double Distance=Delta.Size();
        if(Distance<=UE_SMALL_NUMBER) continue;
        const FVector Ray=Delta/Distance;
        const double Cosine=Nose.Dot(Ray);
        if(Cosine>=FMath::Cos(FMath::DegreesToRadians(3.)))
            Candidates.Add({B.Id,FMath::RoundToInt64((1.-Cosine)*1.e12),Distance,Ray});
    }
    CycleChoiceCount=0;
    if(Candidates.IsEmpty()){CycledBeacon=INDEX_NONE;return INDEX_NONE;}
    Candidates.Sort([](const FCandidate& A,const FCandidate& B){
        if(A.AngularRank!=B.AngularRank) return A.AngularRank<B.AngularRank;
        return A.Distance==B.Distance?A.Id<B.Id:A.Distance<B.Distance;
    });
    const auto Best=Candidates[0];
    // Only overlapping sights may be cycled. Sort by identity so small changes in
    // angle never reorder the wheel while the pilot inspects a dense group.
    Candidates.RemoveAll([&](const FCandidate& C){return Best.Ray.Dot(C.Ray)<FMath::Cos(FMath::DegreesToRadians(1.));});
    CycleChoiceCount=Candidates.Num();
    if(CycleChoiceCount==1){CycledBeacon=INDEX_NONE;return Best.Id;}
    if(Cycle==0 && CycledBeacon==INDEX_NONE) return Best.Id;
    Candidates.Sort([](const FCandidate& A,const FCandidate& B){return A.Id<B.Id;});
    int Index=Candidates.IndexOfByPredicate([this](const FCandidate& C){return C.Id==CycledBeacon;});
    if(!Cycle && Index==INDEX_NONE){CycledBeacon=INDEX_NONE;return Best.Id;}
    if(Index==INDEX_NONE) Index=Candidates.IndexOfByPredicate([&](const FCandidate& C){return C.Id==Best.Id;});
    if(Cycle) CycleHeading=Nose;
    CycledBeacon=Candidates[(Index+Cycle+Candidates.Num())%Candidates.Num()].Id;
    return CycledBeacon;
}

bool ASurveyPawn::QuantumAltitudeClear() const
{
    const int P=OrbitSystem?OrbitSystem->NearestPlanet(ShipPosition()):INDEX_NONE;
    if(OrbitSystem&&P!=OrbitSystem->Meridian())return OrbitSystem->HeightCm(ShipPosition(),P)>=QuantumFloorKm*1.e5;
    return ShipPosition().Size()>=SurveyTerrain::MeanRadius+QuantumFloorKm*1.e5;
}

bool ASurveyPawn::BeaconAligned() const
{
    if(DriveTarget==INDEX_NONE || AimedBeacon!=DriveTarget) return false;
    const FVector Eye=Ship->GetActorTransform().TransformPosition(SurveyVessel::SeatEye);
    const FVector Direction=(BeaconPosition(DriveTarget)-Eye).GetSafeNormal();
    return Ship->GetActorForwardVector().Dot(Direction)>=FMath::Cos(FMath::DegreesToRadians(3.));
}

int ASurveyPawn::DisplayBeacon() const
{
    if(QuantumHasControl())return BeaconVisible(DriveTarget)?DriveTarget:VisibleDestination();
    if(DrivePhase!=EQuantumPhase::Idle) return BeaconVisible(AimedBeacon)?AimedBeacon:BeaconVisible(DriveTarget)?DriveTarget:INDEX_NONE;
    const int Plotted=PlottedBeacon();
    if(Plotted!=INDEX_NONE) return Plotted;
    return NextQuantumBeacon();
}

int ASurveyPawn::NextQuantumBeacon() const
{
    if(OrbitSystem&&!MeridianSignals()){
        const auto& Planet=OrbitSystem->Orbits()[OrbitSystem->NearestPlanet(ShipPosition())];
        if(const int* Id=BeaconIdsBySource.Find(TEXT("Planet/")+Planet.Id))return *Id;
    }
    const FVector City=BeaconPosition(CityBeacon),Station=BeaconPosition(StationBeacon);
    int Target=Destination;
    const FVector P=ShipPosition();
    if(Target!=CityBeacon && !IsOrbitalBeacon(Target)) Target=FVector::DistSquared(P,City)<FVector::DistSquared(P,Station)?StationBeacon:CityBeacon;
    if(FVector::Dist(P,BeaconPosition(Target))<=ReleaseRadius+100. ||
        (Target==LastArrival && FVector::Dist(P,BeaconPosition(Target))<30.e5))
        Target=Target==CityBeacon?StationBeacon:CityBeacon;
    return Target;
}

void ASurveyPawn::StopQuantum()
{
    if(QuantumHasControl())
    {
        HullVelocity=FVector::ZeroVector;
        FlightSpeedMS=0.;
        VerticalSpeed=0.;
    }
    DrivePhase=EQuantumPhase::Idle;
    DriveTime=0.;
    DriveTarget=INDEX_NONE;
    AimedBeacon=CycledBeacon=INDEX_NONE;
    HoldB=0.;
    CalibrationTime=HoldLaunch=0.;
    bLaunchArmed=false;
}

bool ASurveyPawn::TickQuantum(bool Held,bool HeldLaunch,int Cycle,float Dt)
{
    const bool HadControl=QuantumHasControl();
    if(!Held){HoldB=0.;bHoldConsumed=false;}
    if(!bFlying && !HadControl){StopQuantum();return false;}
    if(Held && !bHoldConsumed && (HoldB+=Dt)>=1.)
    {
        bHoldConsumed=true;
        if(DrivePhase!=EQuantumPhase::Idle)
        {
            StopQuantum();
            Report(TEXT("Quantum drive cancelled"));
            return HadControl;
        }
        if(QuantumBeacons.IsEmpty()){Report(TEXT("Beacon signal unavailable"));return false;}
        DriveTarget=PlottedBeacon();
        DrivePhase=EQuantumPhase::Calibrating;
        DriveTime=0.;
    }
    if(DrivePhase==EQuantumPhase::Idle) return false;
    if(!HadControl)
    {
        if(DriveTarget!=INDEX_NONE&&!BeaconVisible(DriveTarget)){DriveTarget=INDEX_NONE;CalibrationTime=HoldLaunch=0.;DrivePhase=EQuantumPhase::Calibrating;}
        AimedBeacon=PickQuantumBeacon(Cycle);
        if(AimedBeacon!=INDEX_NONE && AimedBeacon!=DriveTarget && QuantumAltitudeClear() && BeaconInRange(BeaconPosition(AimedBeacon)))
        {
            DriveTarget=AimedBeacon;
            DrivePhase=EQuantumPhase::Calibrating;
            CalibrationTime=HoldLaunch=0.;
            bLaunchArmed=false;
        }
        if(DriveTarget==INDEX_NONE) return false;
    }
    const FVector Target=BeaconPosition(DriveTarget);
    if(Target.IsNearlyZero()){StopQuantum();Report(TEXT("Beacon signal lost"));return HadControl;}
    if(!HadControl && (!QuantumAltitudeClear() || !BeaconInRange(Target)))
    {
        CalibrationTime=HoldLaunch=0.; bLaunchArmed=false;
        DrivePhase=EQuantumPhase::Calibrating;
        return false;
    }
    if(DrivePhase==EQuantumPhase::Calibrating)
    {
        if(BeaconAligned()) CalibrationTime=FMath::Min(CalibrationSeconds,CalibrationTime+Dt);
        if(CalibrationTime>=CalibrationSeconds)
        {
            DrivePhase=EQuantumPhase::Ready;
            bLaunchArmed=!HeldLaunch;
        }
        return false; // Keep manual flight and mouse aiming available throughout preparation.
    }
    double Remaining=Dt;
    if(DrivePhase==EQuantumPhase::Ready)
    {
        if(!HeldLaunch) bLaunchArmed=true;
        if(!HeldLaunch || !BeaconAligned() || !bLaunchArmed){HoldLaunch=0.;return false;}
        HoldLaunch+=Dt;
        if(HoldLaunch<1.) return false;
        Remaining=HoldLaunch-1.;
        PlanQuantumDeparture(Target,Remaining);
        DrivePhase=EQuantumPhase::Aligning;
        DriveTime=0.;
        HullVelocity=FVector::ZeroVector;
        FlightSpeedMS=VerticalSpeed=0.;
        RollRate=0.;
        MouseBank=0.;
        PlotQuantumArrival();
    }
    if(DrivePhase==EQuantumPhase::Aligning)
    {
        const double UntilAligned=DriveAlignment.Duration-DriveTime;
        DriveTime=FMath::Min(DriveTime+Remaining,DriveAlignment.Duration);
        const FQuat Frame=DriveAlignment.Attitude(DriveTime);
        Ship->SetActorRotation(Frame);
        if(bFlying) SetActorLocationAndRotation(ShipPosition(),Frame);
        if(Remaining<UntilAligned) return true;
        Remaining-=UntilAligned;
        DrivePhase=EQuantumPhase::Travelling;
        DriveTime=0.;
    }

    const double Previous=DriveTime;
    DriveTime=FMath::Min(DriveTime+Remaining,DriveRoute.Duration);
    // Lead the moving antenna. Blend the small residual to its actual release-time
    // position without changing the departure tangent or the 15 km release shell.
    const auto* Moving=FindQuantumBeacon(DriveTarget);
    const bool Intercept=Moving&&Moving->Orbit!=INDEX_NONE;
    const double Lead=DriveRoute.Duration-DriveTime;
    const bool LocalFrame=DriveLocalPlanet!=INDEX_NONE;
    const FVector Predicted=LocalFrame?DriveRoute.End+OrbitSystem->Position(DriveLocalPlanet,OrbitSystem->Seconds()+Lead)-DriveLocalOrigin:DriveAimPoint;
    const FVector Correction=Intercept?FutureBeacon(DriveTarget,Lead)-Predicted:FVector::ZeroVector;
    FVector End=ShipPosition();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(QuantumFlight),false,this);
    Query.AddIgnoredActor(Ship);
    // Sweep sub-arcs even after a long frame. A chord across a planet is not a flight path.
    const int32 Steps=FMath::Max(1,FMath::CeilToInt((DriveTime-Previous)*30.));
    double Sample=Previous/DriveRoute.Duration;
    for(int32 I=1;I<=Steps;++I)
    {
      const double Stop=FMath::Lerp(Previous,DriveTime,double(I)/Steps)/DriveRoute.Duration;
      while(Sample<Stop){
        const double Fraction=FMath::Min(Stop,DriveRoute.NextCorner(Sample));
        const FVector Center=LocalFrame?OrbitSystem->Position(DriveLocalPlanet,OrbitSystem->Seconds()+DriveRoute.Duration*Fraction-DriveTime):FVector::ZeroVector;
        const FVector Next=DriveRoute.Position(Fraction)+Correction*FMath::SmoothStep(0.,1.,Fraction)+(LocalFrame?Center-DriveLocalOrigin:FVector::ZeroVector);
        FHitResult Hit;
        const double Clearance=LocalFrame?(Next-Center).Size()-OrbitSystem->Orbits()[DriveLocalPlanet].RadiusKm*1.e5:GroundClearanceAt(Next);
        if(Clearance<160. ||
            (FMath::Min(Next.Size(),End.Size())<6000.e5&&!Next.Equals(End,.01) && GetWorld()->SweepSingleByChannel(Hit,End,Next,FQuat::Identity,
                ECC_GameTraceChannel1,FCollisionShape::MakeSphere(160.f),Query)))
        {
            StopQuantum();Report(TEXT("Quantum interrupted / route obstructed"));return true;
        }
        End=Next;Sample=Fraction;
      }
    }
    const double Fraction=DriveTime/DriveRoute.Duration;
    const FVector Velocity=(DriveRoute.Direction(Fraction)*DriveRoute.LengthCm()+Correction*(6.*Fraction*(1.-Fraction)))/DriveRoute.Duration;
    HullVelocity=Velocity;
    const FQuat Old=Ship->GetActorQuat();
    const FQuat Frame=(FQuat::FindBetweenNormals(Old.GetForwardVector(),Velocity.GetSafeNormal())*Old).GetNormalized();
    Ship->SetActorLocationAndRotation(End,Frame);
    if(bFlying) SetActorLocationAndRotation(End,Frame);
    SetDeckStatus(EDeckStatus::Flight);
    FlightSpeedMS=Velocity.Size()*.01;
    VerticalSpeed=Velocity.Dot((End-PlanetCenterAt(End)).GetSafeNormal())*.01;
    if(DriveTime>=DriveRoute.Duration)
    {
        LastArrival=DriveTarget;StopQuantum();Report(TEXT("Quantum complete / manual flight"));
    }
    return true;
}
