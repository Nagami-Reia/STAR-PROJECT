#include "SurveyOrbitalFrame.h"
#include "SurveyAtmosphereModel.h"

namespace
{
    constexpr double Inclination = .22;
    FVector OrbitNormal() { return FVector(0., -FMath::Sin(Inclination), FMath::Cos(Inclination)); }
}

const FVector& SurveyOrbit::StagingM()
{
    static const FVector Point(-88., 1.6, .65);
    return Point;
}

double SurveyOrbit::RadiusM()
{
    return SurveySystem::RadiusM(ESurveyBody::Meridian) + AltitudeM;
}

double SurveyOrbit::AngularSpeed()
{
    static const double Omega = [] {
        const double R = SurveySystem::RadiusM(ESurveyBody::Meridian), A = RadiusM();
        const double G0 = SurveyAtmosphere::GravityAtAltitude(SurveyAtmosphere::GetPlanet(0), 0.);
        return FMath::Sqrt(G0 * R * R / (A * A * A));
    }();
    return Omega;
}

double SurveyOrbit::StepPhase(double Phase,double Seconds)
{
    return FMath::UnwindRadians(Phase + Seconds * AngularSpeed());
}

FTransform SurveyOrbit::FrameM(double Phase)
{
    const double C = FMath::Cos(Phase), S = FMath::Sin(Phase);
    const FVector Up(C, S*FMath::Cos(Inclination), S*FMath::Sin(Inclination));
    const FVector Along = FVector::CrossProduct(OrbitNormal(), Up);
    return FTransform(FRotationMatrix::MakeFromZX(Up,Along).ToQuat(),
        SurveySystem::CentreM(ESurveyBody::Meridian) + Up * RadiusM());
}

FVector SurveyOrbit::VelocityMS(double Phase,const FVector& LocalM)
{
    const FVector Radius = FrameM(Phase).TransformPosition(LocalM) - SurveySystem::CentreM(ESurveyBody::Meridian);
    return FVector::CrossProduct(OrbitNormal(),Radius) * AngularSpeed();
}

bool SurveyOrbit::Intercept(FSurveySystemFlight& Flight,double EndPhase,double Dt)
{
    const double StartPhase = StepPhase(EndPhase,-Dt);
    const FVector Start = FrameM(StartPhase).TransformPosition(StagingM());
    const FVector End = FrameM(EndPhase).TransformPosition(StagingM());
    // Reuse planetary limb avoidance and the cruise acceleration envelope in the moving target's frame.
    Flight.VelocityMS -= VelocityMS(StartPhase,StagingM());
    const bool Arrived = SurveySystem::AdvanceCruise(Flight,Start,Dt);
    Flight.PositionM += End - Start;
    Flight.VelocityMS += VelocityMS(EndPhase,StagingM());
    return Arrived;
}

bool FStationVisit::InLock() const
{
    return WalkerM.X >= 4.96 && WalkerM.X <= 9.28 && FMath::Abs(WalkerM.Y) <= 2.04;
}

bool FStationVisit::AtPanel() const
{
    return InLock() && FVector2D::Distance(FVector2D(WalkerM.X,WalkerM.Y),FVector2D(8.63,1.99))<=3.15;
}

bool FStationVisit::AtShipDoor() const
{
    return InLock() && FVector2D::Distance(FVector2D(WalkerM.X,WalkerM.Y),FVector2D(4.45,0.))<=3.15;
}

bool FStationVisit::AtArchive() const
{
    return Access == EStationAccess::Interior && FVector2D::Distance(FVector2D(WalkerM.X,WalkerM.Y),FVector2D(20.6,10.2)) < 1.75;
}

bool FStationVisit::UseShipDoor() const
{
    if(!AtShipDoor() || Access==EStationAccess::Interior) return false;
    if(!AtPanel()) return true;
    const FVector2D Feet(WalkerM.X,WalkerM.Y);
    return FVector2D::DistSquared(Feet,FVector2D(4.45,0.))<FVector2D::DistSquared(Feet,FVector2D(8.63,1.99));
}

double FStationVisit::AlignmentDeg() const
{
    const double Cos = FMath::Cos(FMath::DegreesToRadians(ViewYaw)) * FMath::Cos(FMath::DegreesToRadians(ViewPitch));
    return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Cos,-1.,1.)));
}

double FStationVisit::ClosingMS() const
{
    return FVector::DotProduct(RelativeMS,(-ShipM).GetSafeNormal());
}

bool FStationVisit::CanCouple() const
{
    return Access == EStationAccess::Approach && ShipM.X <= .55 && ShipM.Size() <= 2. &&
        FVector2D(ShipM.Y,ShipM.Z).Size() <= .70 && RelativeMS.Size() <= .65 && AlignmentDeg() <= 7.;
}

void FStationVisit::AdvanceRelative(const FVector& Thrust,bool bFine,double Dt)
{
    const FVector Before = RelativeMS;
    if (bBraking)
    {
        RelativeMS -= RelativeMS.GetClampedToMaxSize(9. * Dt);
        if (RelativeMS.IsNearlyZero(.005)) { RelativeMS = FVector::ZeroVector; bBraking = false; }
    }
    else if (!Thrust.IsNearlyZero())
        RelativeMS += Thrust.GetClampedToMaxSize(1.)*(Dt*(bFine?.8:3.8));
    ShipM += (Before + RelativeMS)*(.5*Dt);
}

void FStationVisit::AdvanceCycle(double Dt)
{
    if (!Cycling()) return;
    CycleRemaining = FMath::Max(0.,CycleRemaining-Dt);
    const double Reservoir = Access==EStationAccess::CyclingIn ? SurveyOrbit::InteriorPressurePa : SurveyOrbit::CabinPressurePa;
    if (CycleRemaining == 0. && FMath::Abs(LockPressurePa()-Reservoir)<60.)
        Access = Access == EStationAccess::CyclingIn ? EStationAccess::Interior : EStationAccess::ReturnLock;
}

double FStationVisit::LockPressurePa() const
{
    using namespace SurveyOrbit;
    if(!Cycling()) return Access==EStationAccess::Interior?InteriorPressurePa:CabinPressurePa;
    const bool Inward=Access==EStationAccess::CyclingIn;
    const double Initial=Inward?CabinPressurePa:InteriorPressurePa;
    const double Reservoir=Inward?InteriorPressurePa:CabinPressurePa;
    // A regulated connection between sealed, pressurized spaces. The saved cycle time fixes its pressure exactly.
    const double Seconds=FMath::Clamp(CycleSeconds-CycleRemaining,0.,CycleSeconds);
    return Reservoir+(Initial-Reservoir)*FMath::Exp(-Seconds/.75);
}

bool FStationVisit::Valid() const
{
    return uint8(Access) <= uint8(EStationAccess::ReturnLock) && FMath::IsFinite(PhaseRad) && FMath::Abs(PhaseRad) <= PI+.00001 &&
        !ShipM.ContainsNaN() && !RelativeMS.ContainsNaN() && !WalkerM.ContainsNaN() &&
        FMath::IsFinite(ViewYaw) && FMath::Abs(ViewYaw) <= 180.001 && FMath::IsFinite(ViewPitch) && FMath::Abs(ViewPitch) <= 90.001 &&
        FMath::IsFinite(ViewRoll) && FMath::Abs(ViewRoll)<=180.001 &&
        FMath::IsFinite(CycleRemaining) && CycleRemaining >= 0. && CycleRemaining <= SurveyOrbit::CycleSeconds &&
        (Cycling() ? CycleRemaining > 0. && InLock() : CycleRemaining == 0.);
}
