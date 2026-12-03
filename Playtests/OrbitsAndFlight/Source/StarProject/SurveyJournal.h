#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "SurveySystemCoordinates.h"
#include "SurveyOrbitalFrame.h"
#include "SurveyLaunch.h"
#include "SurveyAirframe.h"
#include "PortFlightLog.h"
#include "StationPowerWatch.h"
#include "SurveyJournal.generated.h"

USTRUCT()
struct FSurveyFix
{
    GENERATED_BODY()
    UPROPERTY() FVector Direction=FVector::XAxisVector;
    UPROPERTY() double Height=0.; // cm above the current terrain mesh
    UPROPERTY() ESurveyBody Body = ESurveyBody::Meridian;
    UPROPERTY() FVector SpacePositionM = FVector::ZeroVector;
    FVector Resolve(const UWorld* World=nullptr) const;
    static FSurveyFix At(const FVector& Position, ESurveyBody Frame = ESurveyBody::Meridian, const UWorld* World=nullptr);
    bool Valid() const;
};
USTRUCT()
struct FSurveyMark
{
    GENERATED_BODY()
    UPROPERTY() FString Name;
    UPROPERTY() FSurveyFix Fix;
    UPROPERTY() FString Source;
};

UENUM()
enum class EQuarryFinding : uint8
{
    Unfiled,
    ColumnarBasalt
};

USTRUCT()
struct FQuarryCommission
{
    GENERATED_BODY()

    UPROPERTY() bool bAccepted = false;
    UPROPERTY() bool bObserved = false;
    UPROPERTY() bool bHasCore = false;
    UPROPERTY() FSurveyFix Exposure;
    UPROPERTY() FSurveyFix SampleCounter;
    UPROPERTY() EQuarryFinding Finding = EQuarryFinding::Unfiled;

    bool CanFile() const { return bAccepted && bObserved && bHasCore && !IsFiled(); }
    bool IsFiled() const { return Finding == EQuarryFinding::ColumnarBasalt; }
    bool Valid() const;
};

UENUM()
enum class EFieldExposure : uint8 { CutA, CutB, IceRockContact, FlowOverlap };

UENUM()
enum class EFieldFinding : uint8 { Open, ProspectA, ProspectB, MappedContact, SmoothFlowFirst, RidgedFlowFirst };

USTRUCT()
struct FFieldObservation
{
    GENERATED_BODY()
    UPROPERTY() FSurveyFix Site;
    UPROPERTY() EFieldExposure Exposure=EFieldExposure::CutA;
    UPROPERTY() double IronMassPercent=0.;
};

USTRUCT()
struct FFieldInvestigation
{
    GENERATED_BODY()
    UPROPERTY() ESurveyBody Body=ESurveyBody::Ferrum;
    UPROPERTY() bool bAccepted=false;
    UPROPERTY() TArray<FFieldObservation> Observations;
    UPROPERTY() EFieldFinding Finding=EFieldFinding::Open;

    const FFieldObservation* Reading(EFieldExposure Exposure) const;
    double ContactDistanceM() const;
    bool EvidenceComplete() const;
    bool Record(const FFieldObservation& Observation);
    bool File(EFieldFinding Choice);
    bool IsFiled() const { return Finding!=EFieldFinding::Open; }
    bool Valid() const;
private:
    bool Supports(EFieldFinding Choice) const;
};

USTRUCT()
struct FWeatherLog
{
    GENERATED_BODY()
    UPROPERTY() double Elapsed = 0.;
    UPROPERTY() double ClimateRemainder = 0.;
    UPROPERTY() TArray<double> Columns;
    UPROPERTY() TArray<double> MineDust;
    UPROPERTY() bool bReadVisibility = false;
    bool Valid() const;
};

