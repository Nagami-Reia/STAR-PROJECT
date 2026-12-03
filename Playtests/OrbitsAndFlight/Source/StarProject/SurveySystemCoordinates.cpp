#include "SurveySystemCoordinates.h"
#include "SurveyAtmosphereModel.h"
#include "Engine/World.h"
#include "SurveyScene.h"

namespace
{
    // Legacy construction coordinates are read by old journals and geometry-only tools.
    // Each live surface is drawn in its own body-fixed frame with its centre at zero.
    const FIntVector StageOrigins[] = {
        {0,0,0}, {2050000000,2050000000,1600000000},
        {-1800000000,1700000000,-1800000000}, {-1900000000,-1800000000,1800000000}
    };
    static_assert(UE_ARRAY_COUNT(StageOrigins) == SurveyAtmosphere::PlanetCount);
    constexpr double ReferenceHeightM = 12000000.;
    constexpr double CruiseSpeedMS = 3000000.;
    constexpr double DriveAccelerationMS2 = 550000.;
    constexpr double ApproachDecelerationMS2 = DriveAccelerationMS2 * .40;

    FVector3d Accelerate(const FVector3d& Velocity, const FVector3d& Desired, double MaxChange)
    {
        return Velocity + (Desired - Velocity).GetClampedToMaxSize(MaxChange);
    }
}

bool SurveySystem::IsPlanet(ESurveyBody Body)
{
    return uint8(Body) < UE_ARRAY_COUNT(StageOrigins);
}

bool SurveySystem::IsLandable(ESurveyBody Body)
{
    return uint8(Body) < LandableBodies;
}

ESurveyBody SurveySystem::NextBody(ESurveyBody Body)
{
    return IsLandable(Body) ? static_cast<ESurveyBody>((uint8(Body)+1)%LandableBodies) : ESurveyBody::Meridian;
}

FVector3d SurveySystem::DefaultLandingDirection(ESurveyBody Body)
{
    if (Body==ESurveyBody::Ferrum) return -FVector3d::XAxisVector;
    if (Body==ESurveyBody::Cinder) return FVector3d::YAxisVector;
    return FVector3d::XAxisVector;
}

FIntVector SurveySystem::StageOriginCm(ESurveyBody Body)
{
    return IsPlanet(Body) ? StageOrigins[uint8(Body)] : FIntVector::ZeroValue;
}

FVector3d SurveySystem::StageCentreM(ESurveyBody Body, const UWorld* World)
{
    return World ? FVector3d::ZeroVector : FVector3d(StageOriginCm(Body))*.01;
}

double SurveySystem::RadiusM(ESurveyBody Body)
{
    return IsPlanet(Body) ? SurveyAtmosphere::GetPlanet(uint8(Body)).RadiusKm * 1000. : 0.;
}

FVector3d SurveySystem::LocalCm(ESurveyBody Body, const FVector3d& WorldPositionCm, const UWorld* World)
{
    return WorldPositionCm - StageCentreM(Body,World) * 100.;
}

FVector3d SurveySystem::WorldCm(ESurveyBody Body, const FVector3d& LocalPositionCm, const UWorld* World)
{
    return StageCentreM(Body,World) * 100. + LocalPositionCm;
}

ESurveyBody SurveySystem::ReferenceAt(const FVector3d& PositionM, const UWorld* World)
{
    if(World)
    {
        const auto* Scene=World->GetSubsystem<USurveyScene>();
        if(!Scene || !IsLandable(Scene->Resident)) return ESurveyBody::DeepSpace;
        return PositionM.Size()-RadiusM(Scene->Resident)<ReferenceHeightM ? Scene->Resident : ESurveyBody::DeepSpace;
    }
    double Closest = ReferenceHeightM;
    ESurveyBody Frame = ESurveyBody::DeepSpace;
    for (int32 I = 0; I < LandableBodies; ++I)
    {
        const auto Body = static_cast<ESurveyBody>(I);
        const double Height = FVector3d::Distance(PositionM, StageCentreM(Body,World)) - RadiusM(Body);
        if (Height < Closest) { Closest = Height; Frame = Body; }
    }
    return Frame;
}

double SurveySystem::ClosingSpeed(const FVector3d& PositionM, const FVector3d& VelocityMS, const FVector3d& TargetM)
{
    return FVector3d::DotProduct(VelocityMS, (TargetM - PositionM).GetSafeNormal());
}

