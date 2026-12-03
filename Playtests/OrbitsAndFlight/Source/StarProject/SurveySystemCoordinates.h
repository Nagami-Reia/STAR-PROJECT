#pragma once

#include "CoreMinimal.h"
#include "SurveySystemCoordinates.generated.h"

UENUM()
enum class ESurveyBody : uint8
{
    Meridian = 0,
    Ferrum = 1,
    Rime = 2,
    Cinder = 3,
    DeepSpace = 254
};

UENUM()
enum class ESurveyDrive : uint8
{
    Local = 0,
    Cruise = 1,
    Coast = 2,
    Braking = 3
};

USTRUCT()
struct FSurveySystemFlight
{
    GENERATED_BODY()

    UPROPERTY() ESurveyDrive Drive = ESurveyDrive::Local;
    UPROPERTY() ESurveyBody Course = ESurveyBody::Ferrum;
    UPROPERTY() int32 CourseMark = INDEX_NONE;
    UPROPERTY() bool bCoursePlotted = false;
    UPROPERTY() bool bArrived = false;
    UPROPERTY() bool bViewingCityApproach=false;
    UPROPERTY() FVector PositionM = FVector::ZeroVector;
    UPROPERTY() FVector VelocityMS = FVector::ZeroVector;
    // Heliocentric state while the cruise drive or the orbital flight model is in control.
    UPROPERTY() FVector InertialM = FVector::ZeroVector;
    UPROPERTY() FVector InertialMS = FVector::ZeroVector;
    UPROPERTY() double InertialEpochS = -1.;
    UPROPERTY() bool bInertial = false;
    UPROPERTY() double DepartureRangeM = 0.;
    UPROPERTY() FVector CabinUp = FVector::XAxisVector;

    bool InTransfer() const { return Drive != ESurveyDrive::Local; }
    bool Valid() const;
};

namespace SurveySystem
{
    constexpr int32 LandableBodies = 4;
    constexpr double CruiseClearanceM = 1000.;
    constexpr double ArrivalClearanceM = 600.;

    bool IsPlanet(ESurveyBody Body);
    bool IsLandable(ESurveyBody Body);
    ESurveyBody NextBody(ESurveyBody Body);
    FVector3d DefaultLandingDirection(ESurveyBody Body);
    FIntVector StageOriginCm(ESurveyBody Body);
    FVector3d StageCentreM(ESurveyBody Body, const UWorld* World=nullptr);
    double RadiusM(ESurveyBody Body);
    FVector3d LocalCm(ESurveyBody Body, const FVector3d& WorldCm, const UWorld* World=nullptr);
    FVector3d WorldCm(ESurveyBody Body, const FVector3d& LocalCm, const UWorld* World=nullptr);
    ESurveyBody ReferenceAt(const FVector3d& SceneM, const UWorld* World=nullptr);
    double ClosingSpeed(const FVector3d& PositionM, const FVector3d& VelocityMS, const FVector3d& TargetM);
    bool AdvanceCruise(FSurveySystemFlight& Flight, const FVector3d& TargetM, double Dt);
    void AdvanceManual(FSurveySystemFlight& Flight, const FVector3d& AccelerationMS2, double Dt);
}
