#include "SurveyMode.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyOrbitalStation.h"
#include "SurveyPort.h"
#include "SurveyTerrain.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

namespace
{
constexpr double ReleaseRadius=15.e5; // centimetres


FVector RouteDirection(FVector From,FVector To)
{
    const FVector Track=To-From;
    if(Track.IsNearlyZero()) return FVector::ZeroVector;
    const FVector Up=From.GetSafeNormal(), TargetUp=To.GetSafeNormal();
    const FVector Closest=From+Track*FMath::Clamp(-From.Dot(Track)/Track.SizeSquared(),0.,1.);
    const double Angle=FMath::Acos(FMath::Clamp(Up.Dot(TargetUp),-1.,1.));
    const double Shell=SurveyTerrain::MeanRadius+20.e5;
    // Long chord routes can cut through the planet. Climb first, then follow
    // short great-circle segments until a direct approach clears the surface.
    if(Closest.Size()<Shell && Angle*SurveyTerrain::MeanRadius>10.e5)
    {
        if(From.Size()<Shell-1.e5) return Up;
        FVector Tangent=FVector::VectorPlaneProject(TargetUp,Up).GetSafeNormal();
        if(Tangent.IsNearlyZero()){FVector Spare;Up.FindBestAxisVectors(Tangent,Spare);}
        const double Lead=FMath::Min(Angle,.025);
        const FVector Waypoint=(Up*FMath::Cos(Lead)+Tangent*FMath::Sin(Lead))*FMath::Max(From.Size(),Shell);
        return (Waypoint-From).GetSafeNormal();
    }
    return Track.GetSafeNormal();
}
}

double ASurveyPawn::CruiseLimitMS(double AltitudeM)
{
    const auto& Planet=SurveyAtmosphere::GetPlanet(0);
    static const double SeaPressure=SurveyAtmosphere::Sample(Planet,0.).PressurePa;
    const double Pressure=SurveyAtmosphere::Sample(Planet,FMath::Max(0.,AltitudeM)).PressurePa;
    return FMath::Lerp(1000.,290.,FMath::Clamp(Pressure/SeaPressure,0.,1.));
}

FVector ASurveyPawn::BeaconPosition(int Beacon) const
{
    if(Beacon==CityBeacon && IsValid(Port)) return Port->StationExit(true);
    if(Beacon==StationBeacon && IsValid(OrbitalStation)) return OrbitalStation->GetActorLocation();
    return FVector::ZeroVector;
}

bool ASurveyPawn::QuantumAltitudeClear() const
{
    return ShipPosition().Size()>=SurveyTerrain::MeanRadius+QuantumFloorKm*1.e5;
}

bool ASurveyPawn::BeaconAligned() const
{
    const FVector Direction=(BeaconPosition(DriveTarget)-ShipPosition()).GetSafeNormal();
    return Ship->GetActorForwardVector().Dot(Direction)>=FMath::Cos(FMath::DegreesToRadians(3.));
}

int ASurveyPawn::DisplayBeacon() const
{
    if(DrivePhase!=EQuantumPhase::Idle) return DriveTarget;
    if(Destination==CityBeacon || Destination==StationBeacon) return Destination;
    return NextQuantumBeacon();
}

int ASurveyPawn::NextQuantumBeacon() const
{
    const FVector City=BeaconPosition(CityBeacon),Station=BeaconPosition(StationBeacon);
    int Target=Destination;
    const FVector P=ShipPosition();
    if(Target!=CityBeacon && Target!=StationBeacon) Target=FVector::DistSquared(P,City)<FVector::DistSquared(P,Station)?StationBeacon:CityBeacon;
    if(FVector::Dist(P,BeaconPosition(Target))<=ReleaseRadius+100. ||
        (Target==LastArrival && FVector::Dist(P,BeaconPosition(Target))<30.e5))
        Target=Target==CityBeacon?StationBeacon:CityBeacon;
    return Target;
}

void ASurveyPawn::StopQuantum()
{
    DrivePhase=EQuantumPhase::Idle;
    DriveTime=0.;
    DriveTarget=INDEX_NONE;
    HoldB=0.;
    CalibrationTime=HoldLaunch=0.;
    bLaunchArmed=false;
}

