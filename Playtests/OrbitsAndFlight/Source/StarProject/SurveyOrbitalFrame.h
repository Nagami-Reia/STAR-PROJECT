#pragma once

#include "CoreMinimal.h"
#include "SurveySystemCoordinates.h"
#include "ThermalService.h"
#include "SurveyOrbitalFrame.generated.h"

UENUM()
enum class EStationAccess : uint8
{
    Away, Approach, Berthed, OuterLock, CyclingIn, Interior, CyclingOut, ReturnLock
};

USTRUCT()
struct FStationVisit
{
    GENERATED_BODY()

    UPROPERTY() double PhaseRad = .18;
    UPROPERTY() bool bCourse = false;
    UPROPERTY() EStationAccess Access = EStationAccess::Away;
    UPROPERTY() FVector ShipM = FVector::ZeroVector;
    UPROPERTY() FVector RelativeMS = FVector::ZeroVector;
    UPROPERTY() FVector WalkerM = FVector(6.4, 0., -.20);
    UPROPERTY() double ViewYaw = 0.;
    UPROPERTY() double ViewPitch = 0.;
    UPROPERTY() double ViewRoll = 0.;
    UPROPERTY() bool bBraking = false;
    UPROPERTY() bool bReadArchive = false;
    UPROPERTY() bool bLeftLock = false;
    UPROPERTY() bool bDeparting = false;
    UPROPERTY() double CycleRemaining = 0.;
    UPROPERTY() FStationHeatRejection Thermal;

    bool Attached() const { return Access != EStationAccess::Away; }
    bool OnFoot() const { return uint8(Access) >= uint8(EStationAccess::OuterLock); }
    bool Cycling() const { return Access == EStationAccess::CyclingIn || Access == EStationAccess::CyclingOut; }
    bool InLock() const;
    bool AtPanel() const;
    bool AtShipDoor() const;
    bool UseShipDoor() const;
    bool AtArchive() const;
    bool CanCouple() const;
    bool Valid() const;
    double AlignmentDeg() const;
    double ClosingMS() const;
    double LockPressurePa() const;
    void AdvanceRelative(const FVector& Thrust, bool bFine, double Dt);
    void AdvanceCycle(double Dt);
    // Hull datum pose in station coordinates (metres). Approach composes the berth with the
    // berth-relative error ShipM and attitude (ViewPitch, ViewYaw, ViewRoll); every other state is the capture pose.
    FTransform ShipPoseM() const;
    FVector ShipToStationM(const FVector& HullM) const { return ShipPoseM().TransformPosition(HullM); }
    FVector StationToShipM(const FVector& StationM) const { return ShipPoseM().InverseTransformPosition(StationM); }
    // RelativeMS is kept in berth axes; this is the same velocity in station axes.
    FVector RelativeStationMS() const;
};

namespace SurveyOrbit
{
    constexpr double AltitudeM = 350000.;
    constexpr double CycleSeconds = 4.5;
    constexpr double CabinPressurePa = 101325.;
    constexpr double InteriorPressurePa = 85000.;
    constexpr double EyeM = -.20;
    // Side-on berth. The hull lies along the station face with its starboard hatch on the lock axis.
    // BerthM maps hull coordinates (X nose, Y starboard, Z dorsal; metres, hull datum origin) into
    // station coordinates. Approach ShipM, RelativeMS and View* are errors in these berth axes.
    constexpr double BerthYawDeg = -90.;
    constexpr double BerthHeightM = .95;
    const FTransform& BerthM();
    // Handover point of a station course, as a berth-relative error (ShipM when the approach begins).
    const FVector& StagingErrorM();
    // The same handover point in station coordinates, used by the cruise intercept and course targets.
    const FVector& StagingM();
    // Station point on the berth axis ahead of the seated eye, for docking brackets and guidance.
    FVector BerthGuideM(double AheadM = 12.);
    // Conservative collision envelope of the launch in hull metres, from ArtSource/SurveyCraft/Geometry.json.
    // Includes the extended landing gear when GearExtension > 0.
    void HullEnvelopeM(TArray<FBox>& Out, double GearExtension = 1.);
    double RadiusM();
    double AngularSpeed();
    double StepPhase(double Phase,double Seconds);
    FTransform BodyFrameAt(double Phase,double Seconds);
    FTransform FrameM(double Phase,const UWorld* World=nullptr);
    FVector VelocityMS(double Phase,const FVector& LocalM,const UWorld* World=nullptr);
    bool Intercept(FSurveySystemFlight& Flight,double EndPhase,double Dt);
}
