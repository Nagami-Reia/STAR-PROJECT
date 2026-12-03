#include "SurveyOrbitalFrame.h"
#include "SurveyAtmosphereModel.h"
#include "SurveyDeck.h"
#include "SurveyScene.h"

namespace
{
    SurveyEphemeris::FState StationInMeridian(double Phase, double Time)
    {
        const auto Id = ESurveyBody::Meridian;
        const auto Reference = SurveyEphemeris::StationRelative(Time);
        const FVector Normal = FVector::CrossProduct(Reference.PositionM,Reference.VelocityMS).GetSafeNormal();
        const FQuat Offset(Normal,FMath::UnwindRadians(Phase-SurveyOrbit::StepPhase(.18,Time)));
        const FVector Radius = Offset.RotateVector(Reference.PositionM);
        const FVector Velocity = Offset.RotateVector(Reference.VelocityMS);
        const auto& Meridian = SurveyEphemeris::Body(Id);
        const FVector Spin = Meridian.Pole*(2.*UE_DOUBLE_PI/Meridian.PeriodS);
        const FQuat Orientation = SurveyEphemeris::BodyRotation(Id,Time);
        return {Orientation.UnrotateVector(Radius),Orientation.UnrotateVector(Velocity-FVector::CrossProduct(Spin,Radius))};
    }
}

const FTransform& SurveyOrbit::BerthM()
{
    // The starboard hatch jamb (0.875, 1.24, -0.29) lies on the lock axis Y=0 and the 11.92 m
    // wingtip stops 0.52 m short of the station fascia at X=3.99. At capture the extended
    // gear's lowest point is 31 cm above the rails on the maintenance deck.
    static const FTransform Berth(FRotator(0.,BerthYawDeg,0.).Quaternion(),FVector(-8.45,.875,BerthHeightM));
    return Berth;
}

const FVector& SurveyOrbit::StagingErrorM()
{
    // 88 m astern of the capture point, offset to port (away from the station face) and above it.
    static const FVector Error(-88., -1.6, .65);
    return Error;
}

const FVector& SurveyOrbit::StagingM()
{
    static const FVector Point = BerthM().TransformPosition(StagingErrorM());
    return Point;
}

FVector SurveyOrbit::BerthGuideM(double AheadM)
{
    return BerthM().TransformPosition(USurveyDeck::PilotEyeCm()*.01+FVector::ForwardVector*AheadM);
}

void SurveyOrbit::HullEnvelopeM(TArray<FBox>& Out,double GearExtension)
{
    auto Add=[&Out](double X0,double X1,double Y0,double Y1,double Z0,double Z1)
    {
        Out.Emplace(FVector(X0,Y0,Z0),FVector(X1,Y1,Z1));
    };
    // Fuselage stations [x, half width, keel, crown], grouped so each box encloses its sections.
    const double Hull[][4]={{-7.41,-5.65,1.56,-.92},{-5.65,-3.55,1.88,-1.08},{-3.55,-1.30,1.94,-1.15},{-1.30,.355,1.88,-1.15},
        {.355,2.40,1.76,-1.06},{2.40,3.90,1.73,-.80},{3.90,5.55,1.49,-.69},{5.55,7.2939,1.13,-.47},{7.2939,8.2293,.58,.12}};
    const double Crown[]={1.65,1.95,2.12,2.26,2.27,2.14,1.65,1.04,.55};
    for(int I=0;I<UE_ARRAY_COUNT(Hull);++I)
        Add(Hull[I][0],Hull[I][1],-Hull[I][2],Hull[I][2],Hull[I][3],Crown[I]);
    // Pressure cupola above the cabin.
    Add(-2.39,1.49,-1.06,1.06,1.90,3.44);
    // Wing panels [semispan from, to, trailing x, leading x, lowest, highest] including the section thickness.
    const double Wing[][6]={{1.38,2.85,-2.96,-.32,.58,2.01},{2.85,5.98,-3.46,-.38,.62,2.16},
        {5.98,9.69,-3.54,-.76,1.31,2.88},{9.69,11.92,-3.32,-1.56,2.38,3.04}};
    for(const auto& W:Wing)
        for(const double Side:{-1.,1.})
            Add(W[2],W[3],Side>0.?W[0]:-W[1],Side>0.?W[1]:-W[0],W[4],W[5]);
    for(const double Side:{-1.,1.})
        Add(-1.791,-.341,Side>0.?7.048:-7.458,Side>0.?7.458:-7.048,1.306,1.716);
    if(GearExtension<=0.) return;
    // Pads and telescoping legs from the trunnions (z -0.44) to the toe plane (z -2.20).
    for(const double Side:{-1.,1.})
    {
        Add(-6.73,-5.53,Side>0.?1.03:-2.23,Side>0.?2.23:-1.03,-2.20,-1.98);
        Add(-6.25,-4.49,Side>0.?.96:-1.75,Side>0.?1.75:-.96,-2.00,-.40);
        Add(1.93,3.13,Side>0.?.91:-2.11,Side>0.?2.11:-.91,-2.20,-1.98);
        Add(.91,2.65,Side>0.?.76:-1.63,Side>0.?1.63:-.76,-2.00,-.40);
    }
}