bool FSurveySystemFlight::Valid() const
{
    return uint8(Drive) <= uint8(ESurveyDrive::Braking) && SurveySystem::IsLandable(Course) &&
        (Drive != ESurveyDrive::Cruise || bCoursePlotted) && !PositionM.ContainsNaN() &&
        !VelocityMS.ContainsNaN() && !InertialM.ContainsNaN() && !InertialMS.ContainsNaN() &&
        FMath::IsFinite(InertialEpochS) && InertialEpochS>=-1. && FMath::IsFinite(DepartureRangeM) && DepartureRangeM>=0. && CabinUp.IsUnit(.001);
}

bool SurveySystem::AdvanceCruise(FSurveySystemFlight& Flight, const FVector3d& TargetM, double Dt)
{
    const FVector3d ToTarget = TargetM - Flight.PositionM;
    const double Range = ToTarget.Size();
    if (Range <= 5. && Flight.VelocityMS.SizeSquared() <= FMath::Square(5.))
    {
        Flight.PositionM = TargetM;
        Flight.VelocityMS = FVector3d::ZeroVector;
        Flight.Drive = ESurveyDrive::Local;
        return true;
    }
    FVector3d Direction = ToTarget.GetSafeNormal();
    // Leave thrust available for steering and for settling into the final proportional approach.
    double Speed = FMath::Min3(CruiseSpeedMS, Range * .68, FMath::Sqrt(2. * ApproachDecelerationMS2 * Range));
    const ESurveyBody Frame = ReferenceAt(Flight.PositionM);
    if (IsPlanet(Frame))
    {
        const FVector3d Radial = Flight.PositionM - StageCentreM(Frame);
        const double Radius = RadiusM(Frame);
        const double Height = Radial.Size() - Radius;
        const FVector3d Up = Radial.GetSafeNormal();
        double GuidanceRange=Range,ClearRadius=Radius+ArrivalClearanceM*.5;
        if (ReferenceAt(TargetM)==Frame)
        {
            const FVector3d TargetRadial=TargetM-StageCentreM(Frame),TargetUp=TargetRadial.GetSafeNormal();
            const double ArcM=Radius*FMath::Atan2(FVector3d::CrossProduct(Up,TargetUp).Size(),Up.Dot(TargetUp));
            // Approach a distant site from above, including sites on the far side or below the planet's datum.
            const FVector3d Guide=ToTarget+TargetUp*FMath::Min(ArcM*.45,80000.);
            GuidanceRange=Guide.Size();
            Direction=Guide.GetSafeNormal();
            ClearRadius=FMath::Min(ClearRadius,TargetRadial.Size()-150.);
        }
        Speed = FMath::Min(Speed, FMath::Max(1800., Height * 1.15));
        // Fly around the limb when the straight chord to the destination crosses solid ground.
        const double Along = FMath::Clamp(FVector3d::DotProduct(-Radial,Direction),0.,GuidanceRange);
        if (Along > 0. && (Radial + Direction * Along).SizeSquared() < ClearRadius * ClearRadius)
        {
            FVector3d Tangent = FVector3d::VectorPlaneProject(Direction, Up).GetSafeNormal();
            if (Tangent.IsNearlyZero())
            {
                FVector3d Other;
                Up.FindBestAxisVectors(Tangent, Other);
            }
            Direction = (Tangent + Up * FMath::Clamp((Radius * .08 - Height) / (Radius * .08), 0., 1.)).GetSafeNormal();
        }
    }
    const FVector3d Previous = Flight.VelocityMS;
    Flight.VelocityMS = Accelerate(Previous, Direction * Speed, DriveAccelerationMS2 * Dt);
    const FVector3d Step = (Previous + Flight.VelocityMS) * (.5 * Dt);
    Flight.PositionM += Step;
    return false;
}

void SurveySystem::AdvanceManual(FSurveySystemFlight& Flight, const FVector3d& AccelerationMS2, double Dt)
{
    const FVector3d Previous = Flight.VelocityMS;
    if (Flight.Drive == ESurveyDrive::Braking)
    {
        Flight.VelocityMS = Accelerate(Previous, FVector3d::ZeroVector, DriveAccelerationMS2 * Dt);
        if (Flight.VelocityMS.IsNearlyZero(.01))
        {
            Flight.VelocityMS = FVector3d::ZeroVector;
            Flight.Drive = ESurveyDrive::Coast;
        }
    }
    else Flight.VelocityMS += AccelerationMS2*Dt;
    Flight.PositionM += (Previous + Flight.VelocityMS) * (.5 * Dt);
}
