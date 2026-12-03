#pragma once
#include "CoreMinimal.h"
#include "SurveySystemCoordinates.h"
#include "FieldDispatch.h"
#include "AirCover.h"
#include "PortFlightLog.generated.h"

UENUM()
enum class EPortContract : uint8 { Express, Redbank, Circuit, ColdChain, ShelfSurvey, GlassTide };
UENUM()
enum class EPortFlightPhase : uint8 { Off, Dispatch, Flying, Safe, Missed };

USTRUCT()
struct FPortTrafficState
{
    GENERATED_BODY()
    UPROPERTY() FVector PositionM=FVector::ZeroVector;
    UPROPERTY() FVector VelocityMS=FVector::ZeroVector;
    UPROPERTY() FVector AnglesDeg=FVector::ZeroVector;
    UPROPERTY() double FuelKg=0.;
};

USTRUCT()
struct FPortFlightLog
{
    GENERATED_BODY()
    UPROPERTY() EPortFlightPhase Phase=EPortFlightPhase::Off;
    UPROPERTY() EPortContract Contract=EPortContract::Express;
    UPROPERTY() ESurveyBody Body=ESurveyBody::Meridian;
    UPROPERTY() int32 Completed=0;
    UPROPERTY() int32 Difficulty=1;
    UPROPERTY() int32 Leg=0;
    UPROPERTY() int32 Rig=0;
    UPROPERTY() int32 Traffic=4;
    UPROPERTY() int32 Pulses=0;
    UPROPERTY() int32 RouteEdition=0;
    UPROPERTY() TArray<FPortTrafficState> NearbyTraffic;
    UPROPERTY() FFieldDispatch Samples;
    UPROPERTY() FAirCover Air;
    UPROPERTY() FVector PositionM=FVector::ZeroVector;
    UPROPERTY() FVector VelocityMS=FVector::ZeroVector;
    UPROPERTY() double Yaw=0.;
    UPROPERTY() double Pitch=0.;
    UPROPERTY() double Bank=0.;
    UPROPERTY() double Throttle=.42;
    UPROPERTY() double Seconds=0.;
    UPROPERTY() double LegSeconds=0.;
    UPROPERTY() double Integrity=1.;
    UPROPERTY() double Link=0.;
    UPROPERTY() double Recharge=1.;
    UPROPERTY() double CheckpointIntegrity=1.;
    UPROPERTY() double FuelKg=0.;
    UPROPERTY() double CheckpointFuelKg=0.;
    UPROPERTY() double HullContactKJ=0.;
    UPROPERTY() int32 HullContactCount=0;
    UPROPERTY() bool bRouteAssist=true;
    UPROPERTY() bool bChase=true;
    UPROPERTY() bool bWingAtRelay=false;
    UPROPERTY() bool bMouseAim=true;
    UPROPERTY() bool bReleasedClaim=false;
    UPROPERTY() bool bGearDown=false;
    bool Valid() const;
    void SupplyLegacyTanks();
    bool InFlight() const { return Phase==EPortFlightPhase::Flying; }
    bool DispatchOpen() const { return Phase!=EPortFlightPhase::Off; }
    double Deadline() const;
    double RequiredLink() const;
    // Keep the reflected contract identifier for journals from releases 20 through 22.
    bool IsAirCover() const {return Contract==EPortContract::GlassTide;}
    void MigrateAirCover();
    void AdvanceAirCover(double Dt,bool Airborne,bool InFrame);
    bool IsFieldWork() const {return Contract==EPortContract::ColdChain || Contract==EPortContract::ShelfSurvey;}
    double ServiceRange() const { return IsFieldWork()?18.:RouteEdition && Contract==EPortContract::Redbank?32.:105.; }
    void AdvanceField(double Dt,bool Holding,bool Steady,int ShelfChoice);
    void Start(EPortContract NewContract,ESurveyBody NewBody,bool Retry);
    void AdvanceLink(double Dt,bool Holding,bool Inside);
    bool ReleasePulse(bool Inside);
};

namespace PortFlight
{
    EPortContract LocalContract(ESurveyBody Body);
    const TCHAR* ContractName(EPortContract Contract);
    const TCHAR* LegName(EPortContract Contract,int Leg);
    const TCHAR* RadioKey(EPortContract Contract,int Leg);
    const TCHAR* DifficultyName(int Difficulty);
    const TCHAR* RigName(int Rig);
    FVector GateM(EPortContract Contract,int Leg,int Edition=0);
    int TrafficRig(int Index);
}