bool ASurveyPawn::TickQuantum(APlayerController& PC,float Dt)
{
    const bool Held=PC.IsInputKeyDown(EKeys::B);
    if(!Held){HoldB=0.;bHoldConsumed=false;}
    if(!bFlying){StopQuantum();return false;}
    if(Held && !bHoldConsumed && (HoldB+=Dt)>=1.)
    {
        bHoldConsumed=true;
        if(DrivePhase!=EQuantumPhase::Idle)
        {
            StopQuantum();
            Report(TEXT("Quantum drive cancelled"));
            return false;
        }
        const FVector City=BeaconPosition(CityBeacon), Station=BeaconPosition(StationBeacon);
        if(City.IsNearlyZero() || Station.IsNearlyZero()){Report(TEXT("Beacon signal unavailable"));return false;}
        DriveTarget=NextQuantumBeacon();
        DrivePhase=EQuantumPhase::Calibrating;
        DriveTime=0.;
    }
    if(DrivePhase==EQuantumPhase::Idle) return false;
    const FVector Target=BeaconPosition(DriveTarget);
    if(Target.IsNearlyZero()){StopQuantum();Report(TEXT("Beacon signal lost"));return false;}
    if(DrivePhase!=EQuantumPhase::Travelling && !QuantumAltitudeClear())
    {
        HoldLaunch=0.;
        bLaunchArmed=false;
        return false;
    }
    if(DrivePhase==EQuantumPhase::Calibrating)
    {
        if(BeaconAligned()) CalibrationTime=FMath::Min(CalibrationSeconds,CalibrationTime+Dt);
        if(CalibrationTime>=CalibrationSeconds)
        {
            DrivePhase=EQuantumPhase::Ready;
            bLaunchArmed=!PC.IsInputKeyDown(EKeys::LeftMouseButton);
        }
        return false; // Keep manual flight and mouse aiming available throughout preparation.
    }
    if(DrivePhase==EQuantumPhase::Ready)
    {
        const bool HeldLaunch=PC.IsInputKeyDown(EKeys::LeftMouseButton);
        if(!HeldLaunch) bLaunchArmed=true;
        if(!HeldLaunch || !BeaconAligned() || !bLaunchArmed){HoldLaunch=0.;return false;}
        HoldLaunch+=Dt;
        if(HoldLaunch<1.) return false;
        DrivePhase=EQuantumPhase::Travelling;
        DriveTime=0.;
        DriveStartDistance=FVector::Distance(ShipPosition(),Target);
        Destination=DriveTarget;
    }

    DriveTime+=Dt;
    const FVector Start=ShipPosition();
    const double Remaining=FVector::Distance(Start,Target)-ReleaseRadius;

    const FVector Direction=RouteDirection(Start,Target);
    // Accelerate over two seconds. Limit the final approach, but keep enough
    // closing speed to intercept an orbiting beacon.
    const double Speed=FMath::Min(FMath::Lerp(2.e5,30.e5,FMath::Clamp(DriveTime/2.,0.,1.)),
        6.e5+Remaining*.6);
    const double Step=FMath::Clamp(Remaining,0.,Speed*FMath::Min(double(Dt),.1));
    const FVector End=Start+Direction*Step;
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(QuantumFlight),false,this);
    Query.AddIgnoredActor(Ship);
    if(End.Size()<SurveyTerrain::GroundRadius(End)+160. ||
        GetWorld()->SweepSingleByChannel(Hit,Start,End,FQuat::Identity,ECC_GameTraceChannel1,
            FCollisionShape::MakeSphere(160.f),Query))
    {
        StopQuantum();Report(TEXT("Quantum interrupted / route obstructed"));return true;
    }
    // Slew the cockpit down the track without a singular look-at at zenith.
    const FQuat Old=Ship->GetActorQuat();
    const FQuat Facing=FQuat::FindBetweenNormals(Old.GetForwardVector(),Direction)*Old;
    const FQuat Frame=FQuat::Slerp(Old,Facing,1.-FMath::Exp(-Dt*4.)).GetNormalized();
    SetActorLocationAndRotation(End,Frame);
    Ship->SetActorLocationAndRotation(End,Frame);
    SetDeckStatus(EDeckStatus::Flight);
    SetLaddersDeployed(false);
    FlightSpeedMS=Step/(100.*FMath::Max(double(Dt),1.e-6));
    VerticalSpeed=(End.Size()-Start.Size())/(100.*FMath::Max(double(Dt),1.e-6));
    if(FVector::Distance(End,Target)<=ReleaseRadius+10.)
    {LastArrival=DriveTarget;StopQuantum();Report(TEXT("Quantum complete / manual flight"));}
    return true;
}