FTransform FStationVisit::ShipPoseM() const
{
    const FTransform& Berth=SurveyOrbit::BerthM();
    if(Access!=EStationAccess::Approach) return Berth;
    return FTransform(Berth.GetRotation()*FRotator(ViewPitch,ViewYaw,ViewRoll).Quaternion(),Berth.TransformPosition(ShipM));
}

FVector FStationVisit::RelativeStationMS() const
{
    return SurveyOrbit::BerthM().TransformVectorNoScale(RelativeMS);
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
    return FMath::UnwindRadians(Phase + FMath::Fmod(Seconds*AngularSpeed(),2.*UE_DOUBLE_PI));
}

FTransform SurveyOrbit::BodyFrameAt(double Phase,double Seconds)
{
    const auto State=StationInMeridian(Phase,Seconds);
    return FTransform(FRotationMatrix::MakeFromZX(State.PositionM.GetSafeNormal(),State.VelocityMS.GetSafeNormal()).ToQuat(),State.PositionM);
}

FTransform SurveyOrbit::FrameM(double Phase,const UWorld* World)
{
    FTransform Frame=BodyFrameAt(Phase,USurveyScene::Time(World));
    Frame.AddToTranslation(SurveySystem::StageCentreM(ESurveyBody::Meridian,World));
    return Frame;
}

FVector SurveyOrbit::VelocityMS(double Phase,const FVector& LocalM,const UWorld* World)
{
    const auto State = StationInMeridian(Phase,USurveyScene::Time(World));
    const FVector Angular = FVector::CrossProduct(State.PositionM,State.VelocityMS)/State.PositionM.SizeSquared();
    return State.VelocityMS+FVector::CrossProduct(Angular,FrameM(Phase,World).TransformVectorNoScale(LocalM));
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
    const FQuat Relative=FRotator(ViewPitch,ViewYaw,ViewRoll).Quaternion();
    return FMath::RadiansToDegrees(2.*FMath::Acos(FMath::Min(1.,FMath::Abs(Relative.W))));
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
    return Thermal.Valid() && uint8(Access) <= uint8(EStationAccess::ReturnLock) && FMath::IsFinite(PhaseRad) && FMath::Abs(PhaseRad) <= PI+.00001 &&
        !ShipM.ContainsNaN() && !RelativeMS.ContainsNaN() && !WalkerM.ContainsNaN() &&
        FMath::IsFinite(ViewYaw) && FMath::Abs(ViewYaw) <= 180.001 && FMath::IsFinite(ViewPitch) && FMath::Abs(ViewPitch) <= 90.001 &&
        FMath::IsFinite(ViewRoll) && FMath::Abs(ViewRoll)<=180.001 &&
        FMath::IsFinite(CycleRemaining) && CycleRemaining >= 0. && CycleRemaining <= SurveyOrbit::CycleSeconds &&
        (Cycling() ? CycleRemaining > 0. && InLock() : CycleRemaining == 0.);
}
