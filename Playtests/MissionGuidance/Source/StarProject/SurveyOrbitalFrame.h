#pragma once

#include "CoreMinimal.h"
#include "SurveySystemCoordinates.h"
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
};

namespace SurveyOrbit
{
    constexpr double AltitudeM = 350000.;
    constexpr double CycleSeconds = 4.5;
    constexpr double CabinPressurePa = 101325.;
    constexpr double InteriorPressurePa = 85000.;
    constexpr double EyeM = -.20;
    const FVector& StagingM();
    double RadiusM();
    double AngularSpeed();
    double StepPhase(double Phase,double Seconds);
    FTransform FrameM(double Phase);
    FVector VelocityMS(double Phase,const FVector& LocalM);
    bool Intercept(FSurveySystemFlight& Flight,double EndPhase,double Dt);
}