USTRUCT()
struct FSurveyPilotLog
{
    GENERATED_BODY()
    UPROPERTY() double PropellantKg=SurveyLaunch::TankKg;
    UPROPERTY() FSurveyAirframe Airframe;
    UPROPERTY() double Throttle=0.;
    UPROPERTY() bool bBoost=false;
    UPROPERTY() FVector HullUp=FVector::ZeroVector;
    UPROPERTY() FVector Spin=FVector::ZeroVector;
    UPROPERTY() bool bChase=false;
    UPROPERTY() bool bAssistOff=false;
    UPROPERTY() bool bPropulsionDisabled=false;
    UPROPERTY() double GearExtension=1.;
    UPROPERTY() double StairExtension=1.;
    UPROPERTY() bool bGearDown=true;
    UPROPERTY() int32 CircuitLeg=0;
    UPROPERTY() bool bCircuitFiled=false;
    UPROPERTY() int32 Assignment=INDEX_NONE;
};

UENUM()
enum class ECrewPlace : uint8 { Ground, Stairs, Cabin, Pilot, Gangway };

USTRUCT()
struct FSurveyCrewLog
{
    GENERATED_BODY()
    UPROPERTY() ECrewPlace Place=ECrewPlace::Ground;
    UPROPERTY() double Stair=0.;
    UPROPERTY() double Hatch=0.;
    UPROPERTY() double CabinPa=101325.;
    UPROPERTY() double Seat=0.;
    UPROPERTY() FVector DeckFeet=FVector(87.5,150.,-29.);
    UPROPERTY() bool bShoulder=true;
    UPROPERTY() double JumpReturnSeconds=0.;
    UPROPERTY() bool bOpening=true;
    UPROPERTY() bool bLeaving=false;
    bool Valid() const;
};

UCLASS()
class USurveyJournal : public USaveGame
{
    GENERATED_BODY()
public:
    static constexpr int32 CurrentVersion = 21;
    // Old archives may omit properties equal to their original class defaults.
    UPROPERTY() int32 Version=1;
    UPROPERTY() double EpochSeconds=0.;
    void MigrateOrbitalCoordinates();
    bool bConvertedLegacyCoordinates=false;
    UPROPERTY() FSurveyPilotLog PilotLog;
    UPROPERTY() FPortFlightLog PortFlight;
    UPROPERTY() FStationPowerWatch PowerWatch;
    UPROPERTY() FSurveyCrewLog Crew;
    UPROPERTY() bool bTrainRecorded=false;
    UPROPERTY() bool bTrainCityBound=false;
    UPROPERTY() bool bPassenger=false;
    UPROPERTY() double TrainProgress=1.;
    UPROPERTY() FString Planet=TEXT("Survey-01");
    UPROPERTY() int64 Generation=0;
    UPROPERTY() FSurveyFix Pilot;
    UPROPERTY() FSurveyFix Vessel;
    UPROPERTY() FVector Forward=FVector::YAxisVector;
    UPROPERTY() FVector ShipForward=FVector::YAxisVector;
    UPROPERTY() double Pitch=0.;
    UPROPERTY() bool Flying=false;
    UPROPERTY() bool PilotLanded=true;
    UPROPERTY() bool VesselLanded=true;
    UPROPERTY() TArray<FSurveyMark> Marks;
    UPROPERTY() int32 Destination=0;
    UPROPERTY() bool bLocateShip=false;
    UPROPERTY() FQuarryCommission QuarryCommission;
    UPROPERTY() TArray<FFieldInvestigation> Investigations;
    UPROPERTY() FSurveySystemFlight SystemFlight;
    UPROPERTY() FStationVisit Station;
    UPROPERTY() FWeatherLog Weather;
    UPROPERTY() bool bAtlasSubmitted=false;
    UPROPERTY() bool bArchivistSpeaking=false;
    FQuarryCommission RestoreCommission() const;
    bool Valid() const;
    bool WriteSlot(const FString& Slot);
    static USurveyJournal* ReadSlot(const FString& Slot);
    static USurveyJournal* ReadNewest(const FString& Profile, bool& bDamaged);
    static bool ResetProfile(const FString& Profile);
    static bool PreserveDamagedSlots(const FString& Profile);
};
