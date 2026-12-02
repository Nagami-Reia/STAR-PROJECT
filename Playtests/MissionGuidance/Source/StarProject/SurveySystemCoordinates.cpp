#include "SurveySystemCoordinates.h"
#include "SurveyAtmosphereModel.h"

namespace
{
    // Fixed system coordinates in metres, with Meridian defining the inertial origin.
    const FVector3d Centres[] = {
        {0., 0., 0.},
        {235000000., 54000000., 22000000.},
        {-370000000., 132000000., 75000000.},
        {130000000., -192000000., -68000000.}
    };
    static_assert(UE_ARRAY_COUNT(Centres) == SurveyAtmosphere::PlanetCount);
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
    return uint8(Body) < UE_ARRAY_COUNT(Centres);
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

FVector3d SurveySystem::CentreM(ESurveyBody Body)
{
    return IsPlanet(Body) ? Centres[uint8(Body)] : FVector3d::ZeroVector;
}

double SurveySystem::RadiusM(ESurveyBody Body)
{
    return IsPlanet(Body) ? SurveyAtmosphere::GetPlanet(uint8(Body)).RadiusKm * 1000. : 0.;
}

FVector3d SurveySystem::LocalCm(ESurveyBody Body, const FVector3d& WorldPositionCm)
{
    return WorldPositionCm - CentreM(Body) * 100.;
}

FVector3d SurveySystem::WorldCm(ESurveyBody Body, const FVector3d& LocalPositionCm)
{
    return CentreM(Body) * 100. + LocalPositionCm;
}

ESurveyBody SurveySystem::ReferenceAt(const FVector3d& PositionM)
{
    double Closest = ReferenceHeightM;
    ESurveyBody Frame = ESurveyBody::DeepSpace;
    for (int32 I = 0; I < LandableBodies; ++I)
    {
        const auto Body = static_cast<ESurveyBody>(I);
        const double Height = FVector3d::Distance(PositionM, CentreM(Body)) - RadiusM(Body);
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
        !VelocityMS.ContainsNaN() && CabinUp.IsUnit(.001);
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
        const FVector3d Radial = Flight.PositionM - CentreM(Frame);
        const double Radius = RadiusM(Frame);
        const double Height = Radial.Size() - Radius;
        const FVector3d Up = Radial.GetSafeNormal();
        double GuidanceRange=Range,ClearRadius=Radius+ArrivalClearanceM*.5;
        if (ReferenceAt(TargetM)==Frame)
        {
            const FVector3d TargetRadial=TargetM-CentreM(Frame),TargetUp=TargetRadial.GetSafeNormal();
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
